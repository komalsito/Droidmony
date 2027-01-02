// What render_service had given HUAWEI's GPU (/dev/hvgr0) when that reported an error, in a file for whoever looks for the reason: run/gpu.N, N being the how manieth render_service of this start it is.
// The kernel tells a program only that there was an error. What is written down here is the memory the GPU works with, as far as the program sees it too: queues, commands, descriptions of pictures. No files and no pictures of the screen
// (those come from elsewhere, dma-bufs, and are left out); small pictures of the surface, symbols for example, can be in it. tools/gpulog.py reads it.
#include "rt.h"
#include "hvgr.h"
static const char RS[]="/system/bin/render_service";
bool gpu_rs(){ static int y; int v=__atomic_load_n(&y,__ATOMIC_RELAXED); if(!v){ v=prog&&eq(prog,RS)?1:-1; __atomic_store_n(&y,v,__ATOMIC_RELAXED); } return v>0; }
static i64 run_file(const char*n,u32 no,int flags){ char p[300]; if(!rootlen||rootlen>250)return -ENOENT; memcpy(p,root,rootlen); char*w=p+rootlen; for(const char*s="/../run/";*s;)*w++=*s++; while(*n)*w++=*n++; if(no<10)*w++=(char)('0'+no); *w=0; return sc(N_openat,-100,(u64)p,(u64)flags,0600); }
// HarmonyOS starts render_service again when it has ended, up to four times: the how manieth this is. The app removes run/gpu.try before a start (Journal.kt)
u32 gpu_try(){ static u32 t; u32 v=__atomic_load_n(&t,__ATOMIC_ACQUIRE); if(v)return v-1; v=1; if(gpu_rs()){ const i64 f=run_file("gpu.try",99,02|0100|02000000); if(f>=0){ char c=0; if(sc(N_read,f,(u64)&c,1)==1&&c>='1'&&c<='9')v=(u32)(c-'0')+1; if(v>9)v=9; c=(char)('0'+v); sc(N_lseek,f,0,0); sc(N_write,f,(u64)&c,1); sc(N_close,f); } }
  u32 was=0; if(!__atomic_compare_exchange_n(&t,&was,v,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))v=was; return v-1; }

// The pieces of memory the GPU got, the last 4096; those given back stay listed, marked
struct Piece { u64 at,pages,attribute; u32 kind,gone; }; static Piece pieces[4096]; static u32 npieces;
void gpu_got(u32 kind,u64 attribute,u64 at,u64 pages){ if(!gpu_rs())return; Piece&p=pieces[__atomic_fetch_add(&npieces,1,__ATOMIC_RELAXED)&4095]; p={at,pages,attribute,kind,0}; }
void gpu_gone(u64 at){ if(!gpu_rs()||!at)return; const u32 n=__atomic_load_n(&npieces,__ATOMIC_RELAXED); for(u32 i=0;i<n&&i<4096;i++){ Piece&p=pieces[(n-1-i)&4095]; if(p.at==at&&!p.gone){ p.gone=1; return; } } }

struct Queue { u64 page,entries,status,was[HVGR_TOKENS/64]; u32 id,put,sent; }; static Queue queues[4]; static u32 nqueues; // those that were used, see below
struct Rec { u64 at,len,more; u32 what,kind; }; // what: 1 a piece (more: its attributes, kind: whose; 0x100: given back), 2 a mapping (more: its place in the device), 3 a page, which follows
static const u64 MOST=12ul<<20; static u8 page[4096]; static u64 filled; static i64 out=-1;
static bool put(const void*p,u64 n){ if(sc(N_write,out,(u64)p,n)!=(i64)n)return false; filled+=n; return true; }
static u64 hex(const char*&p){ u64 v=0; for(;;p++){ const int d=*p>='0'&&*p<='9'?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:-1; if(d<0)return v; v=v<<4|(u64)d; } }
static void rest(u64 ms){ const u64 t[2]={ms/1000,ms%1000*1000000}; sc(N_nanosleep,(u64)t,0); }
static u64 now(){ u64 t[2]={}; sc(N_clock,1,(u64)t); return t[0]*1000+t[1]/1000000; }
template<class F> static void each_mapping(F f){ static u32 held; while(__atomic_exchange_n(&held,1,__ATOMIC_ACQUIRE))rest(1); struct Let{ ~Let(){ __atomic_store_n(&held,0,__ATOMIC_RELEASE); } } let; const i64 m=sc(N_openat,-100,(u64)"/proc/self/maps",02000000); if(m<0)return; static char b[4096],l[512]; int k=0;
  for(i64 n;(n=sc(N_read,m,(u64)b,sizeof b))>0;)for(i64 i=0;i<n;i++){ if(b[i]!='\n'){ if(k<511)l[k++]=b[i]; continue; } l[k]=0; k=0; const char*p=l; const u64 lo=hex(p); if(*p++!='-')continue; const u64 hi=hex(p); if(*p++!=' ')continue; const bool r=*p=='r'; while(*p&&*p!=' ')p++; while(*p==' ')p++; const u64 off=hex(p);
    while(*p&&*p!='/')p++; if(pre(p,"/dev/hvgr0"))f(lo,hi,off,r); }
  sc(N_close,m); }
