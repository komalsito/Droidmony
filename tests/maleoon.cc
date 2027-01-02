// What HUAWEI's GPU driver finds behind a handle of ours (drivers/display/maleoon.h). On any computer: clang++ -std=c++20 tests/maleoon.cc -o /tmp/maleoon && /tmp/maleoon
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../drivers/display/maleoon.h"
static unsigned char h[0x38+MSH_PRIV*4+8]; static unsigned at(int o){ unsigned v; memcpy(&v,h+o,4); return v; }
static void make(unsigned f,unsigned st,unsigned by,unsigned rows,unsigned sz){ memset(h,0xa5,sizeof h); maleoon_priv(h+0x38,f,st,by,rows,sz,0x1234500000007ul); assert(at(0x140)==0xa5a5a5a5&&at(0x34)==0xa5a5a5a5); assert(at(0x84)==0x03141592&&at(0x98)==0&&at(0x58)==0&&at(0x38)==~0u&&at(0x3c)==~0u&&at(0x50)==7&&at(0x54)==0x12345); }
int main(){
  make(12,11264,4,1840,11264*1840); assert(at(0x40)==2816&&at(0x94)==11264*1840&&!at(0x5c)&&!at(0x60)&&!at(0x64)&&!at(0x68)); // the screen of a MatePad Pro
  make(12,256,4,65,256*65); assert(at(0x40)==64&&at(0x94)==20480); // whole pages
  make(24,1920,1,1081,1920*1082*3/2); assert(at(0x40)==1920&&at(0x5c)==1920&&at(0x60)==1920&&at(0x64)==1920*1082&&at(0x68)==1920*1082); // NV12: both colours begin in the same place
  make(28,1920,1,1080,1920*1080*3/2); assert(at(0x5c)==960&&at(0x64)==1920*1080&&at(0x68)==1920*1080+960*540); make(29,1920,1,1080,1920*1080*3/2); assert(at(0x68)==1920*1080&&at(0x64)==1920*1080+960*540);
  puts("maleoon: ok"); }
