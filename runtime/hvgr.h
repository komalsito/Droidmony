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
// What a queue's page says (the software's side, 4096 bytes): the driver writes all of it, the GPU and its own small program read it. Learned from the driver and from a public source of the kernel's part (cq_sw_writeable_context)
struct HvgrQueue { unsigned long hardware,entries; unsigned number,put,get,priority,more[8]; struct{ unsigned long at; unsigned words,rest; } ring[8]; }; static_assert(__builtin_offsetof(HvgrQueue,ring)==0x40&&sizeof(HvgrQueue)==0xc0);
enum:unsigned{ HVGR_DONE=0x480,HVGR_TOKENS=4096 }; // at 0x480: a bit for every token, turned over when what it stands for is finished
// One entry of a queue, 32 bytes: word 0 the token (bits 16 to 27) and what it is. Without the highest four bits it is work for the GPU; with them it waits for something or says that something is done
static inline bool hvgr_work(unsigned w){ return (w&0xffff)&&!(w&0xf000); }
static inline unsigned hvgr_token(unsigned w){ return w>>16&0xfff; }
// The rings in which the GPU's own program keeps work it has taken: drawing, sorting, computing, two for tracing rays. A head of 320 bytes, then 32 for each. The newer driver makes room for 2, 32, 2, 2 and 2; drivers of this kernel's time for these
static const unsigned hvgr_rings[5]={ 16384,1024,128,128,8192 };
static inline unsigned long hvgr_ring_bytes(unsigned entries){ return (320+32ul*entries+63)&~63ul; }
static inline unsigned long hvgr_rings_bytes(){ unsigned long n=0; for(unsigned e:hvgr_rings)n+=hvgr_ring_bytes(e); return n; }
static inline void hvgr_rings_set(HvgrQueue&q,unsigned long at){ for(int i=0;i<5;i++){ const unsigned long n=hvgr_ring_bytes(hvgr_rings[i]); q.ring[i].at=at; q.ring[i].words=(unsigned)(n/4); at+=n; } }
// To find out what a tablet's first picture fails on, each render_service of one start (gpu_try()) gets something else: nothing, a picture of its own instead of the screen's, larger rings, or both and word 9 of the queue's page as it was before there was one
enum:unsigned{ HVGR_OWN=1,HVGR_RINGS=2,HVGR_WORD9=4 };
static inline unsigned hvgr_trial(unsigned t){ return t==1?HVGR_OWN:t==2?HVGR_RINGS:t==3?HVGR_OWN|HVGR_RINGS|HVGR_WORD9:0; }