static void pages_of(u64 lo,u64 hi){ for(u64 a=lo;a<hi&&filled<MOST;a+=4096){ if(!kread(a,page,4096))return; const u64*w=(const u64*)page; u64 any=0; for(int i=0;i<512;i++)any|=w[i]; if(!any)continue; const Rec r={a,4096,0,3,0}; if(!put(&r,sizeof r)||!put(page,4096))return; } }
/// Once for each render_service, at its first error and before the driver clears it away
void gpu_fault(u32 queue){ static u32 once; if(!gpu_rs()||__atomic_exchange_n(&once,1,__ATOMIC_ACQ_REL))return; const u32 t=gpu_try(); if((out=run_file("gpu.",t,01|0100|0200|02000000))<0)return;
  const u64 head[4]={0x31475550474d5348ul,queue,t,(u64)sc(N_getpid)}; put(head,sizeof head);
  const u32 n=__atomic_load_n(&npieces,__ATOMIC_ACQUIRE); for(u32 i=0;i<n&&i<4096;i++){ const Piece p=pieces[i]; const Rec r={p.at,p.pages<<12,p.attribute,1,p.kind|(p.gone?0x100u:0u)}; put(&r,sizeof r); }
  each_mapping([](u64 lo,u64 hi,u64 off,bool){ const Rec r={lo,hi-lo,off,2,0}; put(&r,sizeof r); });
  for(int big=0;big<2;big++)each_mapping([big](u64 lo,u64 hi,u64,bool r){ if(r&&hi-lo<=(64ul<<20)&&(hi-lo>(1ul<<20))==(big==1))pages_of(lo,hi); }); // the small ones first: queues and commands
  // the commands: pieces within one mapping of 4 GB. The entries of the queue are there too, with what it waits for right below
  for(const Queue&q:queues)if(q.entries>0x20000)pages_of(q.entries-0x20000,q.entries+0x20000);
  for(u32 i=0;i<n&&i<4096;i++){ const Piece p=pieces[i]; if(p.kind==3&&!p.gone&&p.pages<=4096)pages_of(p.at,p.at+(p.pages<<12)); }
  sc(N_close,out); out=-1; say("msh: hvgr error written down: run/gpu.%d, %d KB\n",(u64)t,filled>>10); }

// The driver clears a queue away before it tells the kernel that it has seen an error, so that nothing is left to look at by then. So the page in which the kernel says that there was one (1 in its first word) is looked at with every call render_service makes,
// of which there are many a second, and everything is written down at that moment. The first submission of each queue is waited for, a few milliseconds if all is well: if the GPU cannot do that, it cannot do anything.
u32 gpu_watched; static u64 began;
static bool failed(const Queue&q){ const u64 s=__atomic_load_n(&q.status,__ATOMIC_ACQUIRE); return s&&*(const volatile u32*)s==1; }
static u32 unfinished(const Queue&q,char*to,u32 room){ u64 is[HVGR_TOKENS/64]; to[0]=0; if(!kread(q.page+HVGR_DONE,is,sizeof is))return ~0u; u32 open=0,k=0; for(u32 i=0;i<q.put&&i<64;i++){ u32 w=0; if(!kread(q.entries+32*i,&w,4))return ~0u; if(!hvgr_work(w))continue; const u32 t=hvgr_token(w); const bool ok=(is[t/64]^q.was[t/64])>>(t&63)&1; if(!ok)open++;
    if(k+12<room){ for(int s=12;s>=0;s-=4)to[k++]="0123456789abcdef"[w>>s&15]; to[k++]=ok?'+':'-'; to[k++]=' '; } } to[k]=0; return open; }
