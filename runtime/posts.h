// A slip of HarmonyOS 7's render_service that costs 20 MB a picture, put right in its memory. Nothing of the runtime is used here, so that tests/posts.cc can look at it on any computer.
// What draws on the GPU gives its pictures back on its own thread: an image that goes hands its release to a function which was registered for its drawing context (SkiaGPUContext::contextPostMap_, a table in lib2d_graphics.z.so).
// Whenever the display cannot put the layers together by itself, with a video on the page for example, the composer's thread draws the whole screen. It registers its function in the constructor and lets it catch a weak_ptr to itself
// (RSRenderComposer::ContextRegisterPostTask, weak_from_this()), but there is no shared_ptr yet at that moment, so the weak_ptr is empty for good: the function drops what it is given, and no picture drawn there is ever given back.
// Every frame brings the screen's buffer to the GPU once more; after some 800 of them there is no address left, and all but the video stays black. HUAWEI's own devices hardly come here, and there DDGR draws, which has no such table.
// Without a function the image is given back at once, by the thread that has just drawn with it, as it was meant. So a function that has caught an empty weak_ptr is taken out, and no other is touched.
#pragma once
typedef unsigned long posts_w; static const char posts_name[]="_ZN4OHOS5Rosen7Drawing14SkiaGPUContext15contextPostMap_E";
struct Posts { int table,all,live,plain,other,dead; }; // table: 0 not there, -1 not what was expected; what the functions have caught: something, nothing that needs to be given back, unknown, an empty weak_ptr (and taken out)
/// Where a library that lies at `base` has a name: its own table is asked, as the linker does. `read(from,to,bytes)` says whether that worked
template<class R> posts_w posts_symbol(posts_w base,const char*name,R read){
  struct { unsigned char id[16]; unsigned short type,machine; unsigned version; posts_w entry,ph,sh; unsigned flags; unsigned short eh,phsize,phnum,rest[3]; } e; static_assert(sizeof e==64); if(!read(base,&e,64)||*(unsigned*)e.id!=0x464c457fu||e.id[4]!=2||e.phsize!=56||e.phnum>32)return 0;
  struct { unsigned type,flags; posts_w off,at,phys,file,mem,align; } p; posts_w dyn=0,low=~0ul; for(int i=0;i<e.phnum;i++){ if(!read(base+e.ph+56ul*i,&p,56))return 0; if(p.type==1&&p.at<low)low=p.at; if(p.type==2)dyn=p.at; } if(!dyn||low==~0ul)return 0; const posts_w bias=base-(low&~4095ul);
  posts_w str=0,sym=0,gnu=0,sysv=0,d[2]; for(int i=0;i<256;i++){ if(!read(bias+dyn+16ul*i,d,16)||!d[0])break; const posts_w at=d[1]<bias?d[1]+bias:d[1]; if(d[0]==5)str=at; else if(d[0]==6)sym=at; else if(d[0]==0x6ffffef5)gnu=at; else if(d[0]==4)sysv=at; } if(!str||!sym)return 0;
  auto is=[&](unsigned k)->posts_w{ struct { unsigned name; unsigned char info,other; unsigned short section; posts_w at,size; } s; if(!read(sym+24ul*k,&s,24)||!s.section||!s.at)return 0; for(unsigned i=0;;i++){ char c; if(!read(str+s.name+i,&c,1)||c!=name[i])return 0; if(!c)return bias+s.at; } };
  if(gnu){ unsigned h=5381,n[4],i,c; for(const char*q=name;*q;q++)h=h*33+(unsigned char)*q; if(!read(gnu,n,16)||!n[0])return 0; const posts_w first=gnu+16+8ul*n[2]; if(!read(first+4ul*(h%n[0]),&i,4)||i<n[1])return 0;
    for(int k=0;k<4096;k++,i++){ if(!read(first+4ul*n[0]+4ul*(i-n[1]),&c,4))return 0; if((c|1)==(h|1))if(posts_w at=is(i))return at; if(c&1)return 0; } return 0; }
  if(sysv){ unsigned h=0,n[2],i; for(const char*q=name;*q;q++){ h=(h<<4)+(unsigned char)*q; const unsigned g=h&0xf0000000u; h=(h^g>>24)&~g; } if(!read(sysv,n,8)||!n[0]||!read(sysv+8+4ul*(h%n[0]),&i,4))return 0;
    for(int k=0;k<4096&&i;k++){ if(posts_w at=is(i))return at; if(!read(sysv+8+4ul*n[0]+4ul*i,&i,4))return 0; } }
  return 0; }
static inline bool posts_nothing(const unsigned*c){ // nothing but a return, with or without a landing mark for branches before it
#ifdef __x86_64__ // the test's computer
  return (*c&0xff)==0xc3;
#else
  return c[*c==0xd503245fu]==0xd65f03c0u;
#endif
}
/// Does the function at the table of virtual functions `vt` hold a weak_ptr of the composer? By the name of its type, and where the library was built without those by whether there is anything to do when it goes: with [this] or nothing caught there is not
template<class R> bool posts_mine(posts_w vt,R read){ posts_w v[6]; if(!read(vt-8,v,48))return false; // the type, the two destructors, two for copies, and what ends what was caught
  unsigned code[2]={}; if(!read(v[5],code,8)||posts_nothing(code))return false; if(!v[0])return true;
  posts_w t[2]; static const char want[]="RSRenderComposer"; if(!read(v[0],t,16))return false; unsigned k=0; for(unsigned i=0;i<400;i++){ char c; if(!read(t[1]+i,&c,1)||!c)return false; k=c==want[k]?k+1:c==want[0]?1:0; if(k==sizeof want-1)return true; } return false; }
/// Goes through the table at `map` and takes out what is described above. `take(at)` makes the word there 0
template<class R,class T> Posts posts_mend(posts_w map,R read,T take){ Posts r={ 1,0,0,0,0,0 }; posts_w m[4]; if(!map)return { 0,0,0,0,0,0 }; if(!read(map,m,32)||m[3]>64||m[1]>4096)return { -1,0,0,0,0,0 }; // libc++'s: the chains, how many, the first, how many there are
  posts_w at=m[2]; for(posts_w i=0;i<m[3]&&at;i++){ posts_w n[9]; if(at&7||!read(at,n,72)){ r.table=-1; return r; } const posts_w me=at+32,f=n[8]; r.all++; at=n[0]; // one of them: the next, its hash, the context, and the function: 32 bytes of its own and where it lies
    if(!f)continue; if(f!=me){ r.other++; continue; } unsigned code[2]={}; posts_w go; if(!read(n[4]+32,&go,8)||!read(go,code,8)){ r.other++; continue; } if(posts_nothing(code)){ r.plain++; continue; }
    if(n[5]||n[6]){ r.live++; continue; } if(!posts_mine(n[4],read)){ r.other++; continue; } take(me+32); r.dead++; }
  return r; }
