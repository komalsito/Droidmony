// fence.h: fences that are no sync files. Of the GPUs here only a Maleoon leaves the display driver without a way to make one: its kernel lets nothing but the GPU's own work end a fence. So drivers/link.h hands out an eventfd, which like a fence can be polled, copied and sent,
// and stays readable once it has been written to; what is written is the time. HarmonyOS asks two things of a fence that only a sync file answers, its state and one fence out of two: that is done here. The GPU's driver is given a sync file in its place (sys.cc).
// Before this HarmonyOS was told that every picture is free at once: it drew into those still on the screen, and what was not drawn yet was seen as black bars for a moment.
#pragma once
struct SyncFile { char name[32]; int status; unsigned flags,count,pad; unsigned long parts; }; static_assert(sizeof(SyncFile)==56);
struct SyncPart { char object[32],driver[32]; int status; unsigned flags; unsigned long when; }; static_assert(sizeof(SyncPart)==80);
struct SyncMerge { char name[32]; int other,merged; unsigned flags,pad; }; static_assert(sizeof(SyncMerge)==48);
enum:unsigned{ SYNC_MERGE=0xc0303e03u,SYNC_STATE=0xc0383e04u };
// "eventfd-count: " and sixteen digits in /proc/self/fdinfo/N. False if there is no such line: then it is something else
static inline bool fence_count(const char*t,unsigned long n,unsigned long&count){ const char w[]="eventfd-count:"; const unsigned long l=sizeof w-1; for(unsigned long i=0;i+l<n;i++){ unsigned long k=0; while(k<l&&t[i+k]==w[k])k++; if(k<l)continue; i+=l; while(i<n&&t[i]==' ')i++; count=0; unsigned long d=0;
    for(;i<n;i++,d++){ const char c=t[i]; if(c>='0'&&c<='9')count=count<<4|(unsigned long)(c-'0'); else if(c>='a'&&c<='f')count=count<<4|(unsigned long)(c-'a'+10); else break; } return d>0; } return false; }
// The state as the kernel tells it: first how many parts there are, and with room for one also that
static inline void fence_state(SyncFile&f,SyncPart*to,unsigned long when){ const char n[]="msh screen"; for(unsigned i=0;i<32;i++)f.name[i]=i<sizeof n?n[i]:0; f.status=when!=0; f.flags=0; if(f.count&&to){ for(unsigned i=0;i<32;i++)to->object[i]=to->driver[i]=i<sizeof n?n[i]:0; to->status=when!=0; to->flags=0; to->when=when; } f.count=1; }
