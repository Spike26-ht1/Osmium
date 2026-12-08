#include "buffer_reuse.h"
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <atomic>
#include <array>
#include <sstream>
#include <chrono>
namespace osmium::buffers {
namespace {
decltype(&glBufferData) data_orig=nullptr;
decltype(&glBufferSubData) sub_orig=nullptr;
decltype(&glMapBufferRange) map_orig=nullptr;
decltype(&glUnmapBuffer) unmap_orig=nullptr;
decltype(&glDeleteBuffers) delete_orig=nullptr;
decltype(&glFlushMappedBufferRange) flush_orig=nullptr;
decltype(&glCopyBufferSubData) copy_orig=nullptr;
std::atomic<unsigned> hooks{0};
std::atomic<bool> requested{false},attempted{false};
std::atomic<unsigned long long> allocations{0},orphans{0},orphan_bytes{0},data_bytes{0},subcalls{0},subbytes{0},mapcalls{0},mapbytes{0},mapok{0},unmaps{0},unmapfail{0},deletes{0},flushes{0},copies{0},copybytes{0},invalidates{0},unsync{0},mapwrites{0};
std::array<std::atomic<unsigned long long>,5> targets{};
std::array<std::atomic<unsigned long long>,3> sizes{};
thread_local bool selected=false;
thread_local EGLContext context=EGL_NO_CONTEXT;
thread_local bool verified=false;
std::atomic<unsigned> proc_mask{0};
std::array<void*,7> addresses{};
constexpr const char* names[]={"glBufferData","glBufferSubData","glMapBufferRange","glUnmapBuffer","glDeleteBuffers","glFlushMappedBufferRange","glCopyBufferSubData"};
bool capture(unsigned bit){return requested.load(std::memory_order_relaxed)&&selected&&(proc_mask.load(std::memory_order_relaxed)&bit);}
unsigned target_bin(GLenum t){return t==GL_ARRAY_BUFFER?0:t==GL_ELEMENT_ARRAY_BUFFER?1:t==GL_UNIFORM_BUFFER?2:t==GL_COPY_READ_BUFFER||t==GL_COPY_WRITE_BUFFER?3:4;}
void data(GLenum t,GLsizeiptr n,const void* p,GLenum usage){
 if(capture(1)&&n>=0){++allocations;++targets[target_bin(t)];++sizes[n<=4096?0:n<=65536?1:2];if(!p){++orphans;orphan_bytes+=static_cast<unsigned long long>(n);}else data_bytes+=static_cast<unsigned long long>(n);}
 data_orig(t,n,p,usage);
}
void sub(GLenum t,GLintptr off,GLsizeiptr n,const void* p){
 if(capture(2)&&n>0&&off>=0&&p){++subcalls;subbytes+=static_cast<unsigned long long>(n);}sub_orig(t,off,n,p);
}
void* map(GLenum t,GLintptr off,GLsizeiptr n,GLbitfield flags){
 bool track=capture(4)&&n>0&&off>=0;
 if(track){++mapcalls;mapbytes+=static_cast<unsigned long long>(n);if(flags&(GL_MAP_INVALIDATE_RANGE_BIT|GL_MAP_INVALIDATE_BUFFER_BIT))++invalidates;if(flags&GL_MAP_UNSYNCHRONIZED_BIT)++unsync;if(flags&GL_MAP_WRITE_BIT)++mapwrites;}
 auto p=map_orig(t,off,n,flags);if(track&&p)++mapok;return p;
}
GLboolean unmap(GLenum t){bool track=capture(8);auto ok=unmap_orig(t);if(track){++unmaps;if(!ok)++unmapfail;}return ok;}
void del(GLsizei n,const GLuint* ids){if(capture(16)&&n>0&&ids)deletes+=static_cast<unsigned long long>(n);delete_orig(n,ids);}
void flush(GLenum t,GLintptr off,GLsizeiptr n){if(capture(32)&&n>0)++flushes;flush_orig(t,off,n);}
void copy(GLenum a,GLenum b,GLintptr x,GLintptr y,GLsizeiptr n){if(capture(64)&&n>0){++copies;copybytes+=static_cast<unsigned long long>(n);}copy_orig(a,b,x,y,n);}
template<class F>void hook_one(decltype(&pl_hook) hook,void* lib,unsigned i,F detour,F& original){
 addresses[i]=dlsym(lib,names[i]);if(addresses[i]&&hook(addresses[i],reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL)==0&&original)hooks.fetch_or(1u<<i);
}
}
void install(decltype(&pl_hook) hook,void* lib){
 if(!hook||!lib||attempted.exchange(true))return;
 hook_one(hook,lib,0,&data,data_orig);hook_one(hook,lib,1,&sub,sub_orig);hook_one(hook,lib,2,&map,map_orig);hook_one(hook,lib,3,&unmap,unmap_orig);hook_one(hook,lib,4,&del,delete_orig);hook_one(hook,lib,5,&flush,flush_orig);hook_one(hook,lib,6,&copy,copy_orig);
}
void set_enabled(bool v){requested=v;}
bool available(){return (hooks.load()&1)!=0;}
void suspend(){selected=false;}
void frame(EGLContext current,bool world){
 selected=false;if(!requested||!world||current==EGL_NO_CONTEXT)return;
 if(context!=current||!verified){context=current;unsigned mask=0;for(unsigned i=0;i<7;++i)if((hooks.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==addresses[i])mask|=1u<<i;proc_mask=mask;verified=true;}
 selected=proc_mask.load()!=0;
}
std::string metrics(){std::ostringstream o;o<<" buffer_trace_requested="<<requested.load()<<" buffer_hook_mask="<<hooks.load()<<" buffer_proc_mask="<<proc_mask.load()<<" buffer_calls="<<allocations.load()<<" buffer_orphans_preserved="<<orphans.load()<<" buffer_orphan_bytes="<<orphan_bytes.load()<<" buffer_data_bytes="<<data_bytes.load()<<" buffer_sub_calls="<<subcalls.load()<<" buffer_sub_bytes="<<subbytes.load()<<" buffer_map_calls="<<mapcalls.load()<<" buffer_map_bytes="<<mapbytes.load()<<" buffer_map_ok="<<mapok.load()<<" buffer_map_writes="<<mapwrites.load()<<" buffer_map_invalidates="<<invalidates.load()<<" buffer_map_unsync="<<unsync.load()<<" buffer_unmaps="<<unmaps.load()<<" buffer_unmap_fail="<<unmapfail.load()<<" buffer_deletes="<<deletes.load()<<" buffer_flushes="<<flushes.load()<<" buffer_copies="<<copies.load()<<" buffer_copy_bytes="<<copybytes.load()<<" buffer_array="<<targets[0].load()<<" buffer_element="<<targets[1].load()<<" buffer_uniform="<<targets[2].load()<<" buffer_copy_target="<<targets[3].load()<<" buffer_other="<<targets[4].load()<<" buffer_size_small="<<sizes[0].load()<<" buffer_size_medium="<<sizes[1].load()<<" buffer_size_large="<<sizes[2].load()<<" buffer_reused=0";return o.str();}
}
