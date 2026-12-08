#include "live_state.h"
#include "../live_policy.hpp"
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <array>
#include <atomic>
#include <sstream>
#include <cstring>
namespace osmium::live8 {
namespace {
using EnumFn=void(*)(GLenum);
decltype(&glDepthMask) depth_orig=nullptr;
EnumFn func_orig=nullptr,cull_orig=nullptr,front_orig=nullptr,enable_orig=nullptr,disable_orig=nullptr;
decltype(&glDrawElements) draw_orig=nullptr;
decltype(&glDrawElementsInstanced) inst_orig=nullptr;
constexpr std::array<const char*,8> names={"glDepthMask","glDepthFunc","glCullFace","glFrontFace","glEnable","glDisable","glDrawElements","glDrawElementsInstanced"};
constexpr std::array<GLenum,4> queries={GL_DEPTH_WRITEMASK,GL_DEPTH_FUNC,GL_CULL_FACE_MODE,GL_FRONT_FACE};
constexpr std::array<GLenum,5> caps={GL_DEPTH_TEST,GL_CULL_FACE,GL_STENCIL_TEST,GL_DITHER,GL_POLYGON_OFFSET_FILL};
std::array<void*,8> addresses{};
std::atomic<unsigned> installed{0},requested{0},verified{0},quarantine{0},generation{1};
std::atomic<bool> attempted{false};
struct Totals{std::atomic<uint64_t> pass{0},skip{0},audit{0},bad{0};};
std::array<Totals,9> totals{};
struct Local{uint64_t pass=0,skip=0,audit=0,bad=0;};
thread_local std::array<Local,9> local{};
thread_local std::array<Entry,9> entries{};
thread_local EGLContext ctx=EGL_NO_CONTEXT,verified_ctx=EGL_NO_CONTEXT;
thread_local unsigned verified_local=0,gen=0;
thread_local bool selected=false,routing=false;
thread_local uint64_t draw_calls=0,draw_candidates=0,draw_routes=0;
std::atomic<uint64_t> observed_draws{0},candidate_draws{0},routed_draws{0},world_frames{0};
unsigned groups(unsigned m){return ((m&3)==3?1u:0u)|((m&12)==12?2u:0u)|((m&48)==48?4u:0u)|((m&192)==192?8u:0u);}
bool eligible(){return selected&&ctx!=EGL_NO_CONTEXT&&eglGetCurrentContext()==ctx;}
void publish(){for(unsigned i=0;i<9;++i){auto& a=local[i];auto& b=totals[i];if(a.pass)b.pass.fetch_add(a.pass,std::memory_order_relaxed);if(a.skip)b.skip.fetch_add(a.skip,std::memory_order_relaxed);if(a.audit)b.audit.fetch_add(a.audit,std::memory_order_relaxed);if(a.bad)b.bad.fetch_add(a.bad,std::memory_order_relaxed);a={};}if(draw_calls)observed_draws+=draw_calls;if(draw_candidates)candidate_draws+=draw_candidates;if(draw_routes)routed_draws+=draw_routes;draw_calls=draw_candidates=draw_routes=0;}
template<class F>void state(unsigned i,unsigned value,F call){
 auto want=requested.load(std::memory_order_relaxed);
 if(!(want&group(i))||!(groups(verified_local)&group(i))||!selected){entries[i]={};call();return;}
 if(!valid(i,value)||!eligible()||(quarantine.load(std::memory_order_relaxed)&(1u<<i))){entries[i]={};call();return;}
 auto g=generation.load(std::memory_order_relaxed);if(g!=gen){entries={};gen=g;}
 auto& e=entries[i];auto& s=local[i];
 if(e.known&&e.value==value){
  ++e.duplicates;
  if(audit(e.duplicates)){++s.audit;GLint actual=-1;if(i<4)glGetIntegerv(queries[i],&actual);else actual=glIsEnabled(caps[i-4])==GL_TRUE?1:0;
   if(actual!=static_cast<GLint>(value)){++s.bad;quarantine.fetch_or(1u<<i,std::memory_order_relaxed);e={};++s.pass;call();return;}
  }
  ++s.skip;return;
 }
 call();++s.pass;e={true,value,0};
}
void depth(GLboolean v){state(0,v,[&]{depth_orig(v);});}
void func(GLenum v){state(1,v,[&]{func_orig(v);});}
void cull(GLenum v){state(2,v,[&]{cull_orig(v);});}
void front(GLenum v){state(3,v,[&]{front_orig(v);});}
void capability(EnumFn fn,GLenum cap,bool on){for(unsigned i=0;i<caps.size();++i)if(caps[i]==cap){state(4+i,on?1u:0u,[&]{fn(cap);});return;}fn(cap);}
void enable(GLenum c){capability(enable_orig,c,true);}
void disable(GLenum c){capability(disable_orig,c,false);}
void draw(GLenum m,GLsizei n,GLenum t,const void* p){draw_orig(m,n,t,p);}
void inst(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i){
 if(routing||!(requested.load(std::memory_order_relaxed)&8)||!(groups(verified_local)&8)||!eligible()){inst_orig(m,n,t,p,i);return;}
 ++draw_calls;if(!singleton(m,n,t,i)){inst_orig(m,n,t,p,i);return;}++draw_candidates;
 // The GLES non-instanced command is the single instance operation. Keep
 // transform feedback outside this experiment and preserve the entire index range.
 GLboolean feedback=GL_TRUE;glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&feedback);
 if(feedback!=GL_FALSE){inst_orig(m,n,t,p,i);return;}
 routing=true;++draw_routes;draw_orig(m,n,t,p);routing=false;
}
template<class F>void hook_one(decltype(&pl_hook) h,void* lib,unsigned i,F detour,F& orig){
 auto a=dlsym(lib,names[i]);if(!a)return;for(unsigned j=0;j<i;++j)if(addresses[j]==a)return;
 addresses[i]=a;if(h(a,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),PL_HOOK_PRIORITY_NORMAL)==0&&orig)installed.fetch_or(1u<<i);
}
}
void install(decltype(&pl_hook) h,void* lib){if(!h||!lib||attempted.exchange(true))return;
 hook_one(h,lib,0,&depth,depth_orig);hook_one(h,lib,1,&func,func_orig);hook_one(h,lib,2,&cull,cull_orig);hook_one(h,lib,3,&front,front_orig);hook_one(h,lib,4,&enable,enable_orig);hook_one(h,lib,5,&disable,disable_orig);hook_one(h,lib,6,&draw,draw_orig);hook_one(h,lib,7,&inst,inst_orig);
}
void set_mask(unsigned m){m&=15;if(requested.exchange(m)!=m)++generation;}
unsigned mask(){return requested.load();}
unsigned available(){return groups(installed.load());}
void suspend(){selected=false;publish();entries={};}
void frame(EGLContext current,bool world){
 selected=false;entries={};ctx=current;
 if(current==EGL_NO_CONTEXT||!world)return;
 if(verified_ctx!=current){verified_ctx=current;verified_local=0;const char* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(version&&std::strncmp(version,"OpenGL ES 3.",12)==0){for(unsigned i=0;i<names.size();++i)if((installed.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==addresses[i])verified_local|=1u<<i;}verified=verified_local;}
 if(requested.load()&&groups(verified_local)){selected=true;++world_frames;gen=generation.load();}
}
std::string metrics(){std::ostringstream o;o<<" live_requested="<<requested.load()<<" live_hook_mask="<<installed.load()<<" live_proc_mask="<<verified.load()<<" live_quarantine="<<quarantine.load()<<" live_world_frames="<<world_frames.load();
 constexpr const char* label[]={"depth_mask","depth_func","cull_face","front_face","depth_test","cull_enable","stencil_test","dither","polygon_offset"};
 for(unsigned i=0;i<9;++i){auto& t=totals[i];o<<" live_"<<label[i]<<"_pass="<<t.pass.load()<<" live_"<<label[i]<<"_skip="<<t.skip.load()<<" live_"<<label[i]<<"_audit="<<t.audit.load()<<" live_"<<label[i]<<"_bad="<<t.bad.load();}
 o<<" singleton_calls="<<observed_draws.load()<<" singleton_candidates="<<candidate_draws.load()<<" singleton_routes="<<routed_draws.load();return o.str();}
}
