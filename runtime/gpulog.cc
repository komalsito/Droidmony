// What render_service had given HUAWEI's GPU (/dev/hvgr0) when that reported an error, in a file for whoever looks for the reason: run/gpu.N, N being the how manieth render_service of this start it is.
// The kernel tells a program only that there was an error. What is written down here is the memory the GPU works with, as far as the program sees it too: queues, commands, descriptions of pictures. No files and no pictures of the screen
// (those come from elsewhere, dma-bufs, and are left out); small pictures of the surface, symbols for example, can be in it. tools/gpulog.py reads it.
#include "rt.h"
#include "hvgr.h"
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

static struct { u64 page,entries,own,was[HVGR_TOKENS/64]; u32 put,ownpages; } first; // the first submission, see below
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
  if(first.entries>0x20000)pages_of(first.entries-0x20000,first.entries+0x20000);
  for(u32 i=0;i<n&&i<4096;i++){ const Piece p=pieces[i]; if(p.kind==3&&!p.gone&&p.pages<=4096)pages_of(p.at,p.at+(p.pages<<12)); }
  sc(N_close,out); out=-1; say("msh: hvgr error written down: run/gpu.%d, %d KB\n",(u64)t,filled>>10); }

// The first picture. The driver clears the queue away before it says that there was an error, so from here on that is looked at: how long it takes, what was finished, and everything is written down at that very moment
static u64 status; static u32 sent; static u64 began; // status: the page in which the kernel says that there was an error (1 in its first word, nothing else). The driver maps it right after the hardware's side of the queue, which puts it right below that
static u64 share(i64 fd,u64 pages){ u64 a[6]={2,0x437,pages<<32|pages,0,0,0}; if(const i64 r=sc(N_ioctl,fd,0xc0305300ul,(u64)a)){ say("msh: hvgr trial: no memory (%d)\n",r); return 0; } const i64 m=sc(N_mmap,0,pages<<12,3,1,fd,a[2]); if(m<0&&m>-4096){ say("msh: hvgr trial: no mapping (%d)\n",m); return 0; } gpu_got(2,0x437,(u64)m,pages); return (u64)m; } // for the program and the GPU at the same address, with the processor's cache as the driver has it
static void own_picture(i64 fd){ const u32 n=__atomic_load_n(&npieces,__ATOMIC_ACQUIRE); u32 done=0; for(u32 i=0;i<n&&i<4096;i++){ const Piece s=pieces[i]; if(s.kind!=9||s.gone||!s.pages)continue;
    for(u32 k=0;k<n&&k<4096;k++){ const Piece c=pieces[k]; if(c.kind!=3||c.gone||!(c.attribute&2)||c.pages>1024)continue; for(u64 a=c.at;a<c.at+(c.pages<<12);a+=4096){ if(!kread(a,page,4096))break; for(int w=0;w<512;w++)if(((const u64*)page)[w]==s.at){ if(!first.own){ first.own=share(fd,s.pages); first.ownpages=(u32)s.pages; if(!first.own)return; } if(s.pages<=first.ownpages){ *(volatile u64*)(a+8*w)=first.own; done++; } } } } }
  say("msh: hvgr trial: a picture of its own at %x instead of the screen's, in %d places\n",first.own,(u64)done); }
static bool failed(){ u32 v[16]; if(!status||!kread(status,v,sizeof v)||v[0]!=1)return false; for(int i=1;i<16;i++)if(v[i])return false; return true; }
static u32 unfinished(char*to,u32 room){ u64 is[HVGR_TOKENS/64]; if(!kread(first.page+HVGR_DONE,is,sizeof is))return ~0u; u32 open=0,k=0; for(u32 i=0;i<first.put&&i<64;i++){ u32 w=0; if(!kread(first.entries+32*i,&w,4))return ~0u; if(!hvgr_work(w))continue; const u32 t=hvgr_token(w); const bool ok=(is[t/64]^first.was[t/64])>>(t&63)&1; if(!ok)open++;
    if(k+12<room){ for(int s=12;s>=0;s-=4)to[k++]="0123456789abcdef"[w>>s&15]; to[k++]=ok?'+':'-'; to[k++]=' '; } } to[k]=0; return open; }
void gpu_before(i64 fd,u32 queue){ const u32 no=__atomic_fetch_add(&sent,1,__ATOMIC_ACQ_REL); if(no){ if(no<40&&failed()){ static u32 told; if(!__atomic_exchange_n(&told,1,__ATOMIC_RELAXED))say("msh: hvgr error seen before submission %d, %d ms after the first\n",(u64)no+1,now()-began); gpu_fault(queue); } return; }
  const u32 t=gpu_try(),what=hvgr_trial(t); began=now(); u32 found=0; u64 hardware=0;
  each_mapping([&](u64 lo,u64 hi,u64,bool r){ if(hi-lo!=4096||!r||!kread(lo,page,4096))return; const HvgrQueue&q=*(const HvgrQueue*)page; if(q.number==4096&&q.hardware&&q.entries){ if(!q.put||q.put>64)return; found++; first.page=lo; hardware=q.hardware; first.entries=q.entries; first.put=q.put; memcpy(first.was,page+HVGR_DONE,sizeof first.was); } });
  if(found==1&&hardware>4096&&kread(hardware-4096,page,4096)){ u64 any=0; for(int i=0;i<512;i++)any|=((const u64*)page)[i]; if(!any)status=hardware-4096; }
  say("msh: hvgr try %d: first submission, queue %d, page %x (%d found), status %x, %d entries\n",(u64)t,(u64)queue,first.page,(u64)found,status,(u64)first.put); if(found!=1){ first.page=0; return; }
  HvgrQueue&q=*(HvgrQueue*)first.page; if(what&HVGR_OWN)own_picture(fd);
  if(what&HVGR_RINGS){ const u64 n=(hvgr_rings_bytes()+4095)>>12; if(const u64 m=share(fd,n)){ hvgr_rings_set(q,m); say("msh: hvgr trial: larger rings at %x, %d pages\n",m,n); } }
  if(what&HVGR_WORD9){ say("msh: hvgr trial: word 9 was %d\n",(u64)q.more[1]); q.more[1]=0; } __atomic_thread_fence(__ATOMIC_SEQ_CST); }
void gpu_after(u32 queue){ static u32 once; if(!first.page||__atomic_exchange_n(&once,1,__ATOMIC_ACQ_REL))return; static char l[512]; u32 open=~0u; bool bad=false; const u64 t0=now(); u64 ms=0; for(;ms<6000;ms=now()-t0){ bad=failed(); open=unfinished(l,sizeof l); if(bad||!open||(open==~0u&&ms>500))break; rest(1); }
  say("msh: hvgr first submission %s after %d ms, work: %s\n",bad?"FAILED":!open?"finished":open==~0u?"cannot be looked at":"still not finished",ms,l); if(bad||open)gpu_fault(queue);
  if(first.own){ u32 a[2]={},b[2]={}; kread(first.own,a,8); kread(first.own+((u64)first.ownpages<<11),b,8); say("msh: hvgr trial: its own picture begins %x %x, middle %x %x\n",(u64)a[0],(u64)a[1],(u64)b[0],(u64)b[1]); } }
