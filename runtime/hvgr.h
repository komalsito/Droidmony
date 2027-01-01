// HUAWEI's GPU driver of a newer firmware on the kernel of an older one: calls whose arguments have grown. Nothing of the runtime is used here, so that tests/hvgr.cc can look at it on any computer.
#pragma once
// A buffer from elsewhere (dma-buf) for the GPU to draw into or read. Firmware from 2026 on may hand over several files at once: 88 bytes, 0xc0585302. Kernels of Android 12 take one: 32 bytes, 0xc0205302 (hvgr_ioctl_para_import_memory).
// What comes back stands in the same places as for memory the GPU allocates itself, where old and new agree: the address the program sees at 8, the GPU's at 16.
struct HvgrImport { unsigned long attribute,pages; unsigned count; int fd[16]; }; static_assert(sizeof(HvgrImport)==88);
struct HvgrImport1 { unsigned long attribute,gva,pages; int fd; unsigned rest; }; static_assert(sizeof(HvgrImport1)==32);
enum:unsigned{ HVGR_IMPORT=0xc0585302u,HVGR_IMPORT1=0xc0205302u };
// What an older kernel knows of the attributes: who may read and write, how it is cached (18 bits). It may refuse the others, which are hints to newer ones; they are left away only then
static const unsigned long hvgr_known[]={ ~0ul,~0x3000000ul,0x3fffful };
/// `call(cmd,argument)` asks the kernel. `known`: which of the above the kernel took last, kept by the caller. 0, and the answer in `m`; or the kernel's error, and `m` is as it was
template<class F> long hvgr_import(HvgrImport&m,unsigned&known,F call){
  if(m.count!=1)return -22; // several pieces as one: the old call cannot say that
  long r=-22; unsigned long last=0; for(unsigned k=known<3?known:0;k<3;k++){ HvgrImport1 o={ m.attribute&hvgr_known[k],0,m.pages,m.fd[0],0 }; if(k&&o.attribute==last)continue; last=o.attribute;
    r=call(HVGR_IMPORT1,(void*)&o); if(!r){ known=k; unsigned long*to=(unsigned long*)&m; const unsigned long*from=(const unsigned long*)&o; for(int i=0;i<3;i++)to[i]=from[i]; return 0; }
    if(r!=-22&&r!=-12)return r; }
  return r; }
