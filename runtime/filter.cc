// The net under the patched C library: any other place that makes one of our calls is caught by seccomp and answered in a signal handler.
#include "rt.h"
#include "calls.h"
struct Bpf{ u16 code; u8 jt,jf; u32 k; }; struct Prog{ u16 len; Bpf*f; };
static const u16 nrs[]={
#define X(n) n,
CALLS(X)
#undef X
};
enum{ NC=sizeof nrs/2 };
// The number is looked at first: the kernel then remembers for each harmless call that it is always allowed, and does not even run the filter.
int install_filter(){ static Bpf f[600]; int n=0; auto op=[&](u16 c,u32 k,u8 t=0,u8 e=0){ f[n++]={c,t,e,k}; }; op(0x20,0);
  // ranges of allowed / caught numbers, searched by halves
  u32 b[2*NC+2]; int nb=0; for(int i=0;i<NC;i++){ if(!i||nrs[i]!=nrs[i-1]+1){ b[nb++]=nrs[i]; } if(i==NC-1||nrs[i+1]!=nrs[i]+1)b[nb++]=nrs[i]+1; }
  struct R{ static void go(Bpf*f,int&n,u32*b,int lo,int hi){ if(lo==hi){ f[n++]={0x06,0,0,(lo&1)?1u:0x7fff0000u}; return; } int m=(lo+hi)/2; int at=n++; int l0=n; go(f,n,b,lo,m); int len=n-l0; f[at]={0x35,0,0,b[m]}; if(len>255)die("filter too long"); f[at].jt=(u8)len; go(f,n,b,m+1,hi); } };
  R::go(f,n,b,0,nb);  // returns 1 (= a mark) where the call is ours; replaced now by the look at where it came from
  int end=n; for(int i=1;i<end;i++)if(f[i].code==0x06&&f[i].k==1)f[i]={0x05,0,0,(u32)(end-i-1)};
  op(0x20,12); op(0x15,(u32)(RT_BASE>>32),0,2); op(0x20,8); op(0x35,(u32)(RT_END-RT_BASE),0,1); op(0x06,0x00030000); op(0x06,0x7fff0000);
  Prog p={(u16)n,f}; i64 r=sc(N_prctl,38,1,0,0,0); if(r)return r; return sc(N_prctl,22,2,(u64)&p); }
struct Info{ int sig,err,code,pad; u64 addr; int nr; u32 arch; };
struct Uc{ u64 flags,link,ss_sp; int ss_flags,p0; u64 ss_size; u64 mask; u8 p1[120]; u64 p2; u64 fault; u64 x[31]; u64 sp,pc,pstate; };
u64*sig_mask_of_caller; // unused by patched calls
extern "C" void rt_sigreturn();
static u64 nsig;
static void on_sys(int,Info*i,Uc*u){ if(i->code!=1){ return; } if(u->pc-RT_BASE<RT_END-RT_BASE){ static u64 told[8]; u32 n=(u32)u->x[8]; if(n<512&&!(told[n>>6]>>(n&63)&1)){ told[n>>6]|=1ul<<(n&63); say("[refused by Android] call %d\n",(u64)n); } u->x[0]=-ENOSYS; return; }  // Android's own filter for apps
  if(trace&&__atomic_fetch_add(&nsig,1,0)<200)say("[sigsys] call %d from %x\n",(u64)u->x[8],u->pc);
  const u64 keep=keep_mask();
  if(u->x[8]==135){ u64 o=u->mask,*s=(u64*)u->x[1]; if(s){ u64 m=*s; u->mask=u->x[0]==0?o|m:u->x[0]==1?o&~m:m; u->mask&=~keep; } if(u->x[2])*(u64*)u->x[2]=o; u->x[0]=0; return; }
  u->mask&=~keep; u->x[0]=rt_sys(u->x); }
struct Ksa{ void*h; u64 flags; void*rest; u64 mask; };
bool kread(u64 ad,void*out,u64 n){ int p[2]={-1,-1}; if(ad<4096||sc(59,(u64)p,02000000))return false; bool ok=sc(N_write,p[1],ad,n)==(i64)n&&sc(N_read,p[0],(u64)out,n)==(i64)n; sc(N_close,p[0]); sc(N_close,p[1]); return ok; }
#ifdef __aarch64__
static inline u64 xpac(u64 p){ register u64 r asm("x30")=p; asm volatile("hint #7":"+r"(r)); return r; }
#else
static inline u64 xpac(u64 p){ return p&0x0000fffffffffffful; }
#endif
static void on_ill(int sig,Info*i,Uc*u){
  u32 insn=0xffffffffu;
  if(i->code==2&&u->pc>=4096&&!(u->pc&3)&&kread(u->pc,&insn,4)){
    u64 orig_pc=u->pc; bool hit=true;
    if(insn==0xd50323ffu||insn==0xd50323bfu||insn==0xd50323dfu||insn==0xd503239fu){ u->x[30]=xpac(u->x[30]); u->pc+=4; }
    else if(insn==0xd50321dfu||insn==0xd503219fu){ u->x[17]=xpac(u->x[17]); u->pc+=4; }
    else if(insn==0xd65f0fffu||insn==0xd65f0bffu){ u->x[30]=xpac(u->x[30]); u->pc=u->x[30]; }
    else if((insn&0xfffff000u)==0xdac11000u||(insn&0xfffff3e0u)==0xdac133e0u){ u32 rd=insn&31; if(rd<31)u->x[rd]=xpac(u->x[rd]); u->pc+=4; }
    else hit=false;
    if(hit){ u->pstate&=~(3ul<<10); static u32 nf; if(__atomic_fetch_add(&nf,1,__ATOMIC_RELAXED)<4)say("msh: fpac-fix prog=%s pid=%d pc=%x\n",prog?prog:"?",(u64)sc(N_getpid),orig_pc); return; }
  }
  Ksa d={0,0,0,0}; sc(N_sigaction,(u64)sig,(u64)&d,0,8);
  u64 m=1ul<<((u32)sig-1); sc(N_sigprocmask,1,(u64)&m,0,8);
  sc(N_tgkill,(u64)sc(N_getpid),(u64)sc(N_gettid),(u64)sig); }
