// Devices HarmonyOS expects and Android does not have (or does not let an app use).
#include "arena.h"
#include "fence.h"
static i64 text(const char*s,int n){ i64 f=sc(N_memfd,(u64)"msh",1); if(f<0)return f; sc(N_write,f,(u64)s,n); sc(N_lseek,f,0,0); return f; }
// ---- SELinux ---- "on, and nothing is refused": HarmonyOS asks it for names and for permission. The names are kept, every question is answered yes.
static int cfd[2]={-1,-1}; static u32 cpid;    // files given out for attr/exec [0] and attr/current [1]; read when it matters
void ctx_pending(){ if(cpid!=mypid()){ cfd[0]=cfd[1]=-1; return; } for(int i=1;i>=0;i--)if(cfd[i]>=0){ char b[96]; i64 n=sc(N_pread,cfd[i],(u64)b,95,0); if(n>0){ while(n&&(b[n-1]=='\n'||!b[n-1]))n--; b[n]=0; if(n>4){ memcpy(ids.ctx,b,n+1); task_note(); } } sc(N_close,cfd[i]); cfd[i]=-1; } }
static i64 attr(const char*g,int fl){ const char*q=g+6; u32 pid=0; if(pre(q,"self/"))q+=5; else if(pre(q,"thread-self/"))q+=12; else { while(*q>='0'&&*q<='9')pid=pid*10+*q++-'0'; if(!pid||*q++!='/')return -ENOENT; } if(pre(q,"task/")){ q+=5; while(*q>='0'&&*q<='9')q++; if(*q++!='/')return -ENOENT; pid=0; } if(!pre(q,"attr/"))return -ENOENT; q+=5; if(!arena_have())return -ENOENT;
  if((fl&3)==0){ if(!eq(q,"current"))return text("",0); if(pid==1&&A->init_pid)pid=A->init_pid; if(!pid||pid==mypid()){ ctx_pending(); return text(ids.ctx,strlen(ids.ctx)+1); } Task*t=task_find(pid); return t?text(t->ctx,strlen(t->ctx)+1):-ENOENT; }
  int k=eq(q,"exec")?0:eq(q,"current")?1:-1; i64 f=text("",0); if(k<0||f<0)return f; if(cpid!=mypid()){ cfd[0]=cfd[1]=-1; cpid=mypid(); } if(cfd[k]>=0)sc(N_close,cfd[k]); i64 h=sc(25,f,1030,800); cfd[k]=(int)(h<0?-1:h); return f; }
static i64 selinux(const char*q){ if(eq(q,"enforce")||eq(q,"deny_unknown")||eq(q,"checkreqprot"))return text("0",1); if(eq(q,"mls"))return text("1",1); if(eq(q,"policyvers"))return text("33",2); if(eq(q,"status")){ u32 v[5]={1,0,0,1,0}; i64 f=text((char*)v,20); if(f>=0)sc(N_ftruncate,f,4096); return f; }
  if(eq(q,"access")||eq(q,"create")||eq(q,"context")){ if(*q=='c')return text("",0); char b[2100]; memset(b,' ',2048); memcpy(b+2048,"ffffffff ffffffff 0 ffffffff 1 0",33); return text(b,2081); }   // the question overwrites the start, the answer is read behind it
  if(eq(q,"load")||eq(q,"null"))return sc(N_openat,-100,(u64)"/dev/null",02000002); return -ENOENT; }
// The command line of a HarmonyOS process as it would be without this runtime in front ("msh", "+root", the file); programs look for their own name in it.
static i64 cmdline(const char*g){ const char*e=g+6; while(*e&&*e!='/')e++; if(!eq(e,"/cmdline")||e==g+6||(g[6]!='s'&&(g[6]<'0'||g[6]>'9')))return -ENOENT; char b[4096]; const char*o=g; char n1[48]; if(g[6]=='1'&&g[7]=='/'){ u32 p=arena_have()?A->init_pid:0,k=0; char t[12]; if(!p)return -ENOENT; while(p){ t[k++]='0'+p%10; p/=10; } memcpy(n1,"/proc/",6); int j=6; while(k)n1[j++]=t[--k]; memcpy(n1+j,"/cmdline",9); o=n1; }
  i64 fd=sc(N_openat,-100,(u64)o,02000000); if(fd<0)return -ENOENT; i64 n=0,r; while(n<4095&&(r=sc(63,fd,(u64)b+n,4095-n))>0)n+=r; sc(N_close,fd); if(n<6||!eq(b,"msh")||b[4]!='+')return -ENOENT; int i=0; for(int z=0;i<n&&z<3;i++)if(!b[i])z++; return text(b+i,n-i); }
