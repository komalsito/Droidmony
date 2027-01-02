// The larger import call of HUAWEI's newer GPU drivers, answered by a kernel that knows the small one (runtime/hvgr.h). On any computer: clang++ -std=c++20 tests/hvgr.cc -o /tmp/hvgr && /tmp/hvgr
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/hvgr.h"
typedef unsigned long u64; static u64 refused; static int calls,allocs,frees,unmapped; static HvgrImport1 seen; static u64 got,mapped; static const u64 AT=0x7bfec31000;
// Answers as a MatePad Pro's does: nothing at 8, the address at 16. The pages are there for the GPU only after the allocation, which wants as many as the files have (here 0x13cf each)
static long kernel(unsigned cmd,void*p){ u64*w=(u64*)p;
  if(cmd==HVGR_FREE){ assert(w[0]==AT); frees++; got=mapped=0; return 0; }
  if(cmd==HVGR_ALLOC1){ allocs++; assert(w[0]==9&&!w[3]&&!w[5]&&w[1]==seen.attribute); if(unmapped||w[4]!=AT||!got||(unsigned)w[2]!=got||w[2]>>32!=got)return -12; mapped=got; w[0]=w[1]; w[1]=0; w[2]=AT; return 0; }
  calls++; assert(cmd==HVGR_IMPORT1); memcpy(&seen,p,32); if(seen.attribute&refused||!seen.pages)return -12; if(seen.fd<0)return -9; assert(seen.gva==(got?AT:0)); if(got+0x13cf>seen.pages)return -12; got+=0x13cf; w[0]=0; w[1]=0; w[2]=AT; return 0; }
static void fresh(){ calls=allocs=frees=unmapped=0; got=mapped=0; }
int main(){
  // as a Maleoon 920's driver asked for the screen of a MatePad Pro; what is behind the one file is left over from before
  u64 w[11]={ 0x3000030,0x13cf,0x1600000001,0x718d67ae48,1,2,3,4,5,6,7 },o[11]; HvgrImport m; memcpy(&m,w,88); assert(m.count==1&&m.fd[0]==0x16&&m.pages==0x13cf);
  unsigned known=0; assert(!hvgr_import(m,known,0,kernel)&&calls==1&&allocs==1&&!frees&&known==0&&mapped==0x13cf); assert(seen.attribute==0x3000030&&seen.pages==0x13cf&&seen.fd==0x16); memcpy(o,&m,88); assert(o[0]==AT&&(unsigned)o[1]==1&&!memcmp(o+2,w+2,72));
  // a kernel that refuses what it does not know: asked once without, and from then on at once
  refused=0x3000000; fresh(); memcpy(&m,w,88); assert(!hvgr_import(m,known,0,kernel)&&calls==2&&allocs==1&&known==1&&seen.attribute==0x30); fresh(); memcpy(&m,w,88); assert(!hvgr_import(m,known,0,kernel)&&calls==1&&m.attribute==AT);
  refused=~0x3fffful; known=0; fresh(); w[0]=0x3800033; memcpy(&m,w,88); assert(!hvgr_import(m,known,0,kernel)&&calls==3&&known==2&&seen.attribute==0x33&&mapped);
  // the driver says more pages than the file has: what the file has counts. Without knowing that the second step is refused, and nothing is left behind
  refused=0; known=0; w[1]=0x13d0; fresh(); memcpy(&m,w,88); assert(hvgr_import(m,known,0,kernel)==-12&&!got&&frees>0&&!memcmp(&m,w,88)); fresh(); assert(!hvgr_import(m,known,0x13cf,kernel)&&mapped==0x13cf&&!frees);
  // three files as one
  fresh(); w[1]=3*0x13cf; memcpy(&m,w,88); m.count=3; m.fd[1]=5; m.fd[2]=6; assert(!hvgr_import(m,known,0,kernel)&&calls==3&&allocs==1&&mapped==3*0x13cf&&seen.fd==6&&m.attribute==AT);
  // what cannot be done leaves everything as it was
  w[1]=0x13cf; fresh(); unmapped=1; memcpy(&m,w,88); assert(hvgr_import(m,known,0,kernel)==-12&&frees==allocs&&!got&&!memcmp(&m,w,88)); fresh();
  refused=~0ul; known=0; memcpy(&m,w,88); assert(hvgr_import(m,known,0,kernel)==-12&&!allocs&&!frees&&!memcmp(&m,w,88)&&known==0); refused=0; fresh(); m.fd[0]=-1; assert(hvgr_import(m,known,0,kernel)==-9&&calls==1&&!allocs); fresh(); m.count=17; assert(hvgr_import(m,known,0,kernel)==-22&&!calls); m.count=0; assert(hvgr_import(m,known,0,kernel)==-22);
  // fences: what the driver of a Pura 80 Ultra writes, as Android's on a MatePad Pro does
  { const unsigned n[8]={ 0xfffbff60,0x6f,0x30383139,0x32303037,0x10,0,~0u,1 },a[8]={ 0xfffbff60,0x6f,0x30383139,0x32303037,0x10,~0u,1,0 }; HvgrFence f; memcpy(&f,n,32); const HvgrFence1 g=hvgr_fence(f); assert(!memcmp(&g,a,32)); }
  // setting up: only what was left on the stack goes; an older driver's 1 GB stays
  unsigned c[12]={ 0,0,0x8000000,0x3c,0x2000000,0,0x80000,0x80,0xa5a5a5a5,0x10,0x310509,7 },was[12]; memcpy(was,c,48); hvgr_configure(c); assert(c[8]==0); c[8]=was[8]; assert(!memcmp(c,was,48)); c[8]=1u<<30; hvgr_configure(c); assert(c[8]==1u<<30);
  // a queue's page as the driver of a Pura 80 Ultra fills it
  HvgrQueue q={}; q.number=4096; q.put=12; q.more[1]=1; assert((char*)&q.put-(char*)&q==0x14&&(char*)&q.priority-(char*)&q==0x1c&&(char*)&q.more[1]-(char*)&q==0x24);
  assert(hvgr_work(0x50010)&&hvgr_work(0x10400)&&hvgr_token(0x20070100)==7&&!hvgr_work(0x78072)&&!hvgr_work(0x84056)&&!hvgr_work(0x69056)&&!hvgr_work(0));
  puts("hvgr: ok"); }