static void on_crash(int sig,Info*i,Uc*u){
  u64 pid=(u64)sc(N_getpid),tid=(u64)sc(N_gettid);
  static volatile u32 busy;
  if(!__atomic_exchange_n(&busy,1,__ATOMIC_ACQ_REL)){
    u32 insn=0xffffffffu,prev=0xffffffffu;
    kread(u->pc&~3ul,&insn,4); kread((u->pc&~3ul)-4,&prev,4);
    say("msh: crash prog=%s pid=%d tid=%d sig=%d code=%d addr=%x pc=%x x30=%x sp=%x x29=%x pstate=%x\n",
        prog?prog:"?",pid,tid,(u64)(u32)sig,(u64)(i64)i->code,i->addr,u->pc,u->x[30],u->sp,u->x[29],u->pstate);
    say("msh: crash x0=%x x1=%x x2=%x x3=%x x8=%x insn=%x prev=%x\n",
        u->x[0],u->x[1],u->x[2],u->x[3],u->x[8],(u64)insn,(u64)prev);
    auto strip_pac=[](u64 a)->u64{ return (a>=4096&&(a>>48)!=0&&(a>>48)!=0xffff)?xpac(a):a; };
    u64 addrs[14]; bool hit[14]={}; int na=0;
    addrs[na++]=strip_pac(u->pc);
    addrs[na++]=strip_pac(u->x[30]);
    u64 fp=u->x[29];
    for(int k=0;k<12&&fp>=4096&&!(fp&7);k++){
      u64 fr[2]={0,0}; if(!kread(fp,fr,16))break;
      u64 ra=strip_pac(fr[1]); if(ra>=4096)addrs[na++]=ra;
      if(fr[0]<=fp||fr[0]-fp>(1ul<<20))break;
      fp=fr[0];
    }
    auto hex=[](const char*&p)->u64{
      u64 v=0;
      while((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f')||(*p>='A'&&*p<='F')){
        char c=*p++;
        v=(v<<4)|(c<='9'?(u64)(c-'0'):c<='F'?(u64)(c-'A'+10):(u64)(c-'a'+10));
      }
      return v;
    };
    auto check_line=[&](char*ln){
      const char*p=ln;
      u64 lo=hex(p); if(*p!='-')return; p++;
      u64 hi=hex(p); if(*p!=' '||hi<=lo)return; p++;
      while(*p==' ')p++; while(*p&&*p!=' ')p++; // perms
      while(*p==' ')p++; u64 off=hex(p); // file offset
      while(*p==' ')p++; while(*p&&*p!=' ')p++; // dev
      while(*p==' ')p++; while(*p&&*p!=' ')p++; // inode
      while(*p==' ')p++;
      const char*nm=*p?p:"[anon]";
      if(rootlen>0&&pre(nm,root)&&nm[rootlen]=='/')nm+=rootlen;
      else { for(const char*q=nm;*q;q++)if(pre(q,"/root/")){ nm=q+5; break; } }
      for(int k=0;k<na;k++)if(!hit[k]&&addrs[k]>=lo&&addrs[k]<hi){
        hit[k]=true;
        say("msh: crash #%d %x = %s+0x%x (vma+0x%x)\n",(u64)k,addrs[k],nm,off+(addrs[k]-lo),addrs[k]-lo);
      }
    };
    i64 mfd=sc(N_openat,-100,(u64)"/proc/self/maps",02000000);
    if(mfd>=0){
      char buf[2048],ln[512]; int ll=0;
      for(;;){
        i64 n=sc(N_read,mfd,(u64)buf,sizeof buf); if(n<=0)break;
        for(i64 j=0;j<n;j++){ char c=buf[j]; if(c=='\n'){ ln[ll]=0; check_line(ln); ll=0; } else if(ll<511)ln[ll++]=c; }
      }
      if(ll>0){ ln[ll]=0; check_line(ln); }
      sc(N_close,mfd);
    }
    for(int k=0;k<na;k++)if(!hit[k])say("msh: crash #%d %x = (unmapped)\n",(u64)k,addrs[k]);
  }
  Ksa d={0,0,0,0}; sc(N_sigaction,(u64)sig,(u64)&d,0,8);
  u64 m=1ul<<((u32)sig-1); sc(N_sigprocmask,1,(u64)&m,0,8);
  sc(N_tgkill,pid,tid,(u64)sig); }
void install_sigill(){ Ksa a={(void*)on_ill,0x4|0x40000000|0x04000000,(void*)rt_sigreturn,0}; sc(N_sigaction,4,(u64)&a,0,8); u64 m=1ul<<3; sc(N_sigprocmask,1,(u64)&m,0,8); }
void install_crash(){ Ksa a={(void*)on_crash,0x4|0x40000000|0x04000000,(void*)rt_sigreturn,0}; static const u64 sigs[]={6,7,8,11}; for(u64 s:sigs)sc(N_sigaction,s,(u64)&a,0,8); u64 m=keep_mask(); sc(N_sigprocmask,1,(u64)&m,0,8); }
void install_sigsys(){ Ksa a={(void*)on_sys,0x4|0x40000000|0x08000000|0x04000000|0x10000000,(void*)rt_sigreturn,0}; sc(N_sigaction,31,(u64)&a,0,8); u64 m=keep_mask(); sc(N_sigprocmask,1,(u64)&m,0,8); }