// ---- importance of threads ---- HarmonyOS' kernel takes it through /proc/thread-self/sched_qos_ctrl (interface: OpenHarmony, resourceschedule_qos_manager); here it becomes a nice value.
// A level: background, utility, default, user initiated, deadline request, user interactive, key background. render_service has -8 from its own configuration: nothing goes above it.
static bool is_qos(const char*g){ int n=strlen(g); return n>22&&eq(g+n-15,"/sched_qos_ctrl"); }
static bool qos_ioctl(u32 cmd,u64 arg,i64&r){ if(((cmd>>8)&255)!=0xcc||!arena_have())return false; r=0; if((cmd&255)==2)return true; if((cmd&255)!=1||((cmd>>16)&0x3fff)<16){ r=-EINVAL; return true; } i32*d=(i32*)arg; u32 tid=d[0]>0?(u32)d[0]:(u32)sc(N_gettid); u8&q=A->qos[tid&65535]; i8&w=A->was[tid&65535];
  if(d[1]==3){ if(!q)r=-3; else d[3]=q-1; return true; } int to; if(d[1]==1){ static const i8 nice[7]={10,5,0,-3,-6,-8,0}; if((u32)d[2]>6){ r=-EINVAL; return true; } if(q==d[2]+1)return true; if(!q){ i64 k=sc(141,0,tid); if(k<0){ r=-3; return true; } w=(i8)(20-k); } q=(u8)(d[2]+1); to=nice[d[2]]; } else if(d[1]==2){ if(!q)return true; q=0; to=w; } else { r=-EINVAL; return true; }
  sc(140,0,tid,(u64)(i64)to); return true; }
static i64 mixer_open(int ce);
i64 dev_open(const char*g,int fl){ if(pre(g,"/proc/")&&is_qos(g))return arena_have()?sc(N_openat,-100,(u64)"/dev/null",02|(fl&02000000)):-ENOENT; if(pre(g,"/proc/")){ i64 r=cmdline(g); if(r!=-ENOENT)return r; } int ce=(fl&02000000)?1:0; if(pre(g,"/proc/")){ i64 r=attr(g,fl); return r; } if(pre(g,"/sys/fs/selinux/"))return arena_have()?selinux(g+16):-ENOENT; if(eq(g,"/dev/ashmem"))return sc(N_memfd,(u64)"ashmem",ce|2); if(eq(g,"/dev/binder"))return binder_open(0,fl); if(eq(g,"/dev/hwbinder"))return binder_open(1,fl); if(eq(g,"/dev/vndbinder"))return binder_open(2,fl);
  if(eq(g,"/dev/snd/controlC0"))return mixer_open(ce);
  if(eq(g,"/dev/access_token_id"))return sc(N_memfd,(u64)"access_token",ce);
  if(eq(g,"/dev/code_sign"))return sc(N_memfd,(u64)"code_sign",ce);
  if(eq(g,"/dev/kmsg")){ if((fl&3)==0)return sc(19,0,fl&02004000); /* hilogd waits for more of it: at the end of a file it would ask again and again, for as long as HarmonyOS runs */ char b[300]; memcpy(b,root,rootlen); memcpy(b+rootlen,"/../run/kmsg",13); return sc(N_openat,-100,(u64)b,02002101,0600); } return -ENOENT; }
