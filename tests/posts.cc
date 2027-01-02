// The slip of HarmonyOS 7's render_service that runtime/posts.h puts right, made once more with the classes as OpenHarmony has them, and the correction of it. Needs LLVM's C++ library, which is HarmonyOS' too:
// clang++ -stdlib=libc++ -std=c++20 -O2 -fomit-frame-pointer -rdynamic tests/posts.cc -o /tmp/posts && /tmp/posts; once with -fno-rtti as well
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/uio.h>
#include <unistd.h>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>
#include "../runtime/posts.h"
using Task=std::function<void()>; using Post=std::function<void(const Task&)>;
namespace OHOS::Rosen::Drawing { struct SkiaGPUContext { void*gr; void RegisterPostFunc(const Post&f){ contextPostMap_[uintptr_t(gr)]=f; } static Post GetPostFunc(void*c){ return contextPostMap_.count(uintptr_t(c))?contextPostMap_[uintptr_t(c)]:nullptr; } __attribute__((visibility("default"))) static std::unordered_map<uintptr_t,Post> contextPostMap_; };
  std::unordered_map<uintptr_t,Post> SkiaGPUContext::contextPostMap_={}; }
using OHOS::Rosen::Drawing::SkiaGPUContext;
struct RSRenderComposer : std::enable_shared_from_this<RSRenderComposer> { SkiaGPUContext secret{(void*)0x1000},usual{(void*)0x2000}; std::vector<Task> queue; void PostTask(const Task&t){ queue.push_back(t); }
  void ContextRegisterPostTask(){ secret.RegisterPostFunc([this](const Task&t){ PostTask(t); }); auto weakThis=weak_from_this(); usual.RegisterPostFunc([weakThis](const Task&t){ if(auto sp=weakThis.lock())sp->PostTask(t); }); }
  RSRenderComposer(){ ContextRegisterPostTask(); } };
struct Late : std::enable_shared_from_this<Late> { SkiaGPUContext c{(void*)0x5000}; int n=0; void start(){ auto w=weak_from_this(); c.RegisterPostFunc([w](const Task&){ if(auto s=w.lock())s->n++; }); } };
static std::vector<Task> uni; static int given; static void image_goes(int context){ auto f=SkiaGPUContext::GetPostFunc((void*)(uintptr_t)context); if(f)f([]{ given++; }); else given++; }
int main(){ SkiaGPUContext a{(void*)0x3000},b{(void*)0x4000}; a.RegisterPostFunc([](const Task&t){ uni.push_back(t); }); int here=0; b.RegisterPostFunc([&here](const Task&){ here++; }); auto composer=std::make_shared<RSRenderComposer>(); auto late=std::make_shared<Late>(); late->start();
  for(int i=0;i<5;i++)image_goes(0x2000); assert(!given&&composer->queue.empty()); // this is the slip: nobody will ever give them back
  auto read=[](posts_w at,void*to,posts_w n){ iovec l{to,n},r{(void*)at,n}; return process_vm_readv(getpid(),&l,1,&r,1,0)==(ssize_t)n; }; auto take=[](posts_w w){ *(volatile posts_w*)w=0; };
  FILE*f=fopen("/proc/self/maps","r"); unsigned long base=0; assert(f&&fscanf(f,"%lx",&base)==1); fclose(f); const posts_w at=posts_symbol(base,posts_name,read); assert(at==(posts_w)&SkiaGPUContext::contextPostMap_&&!posts_symbol(base,"_ZN4OHOS5Rosen4NoneE",read)&&!posts_symbol(0x1000,posts_name,read));
  Posts p=posts_mend(at,read,take); assert(p.table==1&&p.all==5&&p.live==1&&p.plain==3&&!p.other&&p.dead==1); p=posts_mend(at,read,take); assert(p.all==5&&!p.dead); assert(!posts_mend(0,read,take).table&&posts_mend(base,read,take).table==-1);
  for(int i=0;i<5;i++)image_goes(0x2000); assert(given==5); given=0; for(int c:{0x1000,0x3000,0x4000,0x5000})image_goes(c); assert(!given&&composer->queue.size()==1&&uni.size()==1&&here==1&&late->n==1); // the others are as they were
  puts("posts: ok"); }
