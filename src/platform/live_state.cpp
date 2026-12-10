#include "live_state.h"
#include "../live_policy.hpp"
#include "../client_render_policy.hpp"
#include "../vector_state_policy.hpp"
#include <GLES3/gl3.h>
#include <GLES3/gl31.h>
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
decltype(&glViewport) viewport_orig=nullptr;
decltype(&glScissor) scissor_orig=nullptr;
decltype(&glColorMask) color_orig=nullptr;
decltype(&glBlendFunc) blend_orig=nullptr;
decltype(&glBlendFuncSeparate) blend_separate_orig=nullptr;
decltype(&glDrawArrays) arrays_orig=nullptr;
decltype(&glDrawArraysInstanced) arrays_inst_orig=nullptr;
constexpr std::array<const char*,15> names={"glDepthMask","glDepthFunc","glCullFace","glFrontFace","glEnable","glDisable","glDrawElements","glDrawElementsInstanced","glViewport","glScissor","glColorMask","glBlendFunc","glBlendFuncSeparate","glDrawArrays","glDrawArraysInstanced"};
constexpr std::array<GLenum,4> queries={GL_DEPTH_WRITEMASK,GL_DEPTH_FUNC,GL_CULL_FACE_MODE,GL_FRONT_FACE};
constexpr std::array<GLenum,5> caps={GL_DEPTH_TEST,GL_CULL_FACE,GL_STENCIL_TEST,GL_DITHER,GL_POLYGON_OFFSET_FILL};
std::array<void*,15> addresses{};
std::atomic<unsigned> installed{0},requested{0},verified{0},quarantine{0},generation{1};
std::atomic<bool> attempted{false};
struct Totals{std::atomic<uint64_t> pass{0},skip{0},audit{0},bad{0};};
std::array<Totals,13> totals{};
struct Local{uint64_t pass=0,skip=0,audit=0,bad=0;};
thread_local std::array<Local,13> local{};
struct VectorEntry{bool known=false;State4 value{};};
thread_local std::array<VectorEntry,4> vectors{};
thread_local std::array<Entry,9> entries{};
thread_local EGLContext ctx=EGL_NO_CONTEXT,verified_ctx=EGL_NO_CONTEXT;
thread_local unsigned verified_local=0,gen=0;
thread_local bool indexed_state_possible=true;
using GetBooleanI=void(*)(GLenum,GLuint,GLboolean*);
using GetIntegerI=void(*)(GLenum,GLuint,GLint*);
thread_local GetBooleanI get_boolean_i=nullptr;
thread_local GetIntegerI get_integer_i=nullptr;
thread_local GLint max_draw_buffers=0;
thread_local bool selected=false,routing=false;
thread_local uint64_t draw_calls=0,draw_candidates=0,draw_routes=0;
std::atomic<int> surface_w{0},surface_h{0},observed_w{0},observed_h{0},attachment_w{0},attachment_h{0},observed_fbo{0};
std::atomic<uint64_t> resolution_samples{0},attachment_samples{0};
thread_local bool measure_world=false;
thread_local unsigned measure_budget=0;
thread_local GLint last_view[4]={};
thread_local GLint last_measure_fbo=-1;
thread_local unsigned draw_sample_counter=0;
std::atomic<uint64_t> default_draw_samples{0},offscreen_draw_samples{0};
std::atomic<int> default_view_w{0},default_view_h{0};
thread_local GLint best_w=0,best_h=0,best_fbo=0,best_aw=0,best_ah=0;
thread_local uint64_t best_score=0;
using TexLevelFn=void(*)(GLenum,GLint,GLenum,GLint*);
thread_local TexLevelFn tex_level=nullptr;
std::atomic<uint64_t> observed_draws{0},candidate_draws{0},routed_draws{0},world_frames{0},array_calls{0},array_routes{0},indexed_references{0},array_vertices{0};
unsigned groups(unsigned m){return ((m&3)==3?1u:0u)|((m&12)==12?2u:0u)|((m&48)==48?4u:0u)|((m&192)==192?8u:0u)|((m&256)?16u:0u)|((m&512)?32u:0u)|((m&1024)?64u:0u)|((m&6144)==6144?128u:0u);}
bool eligible(){return selected&&ctx!=EGL_NO_CONTEXT&&eglGetCurrentContext()==ctx;}
void publish(){for(unsigned i=0;i<13;++i){auto& a=local[i];auto& b=totals[i];if(a.pass)b.pass.fetch_add(a.pass,std::memory_order_relaxed);if(a.skip)b.skip.fetch_add(a.skip,std::memory_order_relaxed);if(a.audit)b.audit.fetch_add(a.audit,std::memory_order_relaxed);if(a.bad)b.bad.fetch_add(a.bad,std::memory_order_relaxed);a={};}if(draw_calls)observed_draws+=draw_calls;if(draw_candidates)candidate_draws+=draw_candidates;if(draw_routes)routed_draws+=draw_routes;draw_calls=draw_candidates=draw_routes=0;}
template<class F>void state(unsigned i,unsigned value,F call){
 auto want=requested.load(std::memory_order_relaxed);
 if(!(want&group(i))||!(groups(verified_local)&group(i))||!selected){entries[i]={};call();return;}
 if(!valid(i,value)||!eligible()||(quarantine.load(std::memory_order_relaxed)&(1u<<i))){entries[i]={};call();return;}
 auto g=generation.load(std::memory_order_relaxed);if(g!=gen){entries={};vectors={};gen=g;}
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
bool blend_factor(unsigned v,bool source_rgb){
 switch(v){case GL_ZERO:case GL_ONE:case GL_SRC_COLOR:case GL_ONE_MINUS_SRC_COLOR:case GL_DST_COLOR:case GL_ONE_MINUS_DST_COLOR:case GL_SRC_ALPHA:case GL_ONE_MINUS_SRC_ALPHA:case GL_DST_ALPHA:case GL_ONE_MINUS_DST_ALPHA:case GL_CONSTANT_COLOR:case GL_ONE_MINUS_CONSTANT_COLOR:case GL_CONSTANT_ALPHA:case GL_ONE_MINUS_CONSTANT_ALPHA:return true;case GL_SRC_ALPHA_SATURATE:return source_rgb;default:return false;}
}
bool blend_valid(State4 v){
 if(!blend_factor(v[0],true)||!blend_factor(v[1],false)||!blend_factor(v[2],false)||!blend_factor(v[3],false))return false;
 // Mixed constant-color/constant-alpha combinations may be rejected.
 bool c=false,a=false;for(int x:v){c|=x==GL_CONSTANT_COLOR||x==GL_ONE_MINUS_CONSTANT_COLOR;a|=x==GL_CONSTANT_ALPHA||x==GL_ONE_MINUS_CONSTANT_ALPHA;}return !(c&&a);
}
State4 read_vector(unsigned i){
 State4 value{-1,-1,-1,-1};
 if(i==0)glGetIntegerv(GL_VIEWPORT,value.data());
 else if(i==1)glGetIntegerv(GL_SCISSOR_BOX,value.data());
 else if(i==2){GLboolean b[4]={255,255,255,255};glGetBooleanv(GL_COLOR_WRITEMASK,b);for(unsigned j=0;j<4;++j)value[j]=b[j];}
 else{constexpr GLenum q[]={GL_BLEND_SRC_RGB,GL_BLEND_DST_RGB,GL_BLEND_SRC_ALPHA,GL_BLEND_DST_ALPHA};for(unsigned j=0;j<4;++j)glGetIntegerv(q[j],&value[j]);}
 return value;
}
template<class F>void vector_state(unsigned i,State4 value,bool valid_args,F call){
 auto& e=vectors[i];unsigned bit=16u<<i;
 if(!valid_args||!(requested.load(std::memory_order_relaxed)&bit)||!(groups(verified_local)&bit)||!eligible()||(quarantine.load(std::memory_order_relaxed)&(1u<<(9+i)))){e={};call();return;}
 auto g=generation.load(std::memory_order_relaxed);if(g!=gen){entries={};vectors={};gen=g;}
 auto& s=local[9+i];
 if(e.known&&same4(e.value,value)){
  // Every duplicate is checked. This is intentionally conservative for the
  // first device test; profiling will decide whether query costs are worthwhile.
  ++s.audit;auto actual=read_vector(i);
  bool all=true;
  if(i>=2&&indexed_state_possible){
   if(max_draw_buffers<1||max_draw_buffers>16||!get_boolean_i||!get_integer_i)all=false;
   else for(GLint slot=0;slot<max_draw_buffers&&all;++slot){
    State4 indexed{-1,-1,-1,-1};
    if(i==2){GLboolean b[4]={255,255,255,255};get_boolean_i(GL_COLOR_WRITEMASK,slot,b);for(unsigned j=0;j<4;++j)indexed[j]=b[j];}
    else{constexpr GLenum q[]={GL_BLEND_SRC_RGB,GL_BLEND_DST_RGB,GL_BLEND_SRC_ALPHA,GL_BLEND_DST_ALPHA};for(unsigned j=0;j<4;++j)get_integer_i(q[j],slot,&indexed[j]);}
    all=same4(indexed,value);
   }
  }
  if(all&&vector_duplicate(true,e.value,value,actual)){++s.skip;return;}
  ++s.bad;e={};++s.pass;call();return;
 }
 ++s.pass;call();e={true,value};
}
void measure_viewport(GLint x,GLint y,GLsizei w,GLsizei h){
 if(!measure_world||!measure_budget||x||y||w<64||h<64||eglGetCurrentContext()!=ctx)return;
 --measure_budget;
 GLint fb=-1;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
 if(last_measure_fbo==fb&&last_view[0]==x&&last_view[1]==y&&last_view[2]==w&&last_view[3]==h)return;
 last_measure_fbo=fb;last_view[0]=x;last_view[1]=y;last_view[2]=w;last_view[3]=h;
 if(fb==0){++default_draw_samples;default_view_w=w;default_view_h=h;return;}
 if(fb<0)return;
 ++offscreen_draw_samples;
 int sw=surface_w.load(),sh=surface_h.load();if(sw<=0||sh<=0||w>sw||h>sh)return;
 // Match aspect ratio within 3 percent; ignore square shadow maps and tiny
 // bloom targets. This identifies a candidate, not a guaranteed scene FBO.
 int64_t cross=int64_t(w)*sh-int64_t(h)*sw;if(cross<0)cross=-cross;
 if(cross*100>int64_t(h)*sw*3||w<sw/3||h<sh/3)return;
 ++resolution_samples;uint64_t area=uint64_t(w)*h;if(area<=best_score)return;
 best_score=area;best_w=w;best_h=h;best_fbo=fb;best_aw=best_ah=0;
 if(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return;
 GLint type=GL_NONE,name=0;glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);
 if(type!=GL_TEXTURE&&type!=GL_RENDERBUFFER)return;
 glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
 if(name<=0)return;
 GLint current=0,aw=0,ah=0;
 if(type==GL_RENDERBUFFER){
  glGetIntegerv(GL_RENDERBUFFER_BINDING,&current);if(current!=name)return;
  glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&aw);glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&ah);
 }else if(tex_level){
  // Texture target must be proven by current 2D binding, non-layered face.
  GLint face=0,level=-1;glGetIntegerv(GL_TEXTURE_BINDING_2D,&current);if(current!=name)return;
  glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE,&face);
  glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&level);
  if(face||level<0||level>15)return;
  tex_level(GL_TEXTURE_2D,level,GL_TEXTURE_WIDTH,&aw);tex_level(GL_TEXTURE_2D,level,GL_TEXTURE_HEIGHT,&ah);
 }
 if(aw>0&&ah>0){best_aw=aw;best_ah=ah;++attachment_samples;}
}
void viewport(GLint x,GLint y,GLsizei w,GLsizei h){State4 v{x,y,w,h};vector_state(0,v,rectangle_valid(v),[&]{viewport_orig(x,y,w,h);});if(measure_budget>8)measure_viewport(x,y,w,h);}
void scissor(GLint x,GLint y,GLsizei w,GLsizei h){State4 v{x,y,w,h};vector_state(1,v,rectangle_valid(v),[&]{scissor_orig(x,y,w,h);});}
void color(GLboolean r,GLboolean g,GLboolean b,GLboolean a){State4 v{r,g,b,a};vector_state(2,v,boolean4_valid(v),[&]{color_orig(r,g,b,a);});}
void blend(GLenum a,GLenum b){State4 v{int(a),int(b),int(a),int(b)};vector_state(3,v,blend_valid(v),[&]{blend_orig(a,b);});}
void blend_separate(GLenum a,GLenum b,GLenum c,GLenum d){State4 v{int(a),int(b),int(c),int(d)};vector_state(3,v,blend_valid(v),[&]{blend_separate_orig(a,b,c,d);});}
void measure_draw(){
 // Sample actual draw state, independent of viewport setter frequency and
 // deduplication. Budget is shared with viewport observations.
 if(!measure_world||!measure_budget||(++draw_sample_counter%32)!=1||eglGetCurrentContext()!=ctx)return;
 GLint v[4]={};glGetIntegerv(GL_VIEWPORT,v);measure_viewport(v[0],v[1],v[2],v[3]);
}
void draw(GLenum m,GLsizei n,GLenum t,const void* p){measure_draw();draw_orig(m,n,t,p);}
void inst(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i){
 measure_draw();
 if(routing||!(requested.load(std::memory_order_relaxed)&8)||!(groups(verified_local)&8)||!eligible()){inst_orig(m,n,t,p,i);return;}
 ++draw_calls;if(!singleton(m,n,t,i)){inst_orig(m,n,t,p,i);return;}++draw_candidates;
 // The GLES non-instanced command is the single instance operation. Keep
 // transform feedback outside this experiment and preserve the entire index range.
 GLboolean feedback=GL_TRUE;glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&feedback);
 if(feedback!=GL_FALSE){inst_orig(m,n,t,p,i);return;}
 routing=true;++draw_routes;indexed_references.fetch_add(static_cast<uint64_t>(n),std::memory_order_relaxed);draw_orig(m,n,t,p);routing=false;
}
void arrays(GLenum m,GLint first,GLsizei n){measure_draw();arrays_orig(m,first,n);}
void arrays_inst(GLenum m,GLint first,GLsizei n,GLsizei i){
 measure_draw();
 if(routing||!(requested.load(std::memory_order_relaxed)&8)||(verified_local&24576u)!=24576u||!eligible()){arrays_inst_orig(m,first,n,i);return;}
 ++array_calls;if(!osmium::array_singleton(m,first,n,i)){arrays_inst_orig(m,first,n,i);return;}
 GLboolean feedback=GL_TRUE;glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&feedback);
 if(feedback!=GL_FALSE){arrays_inst_orig(m,first,n,i);return;}
 routing=true;++array_routes;array_vertices.fetch_add(static_cast<uint64_t>(n),std::memory_order_relaxed);arrays_orig(m,first,n);routing=false;
}
template<class F>void hook_one(decltype(&pl_hook) h,void* lib,unsigned i,F detour,F& orig){
 auto a=dlsym(lib,names[i]);if(!a)return;for(unsigned j=0;j<i;++j)if(addresses[j]==a)return;
 addresses[i]=a;if(h(a,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),PL_HOOK_PRIORITY_NORMAL)==0&&orig)installed.fetch_or(1u<<i);
}
}
void install(decltype(&pl_hook) h,void* lib){if(!h||!lib||attempted.exchange(true))return;
 hook_one(h,lib,0,&depth,depth_orig);hook_one(h,lib,1,&func,func_orig);hook_one(h,lib,2,&cull,cull_orig);hook_one(h,lib,3,&front,front_orig);hook_one(h,lib,4,&enable,enable_orig);hook_one(h,lib,5,&disable,disable_orig);hook_one(h,lib,6,&draw,draw_orig);hook_one(h,lib,7,&inst,inst_orig);hook_one(h,lib,8,&viewport,viewport_orig);hook_one(h,lib,9,&scissor,scissor_orig);hook_one(h,lib,10,&color,color_orig);hook_one(h,lib,11,&blend,blend_orig);hook_one(h,lib,12,&blend_separate,blend_separate_orig);hook_one(h,lib,13,&arrays,arrays_orig);hook_one(h,lib,14,&arrays_inst,arrays_inst_orig);
}
void set_mask(unsigned m){m&=255;if(requested.exchange(m)!=m)++generation;}
unsigned mask(){return requested.load();}
unsigned available(){return groups(installed.load());}
void suspend(){
 if(measure_world&&best_score){observed_w=best_w;observed_h=best_h;observed_fbo=best_fbo;attachment_w=best_aw;attachment_h=best_ah;}
 measure_world=false;measure_budget=0;best_score=0;best_w=best_h=best_fbo=best_aw=best_ah=0;
 selected=false;publish();entries={};vectors={};
}
void set_surface_size(int w,int h){if(w>0&&h>0){surface_w=w;surface_h=h;}}
std::string resolution_summary(){std::ostringstream o;int w=observed_w.load(),h=observed_h.load(),aw=attachment_w.load(),ah=attachment_h.load();
 o<<"Surface "<<surface_w.load()<<"x"<<surface_h.load();
 if(w>0&&h>0)o<<" | FBO viewport "<<w<<"x"<<h;else o<<" | FBO viewport unknown";if(default_view_w.load()>0)o<<" | Default viewport "<<default_view_w.load()<<"x"<<default_view_h.load();
 if(aw>0&&ah>0)o<<" | attachment "<<aw<<"x"<<ah;else o<<" | attachment unknown";
 return o.str();
}
void frame(EGLContext current,bool world){
 selected=false;entries={};vectors={};ctx=current;
 if(current==EGL_NO_CONTEXT||!world)return;
 if(verified_ctx!=current){verified_ctx=current;verified_local=0;const char* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(version&&std::strncmp(version,"OpenGL ES 3.",12)==0){for(unsigned i=0;i<names.size();++i)if((installed.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==addresses[i])verified_local|=1u<<i;}verified=verified_local;
 indexed_state_possible=true;max_draw_buffers=0;get_boolean_i=nullptr;get_integer_i=nullptr;
 tex_level=nullptr;
 if(version&&std::strncmp(version,"OpenGL ES 3.",12)==0){
  if(version[12]>='1'&&version[12]<='9')tex_level=reinterpret_cast<TexLevelFn>(eglGetProcAddress("glGetTexLevelParameteriv"));
  bool es32=version[12]>='2'&&version[12]<='9';bool indexed_extension=false;GLint n=-1;glGetIntegerv(GL_NUM_EXTENSIONS,&n);if(n>=0&&n<=4096){for(GLint i=0;i<n;++i){auto p=reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,i));if(!p||!std::strcmp(p,"GL_EXT_draw_buffers_indexed")||!std::strcmp(p,"GL_OES_draw_buffers_indexed"))indexed_extension=true;}indexed_state_possible=es32||indexed_extension;}
  if(es32){get_boolean_i=reinterpret_cast<GetBooleanI>(eglGetProcAddress("glGetBooleani_v"));get_integer_i=reinterpret_cast<GetIntegerI>(eglGetProcAddress("glGetIntegeri_v"));glGetIntegerv(GL_MAX_DRAW_BUFFERS,&max_draw_buffers);}
 }
 }
 static thread_local unsigned sample_frame=0;if((verified_local&256u)&&++sample_frame%30==1){measure_world=true;measure_budget=12;draw_sample_counter=0;last_measure_fbo=-1;last_view[0]=last_view[1]=last_view[2]=last_view[3]=-1;}
 if(requested.load()&&groups(verified_local)){selected=true;++world_frames;gen=generation.load();}
}
std::string metrics(){std::ostringstream o;o<<" live_requested="<<requested.load()<<" live_hook_mask="<<installed.load()<<" live_proc_mask="<<verified.load()<<" live_quarantine="<<quarantine.load()<<" live_world_frames="<<world_frames.load();
 constexpr const char* label[]={"depth_mask","depth_func","cull_face","front_face","depth_test","cull_enable","stencil_test","dither","polygon_offset","viewport","scissor","color_mask","blend_func"};
 for(unsigned i=0;i<13;++i){auto& t=totals[i];o<<" live_"<<label[i]<<"_pass="<<t.pass.load()<<" live_"<<label[i]<<"_skip="<<t.skip.load()<<" live_"<<label[i]<<"_audit="<<t.audit.load()<<" live_"<<label[i]<<"_bad="<<t.bad.load();}
 o<<" singleton_calls="<<observed_draws.load()<<" singleton_candidates="<<candidate_draws.load()<<" singleton_routes="<<routed_draws.load()<<" geometry_array_calls="<<array_calls.load()<<" geometry_array_routes="<<array_routes.load()<<" geometry_index_references_routed="<<indexed_references.load()<<" geometry_array_vertices_routed="<<array_vertices.load()<<" render_surface_width="<<surface_w.load()<<" render_surface_height="<<surface_h.load()<<" render_fbo_viewport_width="<<observed_w.load()<<" render_fbo_viewport_height="<<observed_h.load()<<" render_fbo_id="<<observed_fbo.load()<<" render_attachment_width="<<attachment_w.load()<<" render_attachment_height="<<attachment_h.load()<<" render_resolution_samples="<<resolution_samples.load()<<" render_attachment_samples="<<attachment_samples.load()<<" render_default_samples="<<default_draw_samples.load()<<" render_offscreen_samples="<<offscreen_draw_samples.load()<<" render_default_width="<<default_view_w.load()<<" render_default_height="<<default_view_h.load();return o.str();}
}