// ashmem on a memfd: the size is the file's, the name is not kept; "from now on only for reading" is the seal against new writable mappings, which every holder of the file can ask about
// Sealing of signed files (fs-verity and HarmonyOS' own variant of it) is the kernel's work and Android does not let an app ask for it: said to be done; as in a
// kernel without that check, nothing guards the file afterwards except that it lies in the app's private folder; it keeps a mark, as programs look at its flags later.
static void seal(u64 fd){ u32 st[32]; if(sc(N_fstat,fd,(u64)st))return; u32 m=st[4]&07777; if(!(m&0200))sc(52,fd,m|0200); i64 r=sc(7,fd,(u64)"user.msh.sealed",(u64)"1",1,0); if(!(m&0200))sc(52,fd,m); if(r)say("msh: seal: %d\n",r); } // the mark that the file's flags then show
// ---- touch screen ---- /dev/input/event0 is a pipe with the kernel's input events in it, written by the app (Main.java); these are the questions about the device.
// /dev/input/event1 has the power button, with which the app wakes HarmonyOS, the way back and the volume keys; event2 a keyboard, event3 a mouse and event4 a trackpad, there while Android has one. The pipe's last three permission bits say which it is.
// The screen's size is in sys/devices/virtual/input/input0/size ("1080 2340"); that of the trackpad in input4/size: its greatest places, and how many of them go into a millimetre (shared/.../Trackpad.kt).
static u32 size_of(int k,char dev='0'){ char b[300]; memcpy(b,root,rootlen); memcpy(b+rootlen,"/sys/devices/virtual/input/input0/size",39); b[rootlen+32]=dev; i64 f=sc(N_openat,-100,(u64)b,02000000); if(f<0)return 1; i64 n=sc(N_pread,f,(u64)b,40,0); sc(N_close,f); u32 v[4]={}; int j=0; for(i64 i=0;i<n&&j<4;i++){ if(b[i]==' ')j++; else if(b[i]>='0'&&b[i]<='9')v[j]=v[j]*10+(b[i]-'0'); } return v[k]?v[k]:1; }
static bool input_ioctl(u64 fd,u32 cmd,u64 arg,i64&r){ if(((cmd>>8)&255)!='E')return false; u32 st[32]; if(sc(N_fstat,fd,(u64)st)||(st[4]&0171000)!=0011000)return false; u32 n=cmd&255,l=(cmd>>16)&0x3fff; u64 b[96]; memset(b,0,sizeof b); const u32 kind=st[4]&7; const bool pad=kind==4,keys=kind&&!pad; // 0 touch screen, 1 power button, volume, back, 2 keyboard, 3 mouse, 4 trackpad
  r=l<sizeof b?l:sizeof b; // b: as the kernel's bit fields
  auto bit=[&](u32 k){ b[k>>6]|=1ul<<(k&63); }; if(n>=0x40&&n<0x80&&!keys){ u32 a=n-0x40,m=a==0||a==0x35?(pad?size_of(0,'4'):size_of(0)-1):a==1||a==0x36?(pad?size_of(1,'4'):size_of(1)-1):a==0x2f?(pad?4:9):a==0x39?65535:~0u; if(m==~0u){ r=-EINVAL; return true; } ((u32*)b)[2]=m; if(a<2||a==0x35||a==0x36)((u32*)b)[5]=pad?size_of(a==0||a==0x35?2:3,'4'):16; }
  else switch(n){ case 1: *(u32*)b=0x10001; break; case 2: ((u16*)b)[0]=6; ((u16*)b)[1]=1; ((u16*)b)[2]=(u16)(kind<2?1:kind); ((u16*)b)[3]=1; break; case 3: if(kind!=2){ r=-ENOSYS; return true; } ((u32*)b)[0]=250; ((u32*)b)[1]=33; break; case 6: switch(kind){ case 1: memcpy(b,"msh keys",9); r=9; break; case 2: memcpy(b,"msh keyboard",13); r=13; break; case 3: memcpy(b,"msh mouse",10); r=10; break; case 4: memcpy(b,"msh touchpad",13); r=13; break; default: memcpy(b,"msh touch screen",17); r=17; } break; case 7: memcpy(b,"msh/input0",11); ((char*)b)[9]=(char)('0'+kind); r=11; break; case 8: r=-ENOENT; return true; case 9: if(pad){ bit(0); bit(2); } else if(!keys)bit(1); break;
    case 0x0a:{ u32 code; memcpy(&code,(void*)arg,4); u32*w=(u32*)b; w[0]=code; for(u32 i=1;i<l/4&&i<190;i++){ w[i]=code==0x39?~0u:0; asm volatile(""); } break; } case 0x18: case 0x19: case 0x1a: case 0x1b: break; case 0x20: bit(0); bit(1); if(!keys)bit(3); if(kind==2)bit(0x14); if(kind==3)bit(2); break; case 0x21: if(kind==1){ for(u32 i=113;i<117;i++)bit(i); bit(158); } else if(kind==2){ for(u32 i=1;i<249;i++)bit(i); } else if(kind==3){ for(u32 i=0x110;i<0x115;i++)bit(i); } else if(pad){ bit(0x110); bit(0x145); bit(0x148); bit(0x14a); bit(0x14d); bit(0x14e); bit(0x14f); } else bit(0x14a); break; case 0x22: if(kind==3){ bit(0); bit(1); bit(6); bit(8); bit(11); bit(12); } break; case 0x23: if(keys)break; bit(0); bit(1); bit(0x2f); bit(0x35); bit(0x36); bit(0x39); break; case 0x90: case 0xa0: r=0; return true; default: if(n>0x20&&n<0x40)break; r=-EINVAL; return true; }
  memcpy((void*)arg,b,l<sizeof b?l:sizeof b); return true; }
