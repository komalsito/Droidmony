// What render_service had given HUAWEI's GPU (/dev/hvgr0) when that reported an error, in a file for whoever looks for the reason: run/gpu.N, N being the how manieth render_service of this start it is.
// The kernel tells a program only that there was an error. What is written down here is the memory the GPU works with, as far as the program sees it too: queues, commands, descriptions of pictures. No files and no pictures of the screen
// (those come from elsewhere, dma-bufs, and are left out); small pictures of the surface, symbols for example, can be in it. tools/gpulog.py reads it.
#include "rt.h"
static const char RS[]="/system/bin/render_service";
bool gpu_rs(){ static int y; int v=__atomic_load_n(&y,__ATOMIC_RELAXED); if(!v){ v=prog&&eq(prog,RS)?1:-1; __atomic_store_n(&y,v,__ATOMIC_RELAXED); } return v>0; }
static i64 run_file(const char*n,u32 no,int flags){ char p[300]; if(!rootlen||rootlen>250)return -ENOENT; memcpy(p,root,rootlen); char*w=p+rootlen; for(const char*s="/../run/";*s;)*w++=*s++; while(*n)*w++=*n++; if(no<10)*w++=(char)('0'+no); *w=0; return sc(N_openat,-100,(u64)p,(u64)flags,0600); }
// HarmonyOS starts render_service again when it has ended, up to four times. Each of them can be given something else to try, and the log says what. The app removes run/gpu.try before a start (Journal.kt)
u32 gpu_try(){ static u32 t; u32 v=__atomic_load_n(&t,__ATOMIC_ACQUIRE); if(v)return v-1; v=1; if(gpu_rs()){ const i64 f=run_file("gpu.try",99,02|0100|02000000); if(f>=0){ char c=0; if(sc(N_read,f,(u64)&c,1)==1&&c>='1'&&c<='9')v=(u32)(c-'0')+1; if(v>9)v=9; c=(char)('0'+v); sc(N_lseek,f,0,0); sc(N_write,f,(u64)&c,1); sc(N_close,f); } }
  u32 was=0; if(!__atomic_compare_exchange_n(&t,&was,v,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))v=was; return v-1; }

// The pieces of memory the GPU got, the last 4096; those given back stay listed, marked
struct Piece { u64 at,pages,attribute; u32 kind,gone; }; static Piece pieces[4096]; static u32 npieces;
void gpu_got(u32 kind,u64 attribute,u64 at,u64 pages){ if(!gpu_rs())return; Piece&p=pieces[__atomic_fetch_add(&npieces,1,__ATOMIC_RELAXED)&4095]; p={at,pages,attribute,kind,0}; }
void gpu_gone(u64 at){ if(!gpu_rs()||!at)return; const u32 n=__atomic_load_n(&npieces,__ATOMIC_RELAXED); for(u32 i=0;i<n&&i<4096;i++){ Piece&p=pieces[(n-1-i)&4095]; if(p.at==at&&!p.gone){ p.gone=1; return; } } }

struct Rec { u64 at,len,more; u32 what,kind; }; // what: 1 a piece (more: its attributes, kind: whose; 0x100: given back), 2 a mapping (more: its place in the device), 3 a page, which follows
static const u64 MOST=12ul<<20; static u8 page[4096]; static u64 filled; static i64 out=-1;
static bool put(const void*p,u64 n){ if(sc(N_write,out,(u64)p,n)!=(i64)n)return false; filled+=n; return true; }
static u64 hex(const char*&p){ u64 v=0; for(;;p++){ const int d=*p>='0'&&*p<='9'?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:-1; if(d<0)return v; v=v<<4|(u64)d; } }
template<class F> static void each_mapping(F f){ const i64 m=sc(N_openat,-100,(u64)"/proc/self/maps",02000000); if(m<0)return; static char b[4096],l[512]; int k=0;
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
  sc(N_close,out); out=-1; say("msh: hvgr error written down: run/gpu.%d, %d KB\n",(u64)t,filled>>10); }
