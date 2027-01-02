// Screen and texture buffers: replaces the vendor's libdisplay_buffer_vdi_impl. HarmonyOS' programs, Vulkan and Android's window use the same memory and nothing is copied.
// The class layout follows IDisplayBufferVdi of the firmware.
#include "link.h"
#include "ohos.h"
#include "maleoon.h"
#include <dirent.h>
#include <stdarg.h>
#include <sys/wait.h>
enum { OK=0, FAIL=-1, BAD=-3, UNSUPPORTED=-5 };
struct AllocInfo { u32 w,h; u64 usage; u32 format,expected; };
struct Plane { u32 offset,hinc,vinc,pad; }; // as libsurface reads them: 16 bytes each, step to the next pixel, step to the next row
struct Layout { u32 format; Vec<Plane> planes; }; static_assert(sizeof(Layout)==32);
// metadata (colour space, HDR...) travels with the buffer: a table in the pages behind the picture, seen by every process that has the fd.
// NO ATOMIC EXCHANGE IN THERE, and nothing else that reads and writes in one step (swp, ldadd, ldxr): where Android's allocator gives memory that is not cached (MediaTek), the memory cannot do it, and the
// whole phone goes down with it (SError, kernel panic; seen on a Dimensity 9400+). So the table is worked on in a copy: `turn` is odd while somebody writes, and who reads a changed or an odd one reads again.
// Threads of one process wait for each other at a lock in ordinary memory; between processes a buffer has one owner at a time, which is who writes.
struct Meta { u32 turn; struct { u32 key,len; u8 data[504]; } e[15]; }; static const u64 META=8192; static_assert(sizeof(Meta)<=META); static Lock metal;
static void words(void*to,const void*from,size_t n){ auto*d=(volatile u32*)to; auto*s=(const volatile u32*)from; for(size_t i=0;i<n/4;i++)d[i]=s[i]; } // plain loads and stores, one word each
struct MetaMap { Meta*m=nullptr; volatile Meta*at=nullptr; explicit MetaMap(const BufferHandle&h){ metal.lock(); if(h.fd<0||h.size<=0)return; void*p=mmap(0,META,PROT_READ|PROT_WRITE,MAP_SHARED,h.fd,(off_t)(((u64)h.size+4095)&~4095ull)); if(p==MAP_FAILED)return; at=(volatile Meta*)p; m=(Meta*)calloc(1,sizeof(Meta)); if(!m)return;
    for(int i=0;i<1000;i++){ u32 a=at->turn; __sync_synchronize(); words(m,(const void*)at,sizeof(Meta)); __sync_synchronize(); if(!(a&1)&&at->turn==a)break; sched_yield(); } }
  void keep(){ if(!m)return; u32 t=(m->turn|1)+2; at->turn=t; __sync_synchronize(); words((u32*)at+1,(u32*)m+1,sizeof(Meta)-4); __sync_synchronize(); at->turn=t+1; __sync_synchronize(); }
  ~MetaMap(){ free(m); if(at)munmap((void*)at,META); metal.unlock(); } };
static u32 bpp(u32 f){ switch(f){ case 0:case 40:return 1; case 3:case 4:case 5:case 6:case 7:case 8:case 9:case 10:case 14:case 15:case 16:case 17:case 18:case 21:case 30:case 31:case 32:case 33:case 41:return 2; case 13:return 3; case 39:return 8; } return 4; }
// Format 38 is plain bytes, as long as "wide": pictures compressed for the GPU (ASTC: animated wallpapers, icons) come as one row of millions of them.
static bool layout(const AllocInfo&a,u32*stride,u64*size){ if(!a.w||!a.h||(a.format!=38&&(a.w>65536||a.h>65536)))return false; u32 h=(a.h+1)&~1u; switch(a.format){
  case 24:case 25:case 28:case 29: *stride=(a.w+255)&~255u; *size=(u64)*stride*h*3/2; break; case 35:case 36: *stride=(a.w*2+255)&~255u; *size=(u64)*stride*h*3/2; break;
  case 22:case 23:case 26:case 27: *stride=(a.w+255)&~255u; *size=(u64)*stride*h*2; break; case 38: *stride=a.w; *size=(u64)a.w*a.h; break;
  default:
    *stride=d_plain(a.usage)?d_tight(a.w*bpp(a.format),bpp(a.format)):d_row(a.w*bpp(a.format),bpp(a.format));
    *size=(u64)*stride*a.h; } if(a.expected>*size)*size=a.expected; return *size<(1ull<<31); }