// an ioctl that the file refused (ENOTTY, or EACCES where Android's rules name the ioctls an app may use): /dev/code_sign is only a file in memory here, and says yes to everything. Asked after the refusal, so that no other ioctl (the GPU has thousands a second) pays for it
static bool is_memfd_named(u64 fd,const char*want){ char l[48]="/proc/self/fd/",t[24],g[64]; char*w=l+14; int k=0; u64 v=fd; do t[k++]='0'+v%10; while(v/=10); while(k)*w++=t[--k]; *w=0; i64 n=sc(N_readlinkat,-100,(u64)l,(u64)g,63); if(n<=0)return false; g[n]=0; return pre(g,want); }
// ---- mixer of the sound card ---- /dev/snd/controlC0 as ALSA's library sees it, with the gains of the microphones only, which HarmonyOS' own sound programs ask for before they work and set before a recording. Android's recording has its gain already, so the
// values are kept (one i64 each, in the file) and change nothing. It is there when the app has named a sound chip for the firmware (Firmware.sound), as programs would look for more behind it.
static const char*const gain[]={"AUDIO_L_UP_PGA_GAIN","AUDIO_R_UP_PGA_GAIN","MIC3_UP_PGA_GAIN","MIC4_UP_PGA_GAIN"}; static const u32 GAINS=4;
static i64 mixer_open(int ce){ char b[320]; memcpy(b,root,rootlen); const char*n="/.fake/proc/device-tree/audio_hw_config/codec_name"; memcpy(b+rootlen,n,strlen(n)+1); if(sc(N_faccessat,-100,(u64)b,0))return -ENOENT; i64 f=sc(N_memfd,(u64)"msh_mixer",ce); if(f>=0)sc(N_ftruncate,f,GAINS*8); return f; }
static bool mixer_ioctl(u64 fd,u32 cmd,u64 arg,i64&r){ if(((cmd>>8)&255)!=0x55||!is_memfd_named(fd,"/memfd:msh_mixer"))return false; u32*w=(u32*)arg; r=0; auto name=[&](u32*id,u32 k){ memset(id,0,64); id[0]=k+1; id[1]=2; memcpy((char*)id+16,gain[k],strlen(gain[k])); }; // iface 2: mixer
  auto which=[&]{ u32 k=w[0]-1; if(w[0])return k; k=0; while(k<GAINS&&!eq((char*)w+16,gain[k]))k++; return k; };
  switch(cmd){ case 0x80045500: w[0]=0x20009; return true; case 0xc0505510:{ u32 n=0; w[3]=GAINS; u32*to=*(u32**)(w+4); for(u32 k=w[0];k<GAINS&&n<w[1]&&to;k++,n++)name(to+16*n,k); w[2]=n; return true; } // the list
    case 0xc1105511:{ u32 k=which(); if(k>=GAINS){ r=-ENOENT; return true; } memset(w,0,272); name(w,k); w[16]=2; w[17]=3; w[18]=1; w[19]=~0u; ((i64*)w)[11]=255; ((i64*)w)[12]=1; return true; } // a number that can be read and written, 0 to 255
    case 0xc4c85512: case 0xc4c85513:{ u32 k=which(); if(k>=GAINS){ r=-ENOENT; return true; } name(w,k); r=sc(cmd&1?68:N_pread,fd,arg+72,8,k*8); r=r==8?cmd&1:-EINVAL; return true; } } r=-ENOTTY; return true; }
