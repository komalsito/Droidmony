// HUAWEI's GPU driver of a newer firmware on the kernel of an older one: calls whose arguments have grown. Nothing of the runtime is used here, so that tests/hvgr.cc can look at it on any computer.
#pragma once
// A buffer from elsewhere (dma-buf) for the GPU to draw into or read. Firmware from 2026 on may hand over several files at once: 88 bytes, 0xc0585302. Kernels of Android 12 take one: 32 bytes, 0xc0205302 (hvgr_ioctl_para_import_memory).
struct HvgrImport { unsigned long attribute,pages; unsigned count; int fd[16]; }; static_assert(sizeof(HvgrImport)==88);
struct HvgrImport1 { unsigned long attribute,gva,pages; int fd; unsigned rest; }; static_assert(sizeof(HvgrImport1)==32);
enum:unsigned{ HVGR_IMPORT=0xc0585302u,HVGR_IMPORT1=0xc0205302u };
// What an older kernel knows of the attributes: who may read and write, how it is cached (18 bits). It may refuse the others, which are hints to newer ones; they are left away only then
static const unsigned long hvgr_known[]={ ~0ul,~0x3000000ul,0x3fffful };
// What it answers (read from libmaleoon_v200.so of a Pura 80 Ultra, 7.0.0.111, by look_back): the GPU's address at 0, and at 8 whether that is all. With 1 there the driver takes the address as it is; with anything else it maps the buffer
// for the program and lets the GPU use that address too, which only its own kernel makes the same one. An older kernel's GPU knows nothing there: errors, a black screen, and render_service gives up.
// Bits 24 and 25 of the attributes stand for bits 0 and 1 (the program reads and writes) without such a mapping.
/// `call(cmd,argument)` asks the kernel. `known`: which of the above the kernel took last, kept by the caller. 0, and the answer in `m`; or the kernel's error, and `m` is as it was
template<class F> long hvgr_import(HvgrImport&m,unsigned&known,F call){
  if(m.count!=1)return -22; // several pieces as one: the old call cannot say that
  long r=-22; unsigned long last=0; for(unsigned k=known<3?known:0;k<3;k++){ HvgrImport1 o={ m.attribute&hvgr_known[k],0,m.pages,m.fd[0],0 }; if(k&&o.attribute==last)continue; last=o.attribute;
    r=call(HVGR_IMPORT1,(void*)&o); if(!r){ known=k; m.attribute=o.pages; m.pages=1; return 0; } // the old call's own answer: nothing, the program's address (none), the GPU's
    if(r!=-22&&r!=-12)return r; }
  return r; }
// Setting up (0x40305101, hvgr_ioctl_para_drv_cfg, 12 words). Word 8 is the size of one common area for memory the GPU asks for while it draws. Older kernels make that area if it says 1 GB; the newer driver does not use the word any more and
// hands over what lay on its stack (seen by running libmaleoon_v200.so with the stack filled before). Nothing else there is left open
enum:unsigned{ HVGR_CONFIGURE=0x40305101u };
static inline void hvgr_configure(unsigned*c){ if(c[8]!=1u<<30)c[8]=0; }
// What each render_service of one start goes without, by gpu_try(): hints of the newer driver that an older kernel may read as something else (16 to 19 and 23: the cache beside the memory; 24 and 25, see above), and then the GPU's own cache (7).
// Only what the GPU does is touched: memory is never made uncached for the processor, which can bring a device down (drivers/display/gralloc.cc)
static inline unsigned long hvgr_less(unsigned t){ return t==1?0x38f0000ul:t==2?0x38f0080ul:0; }
