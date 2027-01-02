// What HUAWEI's allocator writes behind a BufferHandle, and its GPU driver reads from there without looking whether it is there: 66 words (gralloc::PrivHandle, 320 bytes with the public part). A handle without them made libmaleoon_v200.so
// take the start of the picture, its compression and its planes from whatever lay behind it in memory: GPU errors and a black screen on a MatePad Pro (Maleoon 920).
// Places and names after GrallocPrivItf::DumpPrivHandle (libgralloc_priv.z.so) and GrallocAllocator::SetPrivHandle (libdisplay_buffer_vdi_hw.z.so); in brackets the offset from the handle's start. Nothing else is needed here, so tests/maleoon.cc runs on any computer.
#pragma once
enum{ MSH_PRIV=66 };
struct MaleoonPriv {
  int attr,aux;              // [38] files with attributes: none, they travel behind the picture (Meta)
  int pixels;                // [40] a row, in pixels
  int pad0; int map[2];      // [48] where HUAWEI's mapper has put it: nowhere
  unsigned id[2];            // [50] names the buffer
  unsigned offset;           // [58] where the picture starts in the file
  unsigned ustride,vstride,uoffset,voffset; // [5c] the colours of a YUV picture. Two in one plane: both name its start
  int one;                   // [6c] always 1 there
  unsigned iova[5];          // [70] for devices other than the GPU: not mapped
  int magic;                 // [84]
  unsigned pad1[2],iovaat,iovasize; // [88]
  int compression;           // [98] 0: none; 6 to 8 are its own
  unsigned header[41];       // [9c] where the parts of a compressed one are
};
static_assert(sizeof(MaleoonPriv)==MSH_PRIV*4);
/// `to`: what follows the public part. A row of `stride` bytes of pixels of `bytes`, `rows` of them, `size` bytes in all, as Buffers::AllocMem lays a picture out
static inline void maleoon_priv(void*to,unsigned format,unsigned stride,unsigned bytes,unsigned rows,unsigned size,unsigned long id){
  MaleoonPriv p; __builtin_memset(&p,0,sizeof p); p.attr=p.aux=-1; p.pixels=(int)(stride/(bytes?bytes:1)); __builtin_memcpy(p.id,&id,8); p.one=1; p.magic=0x03141592; p.iovasize=(size+4095)&~4095u;
  const unsigned y=stride*((rows+1)&~1u); switch(format){
    case 22:case 23:case 24:case 25:case 35:case 36: p.ustride=p.vstride=stride; p.uoffset=p.voffset=y; break;          // colours in one plane
    case 28:case 29:{ const unsigned c=stride/2,n=c*((rows+1)/2); p.ustride=p.vstride=c; (format==28?p.uoffset:p.voffset)=y; (format==28?p.voffset:p.uoffset)=y+n; break; } } // in two
  __builtin_memcpy(to,&p,sizeof p); }