bool dev_yes(u64 fd){ return is_memfd_named(fd,"/memfd:code_sign"); }
// ---- fences that are no sync files ---- (fence.h)
bool dev_fence(u64 fd,u64*when=nullptr){ if(!is_memfd_named(fd,"anon_inode:[eventfd]"))return false; char p[48]="/proc/self/fdinfo/",t[24],b[256]; char*w=p+18; int k=0; u64 v=fd; do t[k++]='0'+v%10; while(v/=10); while(k)*w++=t[--k]; *w=0;
  const i64 f=sc(N_openat,-100,(u64)p,02000000); if(f<0)return false; const i64 n=sc(N_read,f,(u64)b,sizeof b); sc(N_close,f); u64 c=0; if(n<=0||!fence_count(b,(u64)n,c))return false; if(when)*when=c; return true; }
// Until it has ended, but not for ever: then HarmonyOS goes on, as if it had. How long it took, in milliseconds
u64 dev_fence_wait(u64 fd,u64 ms){ auto now=[]{ u64 t[2]={}; sc(N_clock,1,(u64)t); return t[0]*1000+t[1]/1000000; }; const u64 from=now(); for(;;){ const u64 gone=now()-from; if(gone>=ms)return gone; struct{ int fd; short want,got; } q={(int)fd,1,0}; const u64 left[2]={(ms-gone)/1000,(ms-gone)%1000*1000000}; const i64 r=sc(N_ppoll,(u64)&q,1,(u64)left,0,8); if(r>0||(r<0&&r!=-EINTR))return now()-from; } }
// What the kernel has refused
bool dev_fence_ioctl(u64 fd,u32 cmd,u64 arg,i64&r){ u64 when=0; if(cmd==SYNC_STATE){ if(!dev_fence(fd,&when))return false; SyncFile f; memcpy(&f,(const void*)arg,sizeof f); fence_state(f,(SyncPart*)f.parts,when); memcpy((void*)arg,&f,sizeof f); r=0; return true; }
  if(cmd==SYNC_MERGE){ SyncMerge m; memcpy(&m,(const void*)arg,sizeof m); const bool a=dev_fence(fd),b=m.other>=0&&dev_fence((u32)m.other); if(!a&&!b)return false; if(a)dev_fence_wait(fd,200); if(b)dev_fence_wait((u32)m.other,200); // rare; after that the other one is all there is
    r=sc(N_fcntl,a&&!b&&m.other>=0?(u64)m.other:fd,1030,0); if(r>=0){ m.merged=(int)r; memcpy((void*)arg,&m,sizeof m); r=0; } return true; }
  return false; }