// `nr` with its first two arguments: the call that is about to be made. Before a mapping goes, it is no longer looked at
void gpu_look(long nr,u64 a,u64 b){ const u32 n=__atomic_load_n(&nqueues,__ATOMIC_ACQUIRE); for(u32 i=0;i<n&&i<4;i++){ Queue&q=queues[i]; if(nr==N_munmap&&q.status-a<b){ __atomic_store_n(&q.status,0,__ATOMIC_RELEASE); continue; } if(!failed(q))continue;
    static u32 told; if(!__atomic_exchange_n(&told,1,__ATOMIC_ACQ_REL)){ __atomic_store_n(&gpu_watched,0,__ATOMIC_RELEASE); say("msh: hvgr ERROR on queue %d after %d submissions, %d ms after the first, seen before call %d\n",(u64)q.id,(u64)q.sent,now()-began,(u64)nr); gpu_fault(q.id); } return; } }
static Queue*queue_of(u32 id){ const u32 n=__atomic_load_n(&nqueues,__ATOMIC_ACQUIRE); for(u32 i=0;i<n&&i<4;i++)if(queues[i].id==id)return &queues[i]; return 0; }
void gpu_before(u32 id){ if(Queue*q=queue_of(id)){ __atomic_fetch_add(&q->sent,1,__ATOMIC_RELAXED); return; }
  static u32 held; while(__atomic_exchange_n(&held,1,__ATOMIC_ACQUIRE))rest(1); const u32 k=nqueues; if(k<4&&!queue_of(id)){ if(!began)began=now(); static Queue q; q={}; q.id=id; q.sent=1; u32 found=0; u64 hardware=0;
    each_mapping([&](u64 lo,u64 hi,u64,bool r){ for(u32 i=0;i<k;i++)if(queues[i].page==lo)return; if(hi-lo!=4096||!r||!kread(lo,page,4096))return; const HvgrQueue&h=*(const HvgrQueue*)page; if(h.number!=4096||!h.hardware||!h.entries||!h.put||h.put>64)return; found++; q.page=lo; hardware=h.hardware; q.entries=h.entries; q.put=h.put; memcpy(q.was,page+HVGR_DONE,sizeof q.was); });
    // the driver maps the status right after the hardware's side of the queue, which puts it right below that
    if(found==1&&hardware>4096&&kread(hardware-4096,page,4096)){ u64 any=0; for(int i=0;i<512;i++)any|=((const u64*)page)[i]; if(!any)q.status=hardware-4096; } if(found!=1)q.page=q.entries=0;
    say("msh: hvgr try %d: first submission on queue %d, page %x (%d found), status %x, %d entries\n",(u64)gpu_try(),(u64)id,q.page,(u64)found,q.status,(u64)q.put); queues[k]=q; __atomic_store_n(&nqueues,k+1,__ATOMIC_RELEASE); }
  __atomic_store_n(&held,0,__ATOMIC_RELEASE); }
void gpu_after(u32 id){ Queue*q=queue_of(id); if(!q||!q->page||q->sent!=1)return; char l[512]; u32 open=~0u; bool bad=false; const u64 t0=now(); u64 ms=0; for(;ms<3000;ms=now()-t0){ bad=failed(*q); open=unfinished(*q,l,sizeof l); if(bad||!open||(open==~0u&&ms>300))break; rest(1); }
  say("msh: hvgr first submission on queue %d %s after %d ms, work: %s\n",(u64)id,bad?"FAILED":!open?"finished":open==~0u?"cannot be looked at":"still not finished",ms,l); if(bad||(open&&open!=~0u))gpu_fault(id); else if(q->status)__atomic_store_n(&gpu_watched,1,__ATOMIC_RELEASE); }
