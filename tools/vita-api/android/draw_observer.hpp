#pragma once
#include <atomic>
#include <mutex>
#include <dlfcn.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <pl/legacy/LegacyHook.h>
#include "geometry.hpp"
namespace vita {
struct DrawAttribute { GLint slot=0,size=0,type=0,stride=0,buffer=0,normalized=0; uintptr_t offset=0; };
struct DrawSample {
 uintptr_t caller=0;uint32_t mode=0,index_type=0;int count=0,first=0,indexed=0;
 GLint program=0,element_buffer=0;
 uint32_t attributes=0;
 DrawAttribute layout[16]{};
};
struct DrawBatch{DrawSample rows[32]{};unsigned size=0,dropped=0;};
class DrawObserver {
 using Arrays=decltype(&glDrawArrays);
 using Elements=decltype(&glDrawElements);
 Arrays arrays=nullptr;Elements elements=nullptr;
 void* self_pin=nullptr;void* gles=nullptr;void* preloader=nullptr;
 std::atomic<bool> enabled{false};
 uintptr_t base=0,begin=0,end=0;
 unsigned mask=0;
 bool attempted=false;
 std::mutex mu;
 DrawBatch batch{};
 std::atomic<uint64_t> draws{0},array_refs{0},index_refs{0},triangle_max{0},unknown{0},capture_drops{0};
 static DrawObserver* instance;
 void record(uintptr_t pc,GLenum mode,GLsizei count,GLint first,GLenum type,bool indexed){
  if(!enabled.load(std::memory_order_acquire)||count<=0)return;
  if(pc<begin||pc>=end){unknown.fetch_add(1,std::memory_order_relaxed);return;}
  const auto n=draws.fetch_add(1,std::memory_order_relaxed);
  (indexed?index_refs:array_refs).fetch_add(unsigned(count),std::memory_order_relaxed);
  triangle_max.fetch_add(triangle_upper(mode,count),std::memory_order_relaxed);
  if((n&4095)!=0)return;
  // Queries are throttled and only run on the actual calling GL thread.
  // Never map buffers, change bindings, clear GL errors or retain raw pointers.
  if(eglGetCurrentContext()==EGL_NO_CONTEXT)return;
  std::unique_lock<std::mutex> lock(mu,std::try_to_lock);
  if(!lock||batch.size>=32){capture_drops.fetch_add(1,std::memory_order_relaxed);return;}
  DrawSample s{};s.caller=pc-base;s.mode=mode;s.count=count;s.first=first;s.index_type=type;s.indexed=indexed;
  glGetIntegerv(GL_CURRENT_PROGRAM,&s.program);
  glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&s.element_buffer);
  GLint max=0;glGetIntegerv(GL_MAX_VERTEX_ATTRIBS,&max);
  for(GLint slot=0;slot<std::min(max,16);++slot){
   GLint active=0;glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&active);if(!active)continue;
   auto& a=s.layout[s.attributes++];a.slot=slot;
   glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_SIZE,&a.size);
   glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_TYPE,&a.type);
   glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&a.stride);
   glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&a.buffer);
   glGetVertexAttribiv(slot,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&a.normalized);
   if(a.buffer){void* offset=nullptr;glGetVertexAttribPointerv(slot,GL_VERTEX_ATTRIB_ARRAY_POINTER,&offset);a.offset=reinterpret_cast<uintptr_t>(offset);}
  }
  batch.rows[batch.size++]=s;
 }
 static __attribute__((noinline)) void draw_arrays(GLenum mode,GLint first,GLsizei count){
  auto* p=instance;if(!p||!p->arrays)return;
  auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  p->record(pc,mode,count,first,0,false);p->arrays(mode,first,count);
 }
 static __attribute__((noinline)) void draw_elements(GLenum mode,GLsizei count,GLenum type,const void* indices){
  auto* p=instance;if(!p||!p->elements)return;
  auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  p->record(pc,mode,count,0,type,true);p->elements(mode,count,type,indices);
 }
public:
 using Log=void(*)(const char*,...);
 void disable(){enabled.store(false,std::memory_order_release);}
 // Called on monitor thread after exact game Build ID and executable proof.
 void install(uintptr_t game_base,uintptr_t text_begin,uintptr_t text_end,Log log){
  if(attempted){enabled.store(mask!=0&&base==game_base&&begin==text_begin&&end==text_end,std::memory_order_release);return;}
  attempted=true;
  base=game_base;begin=text_begin;end=text_end;instance=this;
  Dl_info info{};
  if(dladdr(reinterpret_cast<void*>(&draw_arrays),&info)&&info.dli_fname)self_pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
  preloader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
  auto hook=reinterpret_cast<decltype(&pl_hook)>(dlsym(preloader?preloader:RTLD_DEFAULT,"pl_hook"));
  gles=dlopen("libGLESv2.so",RTLD_NOW|RTLD_LOCAL);
  if(!hook||!self_pin||!gles){log("geometry status=unavailable hook=%d pinned=%d gles=%d",hook!=nullptr,self_pin!=nullptr,gles!=nullptr);return;}
  void* a=dlsym(gles,"glDrawArrays"),*b=dlsym(gles,"glDrawElements");
  int rc=a?hook(a,reinterpret_cast<void*>(&draw_arrays),reinterpret_cast<void**>(&arrays),PL_HOOK_PRIORITY_NORMAL):-1;
  if(rc==0&&arrays)mask|=1;
  log("geometry hook=glDrawArrays address=%p resolved=%d installed=%d rc=%d",a,a!=nullptr,!!(mask&1),rc);
  rc=b&&b!=a?hook(b,reinterpret_cast<void*>(&draw_elements),reinterpret_cast<void**>(&elements),PL_HOOK_PRIORITY_NORMAL):-1;
  if(rc==0&&elements)mask|=2;
  log("geometry hook=glDrawElements address=%p resolved=%d installed=%d rc=%d",b,b!=nullptr,!!(mask&2),rc);
  enabled.store(mask!=0,std::memory_order_release);
 }
 void drain(Log log){
  DrawBatch snapshot;
  {std::lock_guard<std::mutex> lock(mu);snapshot=batch;batch={};}
  if(!mask)return;
  log("geometry totals mask=%u game_draws=%llu array_vertex_refs=%llu index_refs=%llu triangle_upper=%llu unknown_caller=%llu sample_drops=%llu semantic=unknown",
   mask,(unsigned long long)draws.load(),(unsigned long long)array_refs.load(),(unsigned long long)index_refs.load(),(unsigned long long)triangle_max.load(),(unsigned long long)unknown.load(),(unsigned long long)capture_drops.load());
  for(unsigned i=0;i<snapshot.size;++i){
   const auto& s=snapshot.rows[i];
   log("geometry sample caller_rva=0x%llx mode=%u indexed=%d count=%d first=%d index_type=0x%x program=%d element_buffer=%d attributes=%u semantic=unknown",
    (unsigned long long)s.caller,s.mode,s.indexed,s.count,s.first,s.index_type,s.program,s.element_buffer,s.attributes);
   for(unsigned j=0;j<s.attributes;++j){auto& a=s.layout[j];
    log("geometry attribute caller_rva=0x%llx slot=%d components=%d type=0x%x stride=%d buffer=%d normalized=%d buffer_offset=%llu",
     (unsigned long long)s.caller,a.slot,a.size,a.type,a.stride,a.buffer,a.normalized,(unsigned long long)a.offset);
   }
  }
 }
};
inline DrawObserver* DrawObserver::instance=nullptr;
}