bool dev_hvgr(u64 fd){ return is_memfd_named(fd,"/dev/hvgr"); }
// HarmonyOS 6/7 gralloc uses /dev/dma_heap/* (often with Huawei owner_id bits in heap_flags);
// EMUI 15 / HarmonyOS 4.x 5.10 kernels expose /dev/ion instead of /dev/dma_heap.
static u64 ion_uncached;
void dev_ion_mark(u64 fd,bool uncached){
  if(fd>=64)return;
  u64 b=1ul<<fd;
  if(uncached)__atomic_fetch_or(&ion_uncached,b,__ATOMIC_RELEASE);
  else __atomic_fetch_and(&ion_uncached,~b,__ATOMIC_RELEASE);
}
static bool dma_heap_ioctl(u64 fd,u32 cmd,u64 arg,i64&r){
  if(cmd!=0xc0184800u||arg<4096)return false;
  struct DmaHeapAlloc{ u64 len; u32 fd,fd_flags; u64 heap_flags; };
  static_assert(sizeof(DmaHeapAlloc)==24);
  if(is_memfd_named(fd,"/dev/ion")){
    struct IonHeap{ char name[32]; u32 type,id,rsv[3]; };
    struct IonQuery{ u32 cnt,rsv0; u64 heaps; u32 rsv1,rsv2; };
    struct IonAlloc{ u64 len; u32 mask,flags,fd,unused; };
    static_assert(sizeof(IonHeap)==52&&sizeof(IonQuery)==24&&sizeof(IonAlloc)==24);
    static u32 ion_mask;
    u32 mask=__atomic_load_n(&ion_mask,__ATOMIC_ACQUIRE);
    if(!mask){
      IonHeap hs[32]={}; IonQuery q={32,0,(u64)hs,0,0};
      i64 qr=sc(N_ioctl,fd,0xc0184908u,(u64)&q);
      if(!qr){
        u32 n=q.cnt<32?q.cnt:32;
        for(u32 i=0;i<n;i++)if(hs[i].id<32&&eq(hs[i].name,"system")){ mask=1u<<hs[i].id; break; }
        if(!mask)for(u32 i=0;i<n;i++)if(hs[i].id<32&&hs[i].type==0){ mask=1u<<hs[i].id; break; }
        static u32 logged;
        if(!__atomic_exchange_n(&logged,1,__ATOMIC_RELAXED)){
          say("msh: ion heaps cnt=%d mask=%x\n",(u64)q.cnt,(u64)mask);
          for(u32 i=0;i<n&&i<8;i++){ hs[i].name[31]=0; say("msh: ion heap[%d] name=%s type=%d id=%d\n",(u64)i,hs[i].name,(u64)hs[i].type,(u64)hs[i].id); }
        }
      } else {
        static u32 logged;
        if(!__atomic_exchange_n(&logged,1,__ATOMIC_RELAXED))say("msh: ion query failed = %d\n",qr);
      }
      if(!mask)mask=1u; // ION_HEAP_SYSTEM fallback
      __atomic_store_n(&ion_mask,mask,__ATOMIC_RELEASE);
    }
    DmaHeapAlloc req; memcpy(&req,(const void*)arg,sizeof req);
    if(!req.len||req.len>(~0ul-4095ul)){ r=-EINVAL; return true; }
    u64 len=(req.len+4095ul)&~4095ul;
    bool unc=fd<64&&((__atomic_load_n(&ion_uncached,__ATOMIC_ACQUIRE)>>fd)&1ul);
    IonAlloc ia={len,mask,unc?0u:1u,0,0};
    i64 ret=sc(N_ioctl,fd,0xc0184900u,(u64)&ia);
    if(ret<0){
      static u32 ne;
      if(__atomic_fetch_add(&ne,1,__ATOMIC_RELAXED)<8)say("msh: ion alloc len=%x mask=%x fl=%x = %d\n",len,(u64)mask,(u64)ia.flags,ret);
      r=ret; return true;
    }
    if(!(req.fd_flags&02000000))sc(25,ia.fd,2,0); // ion_alloc sets O_CLOEXEC; clear only if caller omitted it
    req.fd=ia.fd; memcpy((void*)arg,&req,sizeof req);
    r=0; return true;
  }
  if(is_memfd_named(fd,"/dev/dma_heap/")){
    DmaHeapAlloc req; memcpy(&req,(const void*)arg,sizeof req);
    if(!req.heap_flags)return false;
    i64 ret=sc(N_ioctl,fd,cmd,arg);
    if(ret==-EINVAL){
      req.heap_flags=0;
      ret=sc(N_ioctl,fd,cmd,(u64)&req);
      if(!ret)memcpy((void*)arg,&req,sizeof req);
    }
    r=ret; return true;
  }
  return false;
}
bool skip_dma_buf_names;
bool dev_ioctl(u64 fd,u32 cmd,u64 arg,i64&r){
  if(dma_heap_ioctl(fd,cmd,arg,r))return true;
  // Some 4.19 backports (OnePlus 6, 2f73795de38e) take name_lock twice in
  // dma_buf_set_name. Ignore both sizes of this optional label, never SYNC.
  if(skip_dma_buf_names&&(cmd==0x40046201||cmd==0x40086201)){ r=0; return true; }
  if(mixer_ioctl(fd,cmd,arg,r))return true; if(qos_ioctl(cmd,arg,r))return true; if(input_ioctl(fd,cmd,arg,r))return true; if(cmd==0x40806685||cmd==0x408066c8){ seal(fd); r=0; return true; } if(cmd==0x80086601){ u64 v=0; sc(29,fd,cmd,(u64)&v); u8 c; if(sc(10,fd,(u64)"user.msh.sealed",(u64)&c,1)==1)v|=0x100000; *(u32*)arg=(u32)v; r=0; return true; } if(cmd==0xc0046686){ r=-61; return true; }
  if(binder_ioctl(fd,cmd,arg,r))return true; if(((cmd>>8)&255)!=0x77)return false; switch(cmd&255){ case 5: r=(arg&2)?0:sc(25,fd,1033,0x10); return true; case 1: case 7: case 8: r=0; return true; case 3: r=sc(N_ftruncate,fd,arg); return true; case 4:{ u32 st[32]; r=sc(N_fstat,fd,(u64)st); if(!r)r=*(i64*)&st[12]; return true; } case 6:{ i64 k=sc(25,fd,1034,0); r=k>0&&(k&0x10)?5:7; return true; } } return false; }