// HUAWEI's GPU driver is the firmware's own here, and it expects handles as HUAWEI's allocator makes them
static bool huawei(){ static int y=-1; if(y<0)y=!access("/dev/hvgr0",R_OK|W_OK); return y; }
static BufferHandle*handle(const AllocInfo&a,u32 st,u64 sz){ const bool more=huawei(); auto*h=(BufferHandle*)calloc(1,sizeof(BufferHandle)+(more?MSH_PRIV*4:0)); if(!h||!more)return h; static u32 n; h->reserveInts=MSH_PRIV;
  maleoon_priv(h->reserve,a.format,st,a.format==24||a.format==25?1:a.format==35||a.format==36?2:bpp(a.format),a.h,(u32)sz,(u64)getpid()<<32|__atomic_add_fetch(&n,1,__ATOMIC_RELAXED)); return h; }
struct Buffers {
  virtual ~Buffers(){}
  virtual int32_t AllocMem(const AllocInfo&a,BufferHandle*&out)const{ out=nullptr; u32 st; u64 sz; if(!layout(a,&st,&sz))return BAD; int fd=screen_alloc(a.w,a.h,a.format,a.usage,st,sz); if(fd<0)fd=plain_alloc(((sz+4095)&~4095ull)+META); if(fd<0){ HiLogPrint(3,6,0xD001400,"mshbuf","%{public}ux%{public}u format %{public}u: %{public}d",a.w,a.h,a.format,errno); return -6; }
    auto*h=handle(a,st,sz); if(!h){ close(fd); return -6; } h->fd=fd; h->width=(int)a.w; h->height=(int)a.h; h->stride=(int)st; h->size=(int)sz; h->format=(int)a.format; h->usage=a.usage; { void*p=mmap(0,META,PROT_READ|PROT_WRITE,MAP_SHARED,fd,(off_t)((sz+4095)&~4095ull)); if(p!=MAP_FAILED){ for(u32 i=0;i<META/4;i++)((volatile u32*)p)[i]=0; munmap(p,META); } } out=h; return OK; }
  virtual void FreeMem(const BufferHandle&c)const{ auto*h=(BufferHandle*)&c; if(h->virAddr)munmap(h->virAddr,h->size); h->virAddr=nullptr; 
    if(h->fd>=0)screen_free(h->fd,(u32)h->format,h->usage);
    if(h->fd>=0)close(h->fd); h->fd=-1; for(u32 i=0;i<h->reserveFds;i++)if(h->reserve[i]>=0)close(h->reserve[i]); free(h); }
  virtual void*Mmap(const BufferHandle&c)const{ auto*h=(BufferHandle*)&c; if(h->virAddr)return h->virAddr; void*p=mmap(0,h->size,PROT_READ|PROT_WRITE,MAP_SHARED,h->fd,0); if(p==MAP_FAILED){ HiLogPrint(3,6,0xD001400,"mshbuf","mmap %{public}d: %{public}d",h->size,errno); return nullptr; } return h->virAddr=p; }
  virtual int32_t Unmap(const BufferHandle&c)const{ auto*h=(BufferHandle*)&c; if(h->virAddr)munmap(h->virAddr,h->size); h->virAddr=nullptr; return OK; }
  virtual int32_t FlushCache(const BufferHandle&h)const{ cpu_sync(h.fd,true); return OK; } virtual int32_t InvalidateCache(const BufferHandle&h)const{ cpu_sync(h.fd,false); return OK; }
  virtual int32_t IsSupportedAlloc(const void*,void*)const{ return UNSUPPORTED; }
  virtual int32_t RegisterBuffer(const BufferHandle&){ return OK; }
  virtual int32_t SetMetadata(const BufferHandle&h,u32 key,const Vec<u8>&v){ MetaMap m(h); if(!m.m)return FAIL; if(v.size()>sizeof m.m->e[0].data)return BAD; int free=-1; for(int i=0;i<15;i++){ auto&e=m.m->e[i]; if(e.key==key+1){ free=i; break; } if(!e.key&&free<0)free=i; } if(free<0)return -6; auto&e=m.m->e[free]; e.key=key+1; e.len=(u32)v.size(); memcpy(e.data,v.b,v.size()); m.keep(); return OK; }
  virtual int32_t GetMetadata(const BufferHandle&h,u32 key,Vec<u8>&v){ MetaMap m(h); if(!m.m)return FAIL; for(auto&e:m.m->e)if(e.key==key+1){ u32 n=e.len<=sizeof e.data?e.len:0; v.resize(n); memcpy(v.b,e.data,n); return OK; } return UNSUPPORTED; }
  virtual int32_t ListMetadataKeys(const BufferHandle&h,Vec<u32>&v){ MetaMap m(h); if(!m.m)return FAIL; u32 n=0; for(auto&e:m.m->e)n+=e.key!=0; v.resize(n); n=0; for(auto&e:m.m->e)if(e.key)v.b[n++]=e.key-1; return OK; }
  virtual int32_t EraseMetadataKey(const BufferHandle&h,u32 key){ MetaMap m(h); if(!m.m)return FAIL; for(auto&e:m.m->e)if(e.key==key+1)e.key=0; m.keep(); return OK; }
  virtual int32_t GetImageLayout(const BufferHandle&h,Layout&l)const{ auto&v=l.planes; u32 st=(u32)h.stride,y=st*(u32)((h.height+1)&~1); int f=h.format; l.format=(u32)f; if(f==24||f==25){ v.resize(3); v.b[0]={0,1,st}; v.b[f==24?1:2]={y,2,st}; v.b[f==24?2:1]={y+1,2,st}; return OK; } if(f==35||f==36){ v.resize(3); v.b[0]={0,2,st}; v.b[f==35?1:2]={y,4,st}; v.b[f==35?2:1]={y+2,4,st}; return OK; } v.resize(1); v.b[0]={0,bpp(f),st}; return OK; }
  virtual int32_t IsSupportAllocPassthrough(const AllocInfo&)const{ return OK; } // every process allocates for itself: no round trip to allocator_host
  virtual int32_t ReAllocMem(const AllocInfo&a,const BufferHandle&,BufferHandle*&out)const{ return AllocMem(a,out); }
  virtual int32_t CloneDmaBufferHandle(const BufferHandle&,BufferHandle*&)const{ return UNSUPPORTED; }
};
static void klog(const char*f,...){ char b[512]; va_list a; va_start(a,f); int n=vsnprintf(b,sizeof b,f,a); va_end(a); if(n<=0)return; if(n>=(int)sizeof b)n=(int)sizeof b-1; int fd=open("/dev/kmsg",O_WRONLY|O_CLOEXEC); if(fd>=0){ ssize_t w=write(fd,b,(size_t)n); (void)w; close(fd); } HiLogPrint(3,4,0xD001400,"mshbuf","%{public}s",b); }
// Stock Kirin vendor libgralloc_priv.z.so (BIND_NOW, DT_NEEDED by vulkan.hvgr_*.so / libhvgr_*.so)
// imports 12 private C++ symbols + memcpy_s from libdisplay_buffer_vdi_impl.z.so.
// Verified by disassembling stock libgralloc_priv.z.so:
//   - GrallocAttrBufferMgr::{AllocAttrBuffer,FreeAttrBuffer,GetMetadata,SetMetadata,EraseMetadataKey,ListMetadataKeys} are static (x0 = PrivHandle&).
//   - GrallocMemInfoMgr and GrallocCompressionMgr are stack-instantiated objects (x0 = this).
namespace gralloc {
static void*probe_lib=nullptr;
static void log_stub(const char*name){ static u32 n=0; if(__atomic_fetch_add(&n,1,__ATOMIC_RELAXED)<8)klog("mshbuf: %s called (stub)\n",name); }
template<class R,class...A> static R fwd_or(bool&in,const char*sym,R def,A...a){
  if(probe_lib&&!in){ in=true; auto f=(R(*)(A...))dlsym(probe_lib,sym); R r=f?f(a...):def; in=false; return r; }
  return def;
}
template<class...A> static void fwd_void(bool&in,const char*sym,A...a){
  if(probe_lib&&!in){ in=true; auto f=(void(*)(A...))dlsym(probe_lib,sym); if(f)f(a...); in=false; }
}
}
#define GR_EXPORT(ret,fn,sym,...) extern "C" __attribute__((visibility("default"))) ret fn(__VA_ARGS__) __asm__(sym); ret fn(__VA_ARGS__)
// GrallocAttrBufferMgr static methods (x0 = PrivHandle&)
GR_EXPORT(void*,gr_attr_inst,"_ZN7gralloc20GrallocAttrBufferMgr11GetInstanceEv"){ static u8 dummy[256]; static bool in; return gralloc::fwd_or<void*>(in,"_ZN7gralloc20GrallocAttrBufferMgr11GetInstanceEv",(void*)dummy); }
GR_EXPORT(int32_t,gr_attr_alloc,"_ZN7gralloc20GrallocAttrBufferMgr15AllocAttrBufferERNS_10PrivHandleE",void*h){
  static bool in; if(!gralloc::probe_lib)gralloc::log_stub("AllocAttrBuffer");
  return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr15AllocAttrBufferERNS_10PrivHandleE",FAIL,h);
}
GR_EXPORT(int32_t,gr_attr_free,"_ZN7gralloc20GrallocAttrBufferMgr14FreeAttrBufferERNS_10PrivHandleE",void*h){
  static bool in; return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr14FreeAttrBufferERNS_10PrivHandleE",OK,h);
}
GR_EXPORT(int32_t,gr_attr_get,"_ZN7gralloc20GrallocAttrBufferMgr11GetMetadataERNS_10PrivHandleEjRNSt3__h6vectorIhNS3_9allocatorIhEEEE",void*h,u32 k,void*v){
  static bool in; if(!gralloc::probe_lib)gralloc::log_stub("GetMetadata");
  return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr11GetMetadataERNS_10PrivHandleEjRNSt3__h6vectorIhNS3_9allocatorIhEEEE",UNSUPPORTED,h,k,v);
}
GR_EXPORT(int32_t,gr_attr_set,"_ZN7gralloc20GrallocAttrBufferMgr11SetMetadataERNS_10PrivHandleEjRKNSt3__h6vectorIhNS3_9allocatorIhEEEE",void*h,u32 k,const void*v){
  static bool in; if(!gralloc::probe_lib)gralloc::log_stub("SetMetadata");
  return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr11SetMetadataERNS_10PrivHandleEjRKNSt3__h6vectorIhNS3_9allocatorIhEEEE",UNSUPPORTED,h,k,v);
}
GR_EXPORT(int32_t,gr_attr_erase,"_ZN7gralloc20GrallocAttrBufferMgr16EraseMetadataKeyERNS_10PrivHandleEj",void*h,u32 k){
  static bool in; return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr16EraseMetadataKeyERNS_10PrivHandleEj",UNSUPPORTED,h,k);
}
GR_EXPORT(int32_t,gr_attr_list,"_ZN7gralloc20GrallocAttrBufferMgr16ListMetadataKeysERNS_10PrivHandleERNSt3__h6vectorIjNS3_9allocatorIjEEEE",void*h,void*v){
  static bool in; return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr16ListMetadataKeysERNS_10PrivHandleERNSt3__h6vectorIjNS3_9allocatorIjEEEE",UNSUPPORTED,h,v);
}
GR_EXPORT(int32_t,gr_attr_clear,"_ZN7gralloc20GrallocAttrBufferMgr16ClearMetadataKeyERNS_10PrivHandleE",void*h){
  static bool in; return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc20GrallocAttrBufferMgr16ClearMetadataKeyERNS_10PrivHandleE",OK,h);
}
// GrallocMemInfoMgr instance methods (x0 = this)
GR_EXPORT(void,gr_mem_c1,"_ZN7gralloc17GrallocMemInfoMgrC1Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc17GrallocMemInfoMgrC1Ev",self); }
GR_EXPORT(void,gr_mem_c2,"_ZN7gralloc17GrallocMemInfoMgrC2Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc17GrallocMemInfoMgrC2Ev",self); }
GR_EXPORT(void,gr_mem_d1,"_ZN7gralloc17GrallocMemInfoMgrD1Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc17GrallocMemInfoMgrD1Ev",self); }
GR_EXPORT(void,gr_mem_d2,"_ZN7gralloc17GrallocMemInfoMgrD2Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc17GrallocMemInfoMgrD2Ev",self); }
GR_EXPORT(int32_t,gr_mem_get,"_ZN7gralloc17GrallocMemInfoMgr10GetMemInfoERKNS_11GrAllocInfoERNS_7MemInfoE",void*self,const void*info,void*out){
  static bool in; if(!gralloc::probe_lib)gralloc::log_stub("GetMemInfo");
  return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc17GrallocMemInfoMgr10GetMemInfoERKNS_11GrAllocInfoERNS_7MemInfoE",FAIL,self,info,out);
}
// GrallocCompressionMgr instance methods (x0 = this)
GR_EXPORT(void,gr_cmp_c1,"_ZN7gralloc21GrallocCompressionMgrC1Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc21GrallocCompressionMgrC1Ev",self); }
GR_EXPORT(void,gr_cmp_c2,"_ZN7gralloc21GrallocCompressionMgrC2Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc21GrallocCompressionMgrC2Ev",self); }
GR_EXPORT(void,gr_cmp_d1,"_ZN7gralloc21GrallocCompressionMgrD1Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc21GrallocCompressionMgrD1Ev",self); }
GR_EXPORT(void,gr_cmp_d2,"_ZN7gralloc21GrallocCompressionMgrD2Ev",void*self){ static bool in; gralloc::fwd_void(in,"_ZN7gralloc21GrallocCompressionMgrD2Ev",self); }
GR_EXPORT(int32_t,gr_cmp_det,"_ZN7gralloc21GrallocCompressionMgr21DetermineCompressTypeERKNS_11GrAllocInfoE",void*self,const void*info){
  static bool in; return gralloc::fwd_or<int32_t>(in,"_ZN7gralloc21GrallocCompressionMgr21DetermineCompressTypeERKNS_11GrAllocInfoE",0,self,info);
}
#undef GR_EXPORT
// libgralloc_priv.z.so links memcpy_s via libdisplay_buffer_vdi_impl.z.so (without DT_NEEDED libsec_shared.z.so).
extern "C" __attribute__((weak,visibility("default"))) int memcpy_s(void*dst,size_t dmax,const void*src,size_t n){
  if(!dst||!src||n>dmax){ if(dst&&dmax)memset(dst,0,dmax); return dst&&src?ERANGE:EINVAL; }
  if(n)memcpy(dst,src,n);
  return 0;
}
static void probe_fd(const char*tag,int fd){ char p[40],l[96]; snprintf(p,sizeof p,"/proc/self/fd/%d",fd); ssize_t n=fd>=0?readlink(p,l,sizeof l-1):-1; if(n>=0)l[n]=0; else strcpy(l,"?"); klog("msh_hwbuf: %s fd=%d -> %s\n",tag,fd,l); }
// One-shot crash-isolated probe of stock Kirin libdisplay_buffer_vdi_hw.z.so to capture its BufferHandle reserve[] layout.
static void probe_hw_buffer(){
  static const char*hwso="/vendor/lib64/passthrough/indirect/libdisplay_buffer_vdi_hw.z.so";
  if(access("/dev/hvgr0",R_OK|W_OK)||access(hwso,R_OK))return;
  struct stat st; if(stat("/proc/1",&st))return;
  char flag[80]; snprintf(flag,sizeof flag,"/tmp/.msh_hwbuf.%lld.%lld",(long long)st.st_mtim.tv_sec,(long long)st.st_mtim.tv_nsec);
  int lk=open(flag,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600); if(lk<0)return; close(lk);
  pid_t pid=fork(); if(pid<0)return;
  if(pid==0){
    alarm(3);
    { char hs[256]=""; int o=0; if(DIR*d=opendir("/dev/dma_heap")){ while(dirent*e=readdir(d)){ if(e->d_name[0]=='.')continue; int k=snprintf(hs+o,sizeof hs-(size_t)o,"%s%s",o?",":"",e->d_name); if(k>0&&o+k<(int)sizeof hs)o+=k; } closedir(d); }
      klog("msh_hwbuf: heaps=[%s] ion_r=%d ion_rw=%d\n",hs,access("/dev/ion",R_OK),access("/dev/ion",R_OK|W_OK)); }
    void*lib=dlopen(hwso,RTLD_NOW|RTLD_LOCAL);
    if(!lib){ const char*e=dlerror(); klog("msh_hwbuf: dlopen failed: %s\n",e?e:"?"); _exit(0); }
    gralloc::probe_lib=lib;
    auto create=(Buffers*(*)())dlsym(lib,"CreateDisplayBufferVdi");
    auto destroy=(void(*)(Buffers*))dlsym(lib,"DestroyDisplayBufferVdi");
    if(!create){ klog("msh_hwbuf: no CreateDisplayBufferVdi\n"); _exit(0); }
    Buffers*hw=create(); if(!hw){ klog("msh_hwbuf: create returned null\n"); _exit(0); }
    struct Try { const char*name; u64 usage; };
    static const Try tries[]={
      {"gpu",(1ull<<3)|(1ull<<8)|(1ull<<9)},
      {"cpu",(1ull<<0)|(1ull<<1)|(1ull<<3)},
      {"cgpu",(1ull<<0)|(1ull<<1)|(1ull<<3)|(1ull<<8)|(1ull<<9)},
      {"dma",(1ull<<3)},
    };
    BufferHandle*h=nullptr; int32_t r=FAIL;
    for(const auto&t:tries){
      AllocInfo a={64,64,t.usage,12,0}; errno=0; h=nullptr; r=hw->AllocMem(a,h);
      if(!r&&h){ klog("msh_hwbuf: alloc(%s) ok\n",t.name); break; }
      klog("msh_hwbuf: alloc(%s) r=%d errno=%d\n",t.name,r,errno);
    }
    if(!r&&h){
      klog("msh_hwbuf: ok fd=%d w=%d h=%d stride=%d size=%d fmt=%d usage=%llx phy=%llx rfds=%u rints=%u\n",
           h->fd,h->width,h->height,h->stride,h->size,h->format,(unsigned long long)h->usage,(unsigned long long)h->phyAddr,h->reserveFds,h->reserveInts);
      probe_fd("main",h->fd);
      u32 nf=h->reserveFds<8?h->reserveFds:8;
      for(u32 i=0;i<nf;i++){ char tag[16]; snprintf(tag,sizeof tag,"rfd[%u]",i); probe_fd(tag,h->reserve[i]); }
      u32 tot=h->reserveFds+h->reserveInts; if(tot>80)tot=80;
      for(u32 i=0;i<tot;i+=8){
        char line[256]; int o=snprintf(line,sizeof line,"msh_hwbuf: res[%u..]=",i);
        if(o<0)o=0; if(o>=(int)sizeof line)o=(int)sizeof line-1;
        for(u32 j=i;j<i+8&&j<tot;j++){ int k=snprintf(line+o,sizeof line-(size_t)o," %08x",(u32)h->reserve[j]); if(k>0&&o+k<(int)sizeof line)o+=k; }
        klog("%s\n",line);
      }
      hw->FreeMem(*h);
    }
    if(destroy)destroy(hw);
    _exit(0);
  }
  int ws=0; pid_t wr; do wr=waitpid(pid,&ws,0); while(wr<0&&errno==EINTR);
  if(wr>0&&(!WIFEXITED(ws)||WEXITSTATUS(ws)))klog("msh_hwbuf: probe child status=%x\n",ws);
}
EXPORT Buffers*CreateDisplayBufferVdi(){ probe_hw_buffer(); return new Buffers; }
EXPORT void DestroyDisplayBufferVdi(Buffers*b){ delete b; }
