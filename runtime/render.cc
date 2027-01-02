// What render_service needs of the runtime for the pictures it has on HUAWEI's GPU (/dev/hvgr0): the same buffer is brought in a few times at most (hvgr.h), and the thread that puts layers together with the GPU gives its pictures back (posts.h).
#include "arena.h"
#include "hvgr.h"
#include "posts.h"
static Lock held; static HvgrShelf<1024> shelf; static u32 brought,back,shared; static int first=-1;
struct Held{ Held(){ lock(held); } ~Held(){ unlock(held); } };
static u64 file_no(int fd){ u64 st[16]; return sc(N_fstat,(u64)(u32)fd,(u64)st)?0:st[1]; }
static u64 hex(const char*&p){ u64 v=0; for(;;p++){ const int d=*p>='0'&&*p<='9'?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:-1; if(d<0)return v; v=v<<4|(u64)d; } }
/// Where a library of the firmware begins in memory
static u64 library(const char*name){ const u64 len=strlen(name); const i64 m=sc(N_openat,-100,(u64)"/proc/self/maps",02000000); if(m<0)return 0; static char b[4096],l[512]; u64 k=0,at=0;
  for(i64 n;!at&&(n=sc(N_read,m,(u64)b,sizeof b))>0;)for(i64 i=0;i<n&&!at;i++){ if(b[i]!='\n'){ if(k<511)l[k++]=b[i]; continue; } l[k]=0; if(k>len&&eq(l+k-len,name)){ const char*p=l; const u64 lo=hex(p); while(*p&&*p!=' ')p++; while(*p==' ')p++; while(*p&&*p!=' ')p++; while(*p==' ')p++; if(!hex(p))at=lo; } k=0; }
  sc(N_close,m); return at; }
// Called with the lock held. Another screen has a thread of its own for this, with the same slip, so it is looked at again when buffers pile up
static void mend(){ static u32 tries; if(tries>=16)return; tries++; auto read=[](posts_w a,void*to,posts_w n){ return kread(a,to,n); }; static u64 map; if(!map){ const u64 lib=library("/lib2d_graphics.z.so"); map=lib?posts_symbol(lib,posts_name,read):0; if(!map){ if(tries<3)say("msh: render_service: no table of post functions (library %x)\n",lib); return; } }
  const Posts p=posts_mend(map,read,[](posts_w w){ __atomic_store_n((u64*)w,0ul,__ATOMIC_RELEASE); });
  if(tries==1&&!p.dead){ u64 m[4],n[9],c=0; if(kread(map,m,32))for(u64 at=m[2],i=0;at&&i<8&&kread(at,n,72);at=n[0],i++){ u64 v[6]={}; c=0; if(kread(n[4]-8,v,48))kread(v[5],&c,8); say("msh: post function %d: context %x, caught %x %x, its own place %d, type %x, at its end %x\n",i,n[2],n[5],n[6],(u64)(n[8]==at+32),v[0],c); } } // not as expected: what there is
  static Posts was; if(!p.dead&&tries>1&&p.all==was.all&&p.live==was.live&&p.table==was.table)return; was=p;
  say("msh: render_service: post functions %s: %d, of these %d in order, %d without anything caught, %d not known, %d that lost their thread and were taken out\n",p.table>0?"looked at":"LOOK DIFFERENT",(u64)p.all,(u64)p.live,(u64)p.plain,(u64)p.other,(u64)p.dead); }
/// Before an import: an address the buffer has already on this device, or 0. `file` is what import_new wants to know afterwards
u64 import_again(u32 dev,int fd,u64 attribute,u64 pages,u64&file){ if(!(file=file_no(fd)))return 0; Held h; if(first<0)first=(int)dev; else if((int)dev!=first){ static u32 other; if(!other++)mend(); } // the first device is the one that draws the surface; the next to be used puts layers together
  const u64 at=shelf.again(dev,file,attribute,pages,4); if(at){ const u32 n=++shared; if(!(n&(n-1))){ say("msh: hvgr the same buffer again dev=%d file=%d: %d times so far; %d brought, %d given back\n",(u64)dev,(u64)fd,(u64)n,(u64)brought,(u64)back); mend(); } } return at; }
void import_new(u32 dev,u64 file,u64 attribute,u64 pages,u64 at){ Held h; shelf.add(dev,file,attribute,pages,at); const u32 n=++brought; if(n>=64&&!(n&(n-1)))say("msh: hvgr buffers: %d brought, %d given back, %d shared\n",(u64)n,(u64)back,(u64)shared); }
/// Before something is given back: is it a buffer that somebody still uses?
bool import_kept(u32 dev,u64 at){ Held h; bool mine=false; for(u32 i=0;i<shelf.top&&!mine;i++)mine=shelf.e[i].users&&shelf.e[i].dev==dev&&shelf.e[i].at==at; if(!mine)return false; back++; return shelf.kept(dev,at); }
void import_forget(u32 dev){ Held h; shelf.forget(dev); if(first==(int)dev)first=-1; }
