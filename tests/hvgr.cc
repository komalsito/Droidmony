// The larger import call of HUAWEI's newer GPU drivers, answered by a kernel that knows the small one (runtime/hvgr.h). On any computer: clang++ -std=c++20 tests/hvgr.cc -o /tmp/hvgr && /tmp/hvgr
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/hvgr.h"
typedef unsigned long u64; static u64 refused,next=0x7bfec31000; static int calls; static HvgrImport1 seen;
// Answers as a MatePad Pro's does: nothing at 8, the address at 16
static long kernel(unsigned cmd,void*p){ calls++; assert(cmd==HVGR_IMPORT1); memcpy(&seen,p,32); if(seen.attribute&refused||!seen.pages)return -12; if(seen.fd<0)return -9; u64 out[2]={ 0,next }; next-=seen.pages<<12; memcpy((char*)p+8,out,16); return 0; }
// A driver that wants a buffer until it finds an address in the answer. `read`: 0 if there is none for it
template<class R> static u64 draw(HvgrSeen&s,u64 file,R read,int&tries){ for(tries=1;tries<=40;tries++){ u64 w[11]={ 0x3000030,0x13cf,0x1600000001,0x765a4fae48,1,2,3,4,5,6,7 }; HvgrImport m; memcpy(&m,w,88); unsigned known=0; u64 gva=0; assert(!hvgr_import(m,known,gva,kernel)); hvgr_answer(w,hvgr_form(s,file,gva),gva,m.pages); if(u64 g=read(w)){ assert(g==gva); return g; } } return 0; }
int main(){
  // as a Maleoon 920's driver asked for the screen of a MatePad Pro; what is behind the one file is left over from before
  u64 w[11]={ 0x3000030,0x13cf,0x1600000001,0x718d67ae48,1,2,3,4,5,6,7 }; HvgrImport m; memcpy(&m,w,88); assert(m.count==1&&m.fd[0]==0x16&&m.pages==0x13cf);
  unsigned known=0; u64 gva=0; assert(!hvgr_import(m,known,gva,kernel)&&calls==1&&known==0&&gva==0x7bfec31000); assert(seen.attribute==0x3000030&&seen.gva==0&&seen.pages==0x13cf&&seen.fd==0x16);
  // a kernel that refuses what it does not know: asked once without, and from then on at once
  refused=0x3000000; calls=0; assert(!hvgr_import(m,known,gva,kernel)&&calls==2&&known==1&&seen.attribute==0x30); calls=0; assert(!hvgr_import(m,known,gva,kernel)&&calls==1);
  refused=~0x3fffful; known=0; calls=0; m.attribute=0x3800033; assert(!hvgr_import(m,known,gva,kernel)&&calls==3&&known==2&&seen.attribute==0x33);
  refused=~0ul; known=0; assert(hvgr_import(m,known,gva,kernel)==-12&&known==0); refused=0; m.fd[0]=-1; calls=0; assert(hvgr_import(m,known,gva,kernel)==-9&&calls==1); m.count=2; calls=0; assert(hvgr_import(m,known,gva,kernel)==-22&&!calls); m.count=0; assert(hvgr_import(m,known,gva,kernel)==-22);
  // wherever a driver looks, it gets the address, and never something else for it
  int t; { HvgrSeen s{}; assert(draw(s,1,[](u64*o){ return o[1]; },t)&&t==1); } { HvgrSeen s{}; assert(draw(s,1,[](u64*o){ return o[0]?0:o[2]; },t)&&t==1); } { HvgrSeen s{}; assert(draw(s,1,[](u64*o){ return o[1]==0x13cf?o[0]:0; },t)&&t==4&&s.form==1); }
  { HvgrSeen s{}; assert(draw(s,1,[](u64*o){ return o[0]; },t)&&s.form==1); } { HvgrSeen s{}; assert(draw(s,1,[](u64*o){ return o[0]&&o[0]==o[1]?o[1]:0; },t)&&s.form==2); } for(int at=3;at<11;at++){ HvgrSeen s{}; assert(draw(s,1,[&](u64*o){ return o[at]>0x1000000000&&o[at]!=0x765a4fae48&&!o[0]?o[at]:0; },t)&&s.form==3&&t<=10); }
  { HvgrSeen s{}; assert(!draw(s,1,[](u64*){ return 0ul; },t)&&s.form==HVGR_FORMS-1); } // and if nothing helps it ends with the last
  // a driver that is content keeps its form: three buffers, two threads that each take them in once, for as long as it likes; and a buffer taken in anew each time it was given back
  { HvgrSeen s{}; auto ok=[](u64*o){ return o[1]; }; for(int r=0;r<200;r++)for(u64 f=1;f<=3;f++){ u64 a=draw(s,r*10+f,ok,t),b=draw(s,r*10+f,ok,t); if(r&1){ assert(hvgr_freed(s,a)&&hvgr_freed(s,b)&&!hvgr_freed(s,a)); } } assert(s.form==0); for(int r=0;r<200;r++)assert(hvgr_freed(s,draw(s,7,ok,t))); assert(s.form==0); }
  puts("hvgr: ok"); }
