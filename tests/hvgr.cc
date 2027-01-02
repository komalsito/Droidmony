// The larger import call of HUAWEI's newer GPU drivers, answered by a kernel that knows the small one (runtime/hvgr.h). On any computer: clang++ -std=c++20 tests/hvgr.cc -o /tmp/hvgr && /tmp/hvgr
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/hvgr.h"
typedef unsigned long u64; static u64 refused; static int calls; static HvgrImport1 seen; static const u64 AT=0x7bfec31000;
// Answers as a MatePad Pro's does: nothing at 8, the address at 16
static long kernel(unsigned cmd,void*p){ calls++; assert(cmd==HVGR_IMPORT1); memcpy(&seen,p,32); if(seen.attribute&refused||!seen.pages)return -12; if(seen.fd<0)return -9; u64 out[2]={ 0,AT }; memcpy((char*)p+8,out,16); return 0; }
int main(){
  // as a Maleoon 920's driver asked for the screen of a MatePad Pro; what is behind the one file is left over from before
  u64 w[11]={ 0x3000030,0x13cf,0x1600000001,0x718d67ae48,1,2,3,4,5,6,7 },o[11]; HvgrImport m; memcpy(&m,w,88); assert(m.count==1&&m.fd[0]==0x16&&m.pages==0x13cf);
  unsigned known=0; assert(!hvgr_import(m,known,kernel)&&calls==1&&known==0); assert(seen.attribute==0x3000030&&seen.gva==0&&seen.pages==0x13cf&&seen.fd==0x16); memcpy(o,&m,88); assert(o[0]==AT&&(unsigned)o[1]==1&&!memcmp(o+2,w+2,72));
  // a kernel that refuses what it does not know: asked once without, and from then on at once
  refused=0x3000000; calls=0; memcpy(&m,w,88); assert(!hvgr_import(m,known,kernel)&&calls==2&&known==1&&seen.attribute==0x30); calls=0; memcpy(&m,w,88); assert(!hvgr_import(m,known,kernel)&&calls==1&&m.attribute==AT);
  refused=~0x3fffful; known=0; calls=0; w[0]=0x3800033; memcpy(&m,w,88); assert(!hvgr_import(m,known,kernel)&&calls==3&&known==2&&seen.attribute==0x33);
  // what cannot be done leaves everything as it was
  refused=~0ul; known=0; memcpy(&m,w,88); assert(hvgr_import(m,known,kernel)==-12&&!memcmp(&m,w,88)&&known==0); refused=0; m.fd[0]=-1; calls=0; assert(hvgr_import(m,known,kernel)==-9&&calls==1); m.count=2; calls=0; assert(hvgr_import(m,known,kernel)==-22&&!calls); m.count=0; assert(hvgr_import(m,known,kernel)==-22);
  // setting up: only what was left on the stack goes; an older driver's 1 GB stays
  unsigned c[12]={ 0,0,0x8000000,0x3c,0x2000000,0,0x80000,0x80,0xa5a5a5a5,0x10,0x310509,7 },was[12]; memcpy(was,c,48); hvgr_configure(c); assert(c[8]==0); c[8]=was[8]; assert(!memcmp(c,was,48)); c[8]=1u<<30; hvgr_configure(c); assert(c[8]==1u<<30);
  // a queue's page as the driver of a Pura 80 Ultra fills it
  HvgrQueue q={}; q.number=4096; q.put=12; q.more[1]=1; assert((char*)&q.put-(char*)&q==0x14&&(char*)&q.priority-(char*)&q==0x1c&&(char*)&q.more[1]-(char*)&q==0x24);
  assert(hvgr_work(0x50010)&&hvgr_work(0x10400)&&hvgr_token(0x20070100)==7&&!hvgr_work(0x78072)&&!hvgr_work(0x84056)&&!hvgr_work(0x69056)&&!hvgr_work(0));
  assert(hvgr_ring_bytes(2)==0x180&&hvgr_ring_bytes(32)==0x540); hvgr_rings_set(q,0x70dff00000); assert(q.ring[0].at==0x70dff00000&&q.ring[0].words==(320+32*16384)/4&&q.ring[1].at==q.ring[0].at+4ul*q.ring[0].words&&q.ring[4].at+4ul*q.ring[4].words==0x70dff00000+hvgr_rings_bytes()&&!q.ring[5].at);
  for(auto&r:q.ring)assert(!(r.at&63)); assert(!hvgr_trial(0)&&hvgr_trial(1)==HVGR_OWN&&hvgr_trial(2)==HVGR_RINGS&&hvgr_trial(3)==7&&!hvgr_trial(4));
  puts("hvgr: ok"); }
