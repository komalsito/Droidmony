// The fences of a display driver that has none of the kernel's (drivers/link.h, runtime/fence.h). On any Linux: clang++ -std=c++20 -Iprotocol tests/fences.cc -o /tmp/fences && /tmp/fences
#undef NDEBUG
#include <assert.h>
#include "../drivers/link.h"
#include "../runtime/fence.h"
static bool over(int fd){ pollfd p={fd,POLLIN,0}; return poll(&p,1,0)==1; }
static bool count(int fd,unsigned long&n){ char p[64],b[256]; snprintf(p,64,"/proc/self/fdinfo/%d",fd); int f=open(p,O_RDONLY); ssize_t r=read(f,b,256); close(f); return r>0&&fence_count(b,(unsigned long)r,n); }
int main(){ unsigned long n=7; Ctx c; c.hvgr=true;
  // two layers of one picture, one of the next
  const int a=seq_fd(c,1),b=seq_fd(c,1),d=seq_fd(c,2); assert(a>=0&&b>=0&&d>=0&&a!=b); assert(!over(a)&&!over(b)&&!over(d)); assert(count(a,n)&&n==0); assert(fcntl(a,F_GETFD)&FD_CLOEXEC);
  // the mark that tells one from another (composer.cc) is the picture's, not the number's
  assert(!fcntl(a,10,40)&&fcntl(b,11)==40&&fcntl(d,11)==0);
  seq_done(c,1); assert(over(a)&&over(b)&&!over(d)); assert(count(b,n)&&n>0&&n<=now()); assert(seq_fd(c,1)==-1); // free already: no fence
  // it has ended for everybody who has it, whoever looked first, and stays so; the app may leave numbers out
  const int e=seq_fd(c,3),f=seq_fd(c,4); seq_done(c,4); assert(over(d)&&over(e)&&over(f)&&over(a)&&!c.pending); seq_done(c,2); assert(c.done==4);
  // what else a file may be
  int p[2]; assert(!pipe(p)); assert(!count(p[0],n)); const char t[]="pos:\t0\nflags:\t02\nmnt_id:\t15\neventfd-count:          1f3a77b\neventfd-id: 9\n"; assert(fence_count(t,sizeof t-1,n)&&n==0x1f3a77b); assert(!fence_count(t,45,n)); assert(!fence_count("",0,n));
  // the state, as HarmonyOS asks for it: how many parts first, then the parts
  SyncFile s={}; SyncPart q={}; fence_state(s,nullptr,0); assert(s.count==1&&s.status==0&&!strcmp(s.name,"msh screen")); fence_state(s,&q,123456789); assert(s.count==1&&s.status==1&&q.status==1&&q.when==123456789); fence_state(s,&q,0); assert(s.status==0&&q.status==0&&q.when==0);
  // no numbers are lost
  int at=0; for(u64 i=5;i<5000;i++){ const int k=seq_fd(c,i); assert(k>=0); at=k>at?k:at; close(k); seq_done(c,i); } assert(at<64);
  puts("fences: ok"); }
