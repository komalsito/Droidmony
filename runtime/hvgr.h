// HUAWEI's GPU driver of a newer firmware on the kernel of an older one: calls whose arguments have grown. Nothing of the runtime is used here, so that tests/hvgr.cc can look at it on any computer.
#pragma once
// A buffer from elsewhere (dma-buf) for the GPU to draw into or read. Firmware from 2026 on may hand over several files at once: 88 bytes, 0xc0585302. Kernels of Android 12 take one: 32 bytes, 0xc0205302 (hvgr_ioctl_para_import_memory).
struct HvgrImport { unsigned long attribute,pages; unsigned count; int fd[16]; }; static_assert(sizeof(HvgrImport)==88);
struct HvgrImport1 { unsigned long attribute,gva,pages; int fd; unsigned rest; }; static_assert(sizeof(HvgrImport1)==32);
enum:unsigned{ HVGR_IMPORT=0xc0585302u,HVGR_IMPORT1=0xc0205302u,HVGR_ALLOC1=0xc0305300u,HVGR_FREE=0x40085301u };
// What an older kernel knows of the attributes: who may read and write, how it is cached (18 bits). It may refuse the others, which are hints to newer ones; they are left away only then
static const unsigned long hvgr_known[]={ ~0ul,~0x3000000ul,0x3fffful };
// What it answers (read from libmaleoon_v200.so of a Pura 80 Ultra, 7.0.0.111, by look_back): the GPU's address at 0, and at 8 whether that is all. With 1 there the driver takes the address as it is; with anything else it maps the buffer
// for the program and lets the GPU use that address too, which only its own kernel makes the same one. An older kernel's GPU knows nothing there: errors, a black screen, and render_service gives up.
// Bits 24 and 25 of the attributes stand for bits 0 and 1 (the program reads and writes) without such a mapping.
// An older kernel does this in two steps, and the second is easily missed: nothing says that it was. The import only holds on to the pages and gives an address; until the allocation call is made with that address and kind 9 (an import),
// there is nothing behind it for the GPU, which then fails half a second after the first picture is drawn there. Android's own driver on a MatePad Pro 2025 makes both, one import for each piece and the allocation at the end; the kernel's public source has it too (hvgr_mem_alloc_import).
// The allocation wants exactly as many pages as were brought, so where the size of the pieces is known that is what counts.
/// `call(cmd,argument)` asks the kernel. `known`: which of the above the kernel took last, kept by the caller. `real`: how many pages the pieces have, 0 if that is not known. 0, and the answer in `m`; or the kernel's error, and `m` is as it was and nothing is left behind
template<class F> long hvgr_import(HvgrImport&m,unsigned&known,unsigned long real,F call){
  if(!m.count||m.count>16)return -22;
  long r=-22; unsigned long last=0; const unsigned long pages=real?real:m.pages; for(unsigned k=known<3?known:0;k<3;k++){ const unsigned long attribute=m.attribute&hvgr_known[k]; if(k&&attribute==last)continue; last=attribute;
    unsigned long at=0; unsigned i=0; for(;i<m.count;i++){ HvgrImport1 o={ attribute,at,pages,m.fd[i],0 }; r=call(HVGR_IMPORT1,(void*)&o); if(r)break; at=o.pages; } // the old call's own answer: nothing, the program's address (none), the GPU's
    if(!r){ unsigned long a[6]={ 9,attribute,pages<<32|pages,0,at,0 }; r=call(HVGR_ALLOC1,(void*)a); if(!r){ known=k; m.attribute=at; m.pages=1; return 0; } }
    if(at){ unsigned long f=at; call(HVGR_FREE,(void*)&f); }
    if(r!=-22&&r!=-12)return r; }
  return r; }
// One buffer that is imported over and over by the same open device. Every import takes its own room among the GPU's addresses, of which there are some 16 GB; if the program forgets to give them back (posts.h), a screen of 20 MB in each
// frame has used that up in a quarter of a minute, and from then on nothing is drawn. So from the fifth time on the answer is the address the buffer already has, and the kernel is told of the release when the last user has gone.
struct HvgrKept { unsigned long file,attribute,pages,at; unsigned dev,users; };
template<unsigned N> struct HvgrShelf { HvgrKept e[N]; unsigned top;
  /// The address to use again, or 0: bring it in
  unsigned long again(unsigned dev,unsigned long file,unsigned long attribute,unsigned long pages,unsigned most){ unsigned n=0; HvgrKept*k=0; for(unsigned i=0;i<top;i++){ HvgrKept&q=e[i]; if(q.users&&q.dev==dev&&q.file==file&&q.attribute==attribute&&q.pages==pages){ n++; k=&q; } } if(n<most)return 0; k->users++; return k->at; }
  void add(unsigned dev,unsigned long file,unsigned long attribute,unsigned long pages,unsigned long at){ unsigned i=0; while(i<top&&e[i].users)i++; if(i==N)return; e[i]={ file,attribute,pages,at,dev,1 }; if(i==top)top++; } // no room: it is as it was without this
  /// It is given back: does somebody else still use it, so that the kernel must not hear of it?
  bool kept(unsigned dev,unsigned long at){ for(unsigned i=0;i<top;i++)if(e[i].users&&e[i].dev==dev&&e[i].at==at)return --e[i].users>0; return false; }
  void forget(unsigned dev){ for(unsigned i=0;i<top;i++)if(e[i].users&&e[i].dev==dev)e[i].users=0; } };
// Waiting for a fence of somebody else, and a fence of one's own for somebody else: the newer driver has the file four bytes further on, and with it what follows. The first call has grown by that (0x40205483, before 0x40185483);
// the second kept its size and so its number, and an older kernel takes the gap for the file
struct HvgrFence { unsigned long at,value; unsigned token,gap; int fd; unsigned flag; }; static_assert(sizeof(HvgrFence)==32);
struct HvgrFence1 { unsigned long at,value; unsigned token; int fd; unsigned flag,rest; }; static_assert(sizeof(HvgrFence1)==32);
enum:unsigned{ HVGR_WAIT=0x40205483u,HVGR_WAIT1=0x40185483u,HVGR_FENCE=0xc0205488u,HVGR_TRIGGER=0x40205484u };
static inline HvgrFence1 hvgr_fence(const HvgrFence&f){ return { f.at,f.value,f.token,f.fd,f.flag,0 }; }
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
