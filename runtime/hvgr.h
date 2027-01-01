// HUAWEI's GPU driver of a newer firmware on the kernel of an older one: calls whose arguments have grown. Nothing of the runtime is used here, so that tests/hvgr.cc can look at it on any computer.
#pragma once
// A buffer from elsewhere (dma-buf) for the GPU to draw into or read. Firmware from 2026 on may hand over several files at once: 88 bytes, 0xc0585302. Kernels of Android 12 take one: 32 bytes, 0xc0205302 (hvgr_ioctl_para_import_memory).
struct HvgrImport { unsigned long attribute,pages; unsigned count; int fd[16]; }; static_assert(sizeof(HvgrImport)==88);
struct HvgrImport1 { unsigned long attribute,gva,pages; int fd; unsigned rest; }; static_assert(sizeof(HvgrImport1)==32);
enum:unsigned{ HVGR_IMPORT=0xc0585302u,HVGR_IMPORT1=0xc0205302u };
// What an older kernel knows of the attributes: who may read and write, how it is cached (18 bits). It may refuse the others, which are hints to newer ones; they are left away only then
static const unsigned long hvgr_known[]={ ~0ul,~0x3000000ul,0x3fffful };
/// `call(cmd,argument)` asks the kernel. `known`: which of the above the kernel took last, kept by the caller. 0, and where the GPU sees the buffer in `gva`; or the kernel's error
template<class F> long hvgr_import(const HvgrImport&m,unsigned&known,unsigned long&gva,F call){
  if(m.count!=1)return -22; // several pieces as one: the old call cannot say that
  long r=-22; unsigned long last=0; for(unsigned k=known<3?known:0;k<3;k++){ HvgrImport1 o={ m.attribute&hvgr_known[k],0,m.pages,m.fd[0],0 }; if(k&&o.attribute==last)continue; last=o.attribute;
    r=call(HVGR_IMPORT1,(void*)&o); if(!r){ known=k; gva=o.pages; return 0; } // the old call's answer: nothing, the program's address (none), the GPU's
    if(r!=-22&&r!=-12)return r; }
  return r; }
// Where the newer driver looks for the address in the answer is not known. {attributes,0,address}, as the old call has it, is not it: a Maleoon 920's driver then asked for the same buffer at every frame and drew nothing.
// So they are tried in turn, the ones first which a driver that looks elsewhere notices (no address, and it asks again) and does not take for an address
enum{ HVGR_FORMS=5 };
static inline void hvgr_answer(unsigned long*w,unsigned form,unsigned long gva,unsigned long pages){ switch(form){
  case 0: w[0]=0; w[1]=w[2]=gva; break;                    // {result, the program's address, the GPU's}, and both the same, as the public driver answers
  case 1: w[0]=gva; w[1]=pages; w[2]=gva; break;           // {address,pages}, as its later calls do (ALIAS_MEM, IMPORT_USER_MEM)
  case 2: w[0]=w[1]=w[2]=gva; break;
  case 3: w[0]=0; for(int i=1;i<11;i++)w[i]=gva; break;    // behind the question instead of over it
  default: for(int i=0;i<11;i++)w[i]=gva; } }
/// The buffers a process has and did not give back. The same one for the fourth time: the answers to the first three were of no use, so the next form is taken
struct HvgrSeen { unsigned form,at; struct{ unsigned long file,gva; }b[48]; };
static inline unsigned hvgr_form(HvgrSeen&s,unsigned long file,unsigned long gva){ int n=0; for(auto&e:s.b)n+=e.gva&&e.file==file; if(n>=3&&s.form+1<HVGR_FORMS){ s.form++; for(auto&e:s.b)e.gva=0; } s.b[s.at].file=file; s.b[s.at].gva=gva; s.at=(s.at+1)%48; return s.form; }
static inline bool hvgr_freed(HvgrSeen&s,unsigned long gva){ for(auto&e:s.b)if(gva&&e.gva==gva){ e.gva=0; return true; } return false; }
