// Native selector recovered from Osmium main/src/platform/native_phase.cpp.
#include "culler.h"
#include "client26_safety.hpp"
#include "../visibility_engine.hpp"
#include "../particle_policy.hpp"
#include "../particle_distance.hpp"
#include "../client_render_policy.hpp"
#include "../texture_policy.hpp"
#include "../rgba_half.hpp"
#include "../terrain_downscale.hpp"
#include "../terrain_atlas_policy.hpp"
#include <memory>
#include <chrono>
#include <algorithm>
#include <new>
#include <cmath>
#include "phase_policy.h"
#include "native_options_policy.h"
#include <link.h>
#include <dlfcn.h>
#include <android/log.h>
#include <android/native_window.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cerrno>
#include <mutex>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <array>
#include <cstring>
#include <sstream>
#include <vector>
#include <string_view>
namespace osmium::phase {
namespace {
using SelectCuller=void(*)(void*,uint8_t);
std::array<SelectCuller,2> origSelect{};
std::atomic<unsigned> cullerHookMask{0},cullerRoleProof{0},selectorMatches{0},factoryProof{0};
std::array<std::atomic<uint64_t>,2> roleCalls{},roleRoutes{},roleVerified{};
std::atomic<bool> nativeOptionActive{false},caveRequest{false},caveHook{false},cullerQuarantine{false},attempted{false},build_match{false};
std::atomic<uint64_t> cullerCalls{0},cullerRequestedCalls{0},cullerRouted{0},cullerAlready{0},cullerPreserved{0},cullerPerspectiveVerified{0},cullerRoutedVerified{0},cullerAlreadyVerified{0},cullerResultRejected{0};
std::array<std::atomic<uint64_t>,6> cullerModes{};
std::atomic<int> lastNativeMode{-1},lastRequestedMode{-1},lastActualMode{-1};
uintptr_t perspectiveTable=0,manhattanTable=0;
using LegacyParticle=void(*)(void*,void*);
using ModernParticle=void(*)(void*,void*,void*,void*,void*);
using ParticleWriter=void(*)(void*,float,float,float,float,float);
LegacyParticle particle_legacy_orig=nullptr;ModernParticle particle_modern_orig=nullptr;ParticleWriter particle_writer_orig=nullptr;
std::atomic<int> particle_level{0};
std::atomic<uint64_t> distance_calls{0},distance_skips{0},distance_invalid{0};
std::atomic<bool> distance_hook{false};
LegacyParticle distance_orig=nullptr;
std::atomic<uint64_t> distance_raw{0};
using ColorFn=void(*)(void*,const void*);
using ActorRenderFn=void(*)(void*,void*,void*);
using ScaleGet=int(*)(void*);
using ScaleApply=void(*)(void*);
using ScaleNotify=void(*)(void*,void*);
ModernParticle modern2670_orig=nullptr;ColorFn color2670_orig=nullptr;ParticleWriter writer2670_orig=nullptr;
ActorRenderFn actor_render_orig=nullptr;ScaleGet scale_get_orig=nullptr;ScaleApply scale_apply_orig=nullptr;ScaleNotify scale_notify_orig=nullptr;
std::atomic<unsigned> modern2670_hooks{0},scale_hooks{0},actor_hook{0};
std::atomic<uint64_t> modern2670_calls{0},modern2670_centers{0},modern2670_far{0},modern2670_quads{0},modern2670_rejected{0},actor_render_calls{0},scale_apply_calls{0},scale_notify_calls{0},scale_reads{0},scale_routes{0},scale_unsupported{0};
std::atomic<int> scale_request{0},scale_native{-1},scale_effective{-1},entity_radius{0};
std::atomic<bool> client_world{false},actor_distance_ready{false};
std::atomic<unsigned> backend_requested{0},backend_effective{0},backend_available{0},backend_attempts{0},backend_successes{0};
std::atomic<uint64_t> actor_candidates{0},actor_distance_verified{0},actor_skips{0},actor_read_fail{0},actor_type_reject{0},particle_vertices_omitted{0},particle_quads_omitted{0},particle_quads_raster{0},scale_requested_reads{0},scale_generation{0},scale_seen_generation{0};
using ActorSubmit=void(*)(void*,void*,void*,void*,void*);
ActorSubmit actor_submit_orig=nullptr,actor_submit_alt_orig=nullptr;
std::array<std::atomic<uint64_t>,16> actor_type_samples{};
std::atomic<uint64_t> actor_type_sample_overflow{0};
// Encode type and count in a single atomic word, bounded memory, no per-pass allocation.
void record_actor_type(int type){
 uint64_t key=uint64_t(uint32_t(type))<<32;
 for(auto& slot:actor_type_samples){auto old=slot.load(std::memory_order_relaxed);
  if(!old){if(slot.compare_exchange_strong(old,key|1,std::memory_order_relaxed)){__android_log_print(ANDROID_LOG_INFO,"Osmium","native actor type=%d",type);return;}}
  if((old&0xffffffff00000000ULL)==key&&old){while((old&0xffffffffu)!=0xffffffffu){if(slot.compare_exchange_weak(old,old+1,std::memory_order_relaxed))return;}return;}
 }++actor_type_sample_overflow;
}
std::atomic<uint64_t> actor_alt_calls{0},actor_alt_skips{0},actor_far_pass_calls{0},actor_far_identity_reject{0},actor_far_site_reject{0},actor_far_no_pass{0};
std::atomic<unsigned> actor_submit_hook{0};
std::atomic<uint64_t> actor_submit_calls{0},actor_packet_camera{0},actor_packet_origin{0},actor_packet_world{0},actor_packet_reject{0},actor_far_native{0},actor_submit_other{0};
std::atomic<uint64_t> actor_near{0},actor_invalid_distance{0},actor_max_distance_mm{0};
using CameraSet=void(*)(void*,const void*);
CameraSet camera_set_orig=nullptr;
std::atomic<bool> world_camera_hook{false};
std::atomic<uint64_t> world_epoch{1},world_camera_captures{0},actor_world_context_reject{0},actor_world_context_match{0};
struct WorldCamera{void* context=nullptr;void* storage=nullptr;std::array<float,3> eye{},origin{};uint64_t epoch=0;};
thread_local WorldCamera world_camera;
using WorldRenderFn=void(*)(void*,void*,void*);
WorldRenderFn world_render_orig=nullptr;
std::atomic<bool> world_render_hook{false};
struct FrameCamera{std::array<float,3> eye{},origin{};uint64_t epoch=0;bool valid=false;};
thread_local const FrameCamera* frame_camera=nullptr;
std::atomic<uint64_t> frame_camera_captures{0},frame_camera_rejects{0},actor_frame_camera_used{0},actor_frame_camera_disagree{0},actor_frame_camera_far{0},actor_frame_camera_missing{0},actor_target_only_reject{0};
std::mutex world_camera_mu;
WorldCamera shared_world_camera;
bool shared_camera_ambiguous=false;
std::atomic<uint64_t> actor_cross_context{0},actor_no_world_snapshot{0},actor_zombie_checks{0},actor_zombie_skips{0},camera_conflicts{0};
std::atomic<bool> actor_bounds_proof{false};
std::atomic<uint64_t> actor_bounds_checked{0},actor_bounds_rejected{0},actor_bounds_near{0},actor_camera_busy{0},actor_pass_reads_avoided{0},actor_stale_scope{0};
struct ActorScope{void* actor=nullptr;bool cull=false;bool type_checked=false,allowed=false,pass_seen=false;int type=0;uint64_t epoch=0;int radius=0;};
thread_local ActorScope* actor_scope=nullptr;
using VisibilityDispatch=void(*)(void*,void*,void*,const void*,const void*,uint32_t);
VisibilityDispatch visibility_dispatch_orig=nullptr;
std::atomic<bool> visibility_dispatch_hook{false},visibility_inspector_enabled{false};
std::atomic<uint64_t> vis_calls{0},vis_samples{0},vis_null{0},vis_read_fail{0},vis_valid_bounds{0},vis_position_disagree{0},vis_camera_same{0},vis_camera_unknown{0},vis_kept{0},vis_log_lines{0};
using PlayerPredicate=bool(*)(void*);
PlayerPredicate actor_is_player=nullptr;
std::atomic<uint64_t> actor_player_protected{0},actor_category_rejected{0},actor_category_accepted{0},actor_category_read_failed{0};
using ShadowHookFn=void*(*)(void*,void*,void**);
using DobbyHookFn=int(*)(void*,void*,void**);
ShadowHookFn shadow_hook=nullptr;DobbyHookFn dobby_hook=nullptr;
Hook native_preloader=nullptr;
// The alternatives are explicit opt-in, resolved only from already loaded
// libraries. Never patch the same target through multiple backends.
int native_attach_backend(void* target,void* replacement,void** orig,PLHookPriority priority){
 if(!target||!replacement||!orig||*orig){
  __android_log_print(ANDROID_LOG_WARN,"Osmium","native backend refused target=%p replacement=%p output=%p",target,replacement,static_cast<void*>(orig));
  return -1;
 }
 ++backend_attempts;int result=-1;
 unsigned chosen=backend_effective.load();
 if(chosen==1&&shadow_hook)result=shadow_hook(target,replacement,orig)&&*orig?0:-1;
 else if(chosen==2&&dobby_hook)result=dobby_hook(target,replacement,orig);
 else if(chosen==0&&native_preloader)result=native_preloader(target,replacement,orig,priority);
 if(result==0&&*orig)++backend_successes;
 return result;
}
Hook resolve_backend(Hook preloader){
 native_preloader=preloader;
 void* sh=dlopen("libshadowhook.so",RTLD_NOW|RTLD_NOLOAD);
 void* db=dlopen("libdobby.so",RTLD_NOW|RTLD_NOLOAD);
 // Do not initialize or change another mod's ShadowHook shared-mode state.
 // Use UNIQUE mode only if already initialized in that mode.
 if(sh){using GetInt=int(*)();auto mode=reinterpret_cast<GetInt>(dlsym(sh,"shadowhook_get_mode"));auto err=reinterpret_cast<GetInt>(dlsym(sh,"shadowhook_get_init_errno"));
  if(mode&&err&&err()==0&&mode()==1)shadow_hook=reinterpret_cast<ShadowHookFn>(dlsym(sh,"shadowhook_hook_func_addr"));}
 if(db)dobby_hook=reinterpret_cast<DobbyHookFn>(dlsym(db,"DobbyHook"));
 backend_available=(preloader?1u:0u)|(shadow_hook?2u:0u)|(dobby_hook?4u:0u);
 auto want=backend_requested.load();
 backend_effective=(want==1&&shadow_hook)?1u:(want==2&&dobby_hook)?2u:0u;
 return &native_attach_backend;
}
uintptr_t client_base=0;
using WindowGeometry=decltype(&ANativeWindow_setBuffersGeometry);
WindowGeometry geometry_original=nullptr;
void* android_library=nullptr;
std::atomic<bool> geometry_hook{false};
std::atomic<uint64_t> geometry_events{0},geometry_applied{0},geometry_failed{0},geometry_ambiguous{0},geometry_verified{0};
std::atomic<int> requested_w{0},requested_h{0},applied_w{0},applied_h{0},egl_w{0},egl_h{0};
std::atomic<bool> geometry_matches{false};
std::atomic<uint64_t> raster_size_pair{0},raster_generation{0},viewport_fixes{0},scissor_fixes{0},raster_offscreen{0},raster_unconfirmed{0};
std::atomic<unsigned> raster_hooks{0};
decltype(&glViewport) viewport_original=nullptr;
decltype(&glScissor) scissor_original=nullptr;
void* raster_library=nullptr;
struct RasterContext{
 EGLContext context=EGL_NO_CONTEXT;EGLSurface surface=EGL_NO_SURFACE;
 uint64_t pair=0,generation=0;bool verified=false,logical=false;
};
thread_local RasterContext raster_context;
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
thread_local osmium::client26::FramebufferShadow fbo_shadow;
thread_local osmium::client26::VerifiedFbo fbo_verified;
osmium::client26::DiagnosticEpoch fbo_cache_epoch;
thread_local uint64_t fbo_cache_token=0;
std::atomic<bool> fbo_static_proof{false},fbo_cache_quarantine{false};
std::atomic<uint64_t> fbo_cache_hits{0},fbo_driver_queries{0},fbo_cache_confirmations{0};
osmium::client26::DiagnosticEpoch graphics_audit_epoch;
thread_local uint64_t graphics_thread_token=0;
thread_local unsigned fbo_sample_index=0;
std::atomic<uint64_t> fbo_query_samples{0},fbo_query_ns{0};
std::atomic<unsigned> resource_audit_mask{0};
std::atomic<uint64_t> tex_image_requests{0},tex_sub_requests{0},tex_delete_requests{0},tex_attach_requests{0},program_use_requests{0},tex_image_area{0},tex_sub_area{0},tex_null_data_requests{0};
decltype(&glTexImage2D) tex_image_original=nullptr;
decltype(&glTexSubImage2D) tex_sub_original=nullptr;
decltype(&glDeleteTextures) tex_delete_original=nullptr;
decltype(&glFramebufferTexture2D) tex_attach_original=nullptr;
decltype(&glUseProgram) program_use_original=nullptr;
bool graphics_audit_active(){
 const auto token=graphics_audit_epoch.token();
 if(token!=graphics_thread_token){
  fbo_shadow.invalidate();fbo_verified.invalidate();fbo_sample_index=0;graphics_thread_token=token;
 }
 return (token&1u)!=0;
}
void tex_image_audit(GLenum target,GLint level,GLint internalformat,GLsizei w,GLsizei h,GLint border,GLenum format,GLenum type,const void* data){
 if(!tex_image_original)return;
 tex_image_original(target,level,internalformat,w,h,border,format,type,data);
 if(!graphics_audit_active())return;
 tex_image_requests.fetch_add(1,std::memory_order_relaxed);
 if(osmium::client26::valid_upload_rect(level,w,h))
  tex_image_area.fetch_add(osmium::client26::requested_area(w,h),std::memory_order_relaxed);
 if(!data)tex_null_data_requests.fetch_add(1,std::memory_order_relaxed);
}
void tex_sub_audit(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const void* data){
 if(!tex_sub_original)return;
 tex_sub_original(target,level,x,y,w,h,format,type,data);
 if(!graphics_audit_active())return;
 tex_sub_requests.fetch_add(1,std::memory_order_relaxed);
 if(osmium::client26::valid_upload_rect(level,w,h))
  tex_sub_area.fetch_add(osmium::client26::requested_area(w,h),std::memory_order_relaxed);
}
void tex_delete_audit(GLsizei n,const GLuint* ids){
 if(!tex_delete_original)return;
 tex_delete_original(n,ids);
 if(graphics_audit_active())tex_delete_requests.fetch_add(1,std::memory_order_relaxed);
}
void tex_attach_audit(GLenum target,GLenum attachment,GLenum textarget,GLuint tex,GLint level){
 if(!tex_attach_original)return;
 tex_attach_original(target,attachment,textarget,tex,level);
 if(graphics_audit_active())tex_attach_requests.fetch_add(1,std::memory_order_relaxed);
}
void program_use_audit(GLuint program){
 if(!program_use_original)return;
 program_use_original(program);
 if(graphics_audit_active())program_use_requests.fetch_add(1,std::memory_order_relaxed);
}
std::atomic<unsigned> fbo_audit_mask{0};
std::atomic<uint64_t> fbo_bind_calls{0},fbo_delete_calls{0},fbo_matches{0},fbo_mismatches{0},fbo_unknown{0};
decltype(&glBindFramebuffer) fbo_bind_original=nullptr;
decltype(&glDeleteFramebuffers) fbo_delete_original=nullptr;
void fbo_bind_audit(GLenum target,GLuint id){
 if(!fbo_bind_original)return;
 fbo_verified.invalidate();
 fbo_bind_original(target,id);
 if(!graphics_audit_active())return;
 using T=osmium::client26::FramebufferShadow::Target;
 auto t=target==GL_FRAMEBUFFER?T::both:target==GL_DRAW_FRAMEBUFFER?T::draw:target==GL_READ_FRAMEBUFFER?T::read:T::invalid;
 fbo_shadow.bind(t,id);fbo_bind_calls.fetch_add(1,std::memory_order_relaxed);
}
void fbo_delete_audit(GLsizei count,const GLuint* ids){
 if(!fbo_delete_original)return;
 fbo_verified.invalidate();
 fbo_delete_original(count,ids);
 if(!graphics_audit_active())return;
 fbo_shadow.deletion(count);
 fbo_delete_calls.fetch_add(1,std::memory_order_relaxed);
}
#endif
void reset_raster_context(){
 raster_context={};
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 fbo_shadow.invalidate();fbo_verified.invalidate();
#endif
}
decltype(&eglMakeCurrent) raster_make_original=nullptr;
decltype(&eglReleaseThread) raster_release_original=nullptr;
decltype(&eglTerminate) raster_terminate_original=nullptr;
std::atomic<unsigned> raster_lifecycle_hooks{0};
std::atomic<uint64_t> raster_context_queries{0},raster_context_cached{0},raster_fast_forward{0};
void* raster_egl_library=nullptr;
EGLBoolean raster_make(EGLDisplay d,EGLSurface draw,EGLSurface read_surface,EGLContext context){
 reset_raster_context();return raster_make_original?raster_make_original(d,draw,read_surface,context):EGL_FALSE;
}
EGLBoolean raster_release(){
 reset_raster_context();return raster_release_original?raster_release_original():EGL_FALSE;
}
EGLBoolean raster_terminate(EGLDisplay d){
 reset_raster_context();auto result=raster_terminate_original?raster_terminate_original(d):EGL_FALSE;
 if(result)++raster_generation;return result;
}
bool raster_default(uint64_t pair,bool refresh){
 if(!pair||raster_hooks.load(std::memory_order_acquire)!=3)return false;
 auto gen=raster_generation.load(std::memory_order_acquire);auto& r=raster_context;
 bool cached=!refresh&&raster_lifecycle_hooks.load(std::memory_order_acquire)==7&&r.verified&&r.pair==pair&&r.generation==gen;
 if(!cached){
  ++raster_context_queries;
  auto ctx=eglGetCurrentContext();auto surf=eglGetCurrentSurface(EGL_DRAW);
  if(ctx==EGL_NO_CONTEXT||surf==EGL_NO_SURFACE){reset_raster_context();return false;}
  if(ctx!=r.context||surf!=r.surface||pair!=r.pair||gen!=r.generation){reset_raster_context();r={ctx,surf,pair,gen,false,false};}
  if(!r.verified){
   auto display=eglGetCurrentDisplay();auto actual=osmium::physical_size(pair);EGLint w=0,h=0;
   if(display==EGL_NO_DISPLAY||!eglQuerySurface(display,surf,EGL_WIDTH,&w)||!eglQuerySurface(display,surf,EGL_HEIGHT,&h)||w!=actual.width||h!=actual.height){++raster_unconfirmed;return false;}
   r.verified=true;
  }
 }else raster_context_cached.fetch_add(1,std::memory_order_relaxed);
 // Only the known game viewport/scissor callers reach this query. Never
 // query on draws or modify an offscreen target.
 GLint fbo=-1;
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 const bool audit=graphics_audit_active();
 const auto token=fbo_cache_epoch.token();
 if(token!=fbo_cache_token){fbo_verified.invalidate();fbo_cache_token=token;}
 const bool cache_enabled=audit&&(token&1u)&&fbo_static_proof.load(std::memory_order_acquire)&&
   !fbo_cache_quarantine.load(std::memory_order_acquire)&&fbo_audit_mask.load(std::memory_order_acquire)==3&&
   raster_lifecycle_hooks.load(std::memory_order_acquire)==7;
 uint32_t known=0;
 // Viewports always query. Only scissor on the already verified EGL
 // context may reuse a driver-confirmed binding, up to 15 times.
 if(cache_enabled&&cached&&!refresh&&fbo_verified.take(known)){
  if(!fbo_cache_quarantine.load(std::memory_order_acquire)&&fbo_cache_epoch.token()==token){
   fbo_cache_hits.fetch_add(1,std::memory_order_relaxed);
   if(known!=0)raster_offscreen.fetch_add(1,std::memory_order_relaxed);
   return known==0;
  }
 }
 if(audit)fbo_driver_queries.fetch_add(1,std::memory_order_relaxed);
 // Sample only 1/256 queries; timing includes the driver call, not GPU time.
 if(audit&&((++fbo_sample_index&255u)==0)){
  const auto start=std::chrono::steady_clock::now();
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
  const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
  if(elapsed>=0){fbo_query_ns.fetch_add(static_cast<uint64_t>(elapsed),std::memory_order_relaxed);fbo_query_samples.fetch_add(1,std::memory_order_relaxed);}
 }else
#endif
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 if(audit&&fbo_audit_mask.load(std::memory_order_relaxed)==3&&fbo>=0){
  using C=osmium::client26::FramebufferShadow::Comparison;
  auto c=fbo_shadow.compare_draw(static_cast<uint32_t>(fbo));
  auto& counter=c==C::match?fbo_matches:c==C::mismatch?fbo_mismatches:fbo_unknown;
  counter.fetch_add(1,std::memory_order_relaxed);
  if(c==C::mismatch){
   fbo_verified.invalidate();
   if(!fbo_cache_quarantine.exchange(true,std::memory_order_acq_rel))
    __android_log_print(ANDROID_LOG_WARN,"Osmium","FBO cache quarantined: shadow disagreed with driver; actual=%d",fbo);
  }else if(c==C::match&&cache_enabled){
   fbo_verified.confirm(static_cast<uint32_t>(fbo));
   fbo_cache_confirmations.fetch_add(1,std::memory_order_relaxed);
  }else fbo_verified.invalidate();
 }else fbo_verified.invalidate();
#endif
 if(fbo!=0){raster_offscreen.fetch_add(1,std::memory_order_relaxed);return false;}
 return true;
}
__attribute__((noinline)) void viewport_detour(GLint x,GLint y,GLsizei w,GLsizei h){
 if(!viewport_original)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto pair=raster_size_pair.load(std::memory_order_acquire);
 if(pair&&client_base&&(pc==client_base+0x135ce3f4||pc==client_base+0x135d2a88)&&raster_default(pair,true)){
  auto native=osmium::native_size(pair),physical=osmium::physical_size(pair);
  osmium::SurfaceRect r{x,y,w,h};
  // Establish the coordinate domain from an exact full-size viewport.
  // Physical-sized full viewports already match the reduced EGL surface.
  if(osmium::whole_rect(r,native))raster_context.logical=true;
  else if(osmium::whole_rect(r,physical))raster_context.logical=false;
  if(raster_context.logical&&osmium::rect_inside(r,native)){
   auto out=osmium::scale_rect(r,native,physical);viewport_fixes.fetch_add(1,std::memory_order_relaxed);
   viewport_original(out.x,out.y,out.w,out.h);return;
  }
 }
 viewport_original(x,y,w,h);
}
__attribute__((noinline)) void scissor_detour(GLint x,GLint y,GLsizei w,GLsizei h){
 if(!scissor_original)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto pair=raster_size_pair.load(std::memory_order_acquire);
 if(pair&&client_base&&(pc==client_base+0x135cc80c||pc==client_base+0x135cc860||pc==client_base+0x135ce5bc)){
  const auto native=osmium::native_size(pair),physical=osmium::physical_size(pair);
  const osmium::SurfaceRect r{x,y,w,h};
  if(raster_context.verified&&raster_context.logical&&
     raster_context.pair==pair&&
     raster_context.generation==raster_generation.load(std::memory_order_acquire)&&
     osmium::rect_inside(r,native)){
   const auto out=osmium::scale_rect(r,native,physical);
   if(!osmium::same_rect(r,out)){
    if(raster_default(pair,false)&&raster_context.logical){
     scissor_fixes.fetch_add(1,std::memory_order_relaxed);
     scissor_original(out.x,out.y,out.w,out.h);return;
    }
   }else raster_fast_forward.fetch_add(1,std::memory_order_relaxed);
  }else raster_fast_forward.fetch_add(1,std::memory_order_relaxed);
 }
 scissor_original(x,y,w,h);
}
// Retain only numeric identity on the calling thread to prevent compounding.
// Never retain ownership, dereference it later, or synthesize a resize.
struct GeometryHistory{ANativeWindow* identity=nullptr;int input_w=0,input_h=0,output_w=0,output_h=0,format=0;};
using WindowRef=void(*)(ANativeWindow*);
WindowRef window_acquire=nullptr,window_release=nullptr;
decltype(&eglCreateWindowSurface) create_surface_orig=nullptr;
decltype(&eglDestroySurface) destroy_surface_orig=nullptr;
std::atomic<bool> live_surface_hooks{false};
std::atomic<uint64_t> live_resize_calls{0},live_resize_accepted{0},live_resize_failed{0},live_resize_confirmed{0},live_surface_bindings{0},live_surface_releases{0};
std::mutex surface_mu;
struct SurfaceBinding {
 EGLDisplay display=EGL_NO_DISPLAY;EGLSurface surface=EGL_NO_SURFACE;ANativeWindow* window=nullptr;
 int w=0,h=0,format=0,accepted_w=0,accepted_h=0;
 uint64_t attempted_generation=0;bool waiting=false;int pending_percent=0;unsigned wait_frames=0;
};
SurfaceBinding binding;
std::atomic<bool> live_waiting{false};
std::atomic<uint64_t> live_recreate_bindings{0},live_resize_timeouts{0};
void release_binding_locked(){
 if(binding.window&&window_release){window_release(binding.window);++live_surface_releases;}
 binding={};live_waiting=false;
}
__attribute__((noinline)) EGLSurface create_surface(EGLDisplay d,EGLConfig cfg,EGLNativeWindowType native,const EGLint* attrs);
EGLBoolean destroy_surface(EGLDisplay d,EGLSurface s){
 if(!destroy_surface_orig)return EGL_FALSE;
 std::lock_guard lock(surface_mu);
 auto ok=destroy_surface_orig(d,s);
 if(ok&&binding.display==d&&binding.surface==s){
  release_binding_locked();raster_size_pair=0;++raster_generation;geometry_matches=false;
 }
 return ok;
}
thread_local GeometryHistory geometry_history;
__attribute__((noinline)) EGLSurface create_surface(EGLDisplay d,EGLConfig cfg,EGLNativeWindowType native,const EGLint* attrs){
 if(!create_surface_orig)return EGL_NO_SURFACE;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto result=create_surface_orig(d,cfg,native,attrs);
 auto* window=reinterpret_cast<ANativeWindow*>(native);auto old=geometry_history;
 bool initial=pc==client_base+0x135d3878,recreated=pc==client_base+0x135d53b0;
 if(result==EGL_NO_SURFACE||!window||(!initial&&!recreated)||!window_acquire||!window_release||!live_surface_hooks.load())return result;
 if(initial&&(old.identity!=window||old.input_w<=0||old.input_h<=0))return result;
 std::lock_guard lock(surface_mu);release_binding_locked();window_acquire(window);
 if(initial)binding={d,result,window,old.input_w,old.input_h,old.format,old.output_w,old.output_h,scale_seen_generation.load(),false};
 else{binding={d,result,window};++live_recreate_bindings;}++live_surface_bindings;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","live surface bound egl=%p window=%p native=%dx%d",result,window,old.input_w,old.input_h);
 return result;
}
__attribute__((noinline)) int32_t geometry_detour(ANativeWindow* window,int32_t w,int32_t h,int32_t format){
 if(!geometry_original)return -EINVAL;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(!window||!client_base||(pc!=client_base+0x135d3854&&pc!=client_base+0x135d5410))return geometry_original(window,w,h,format);
 std::lock_guard lock(surface_mu);
 ++geometry_events;
 auto gen=scale_generation.load(std::memory_order_acquire);
 int want=scale_request.load(std::memory_order_relaxed);
 auto& old=geometry_history;
 bool repeated_scaled=old.identity==window&&old.output_w>0&&old.output_h>0&&w==old.output_w&&h==old.output_h&&(w!=old.input_w||h!=old.input_h);
 if(repeated_scaled){
  ++geometry_ambiguous;
  // Never scale an already reduced request a second time, nor fabricate
  // original dimensions on a possibly reused native window.
  return geometry_original(window,w,h,format);
 }
 requested_w=w;requested_h=h;geometry_matches=false;
 auto out=osmium::scaled_surface(w,h,want);
 if(want&&out.width&&out.height&&raster_hooks.load(std::memory_order_acquire)==3){
  auto result=geometry_original(window,out.width,out.height,format);
  if(result==0){
   old={window,w,h,out.width,out.height,format};
   if(binding.window==window){binding.w=w;binding.h=h;binding.format=format;binding.accepted_w=out.width;binding.accepted_h=out.height;binding.attempted_generation=gen;binding.waiting=false;live_waiting=false;}applied_w=out.width;applied_h=out.height;
   raster_size_pair.store(osmium::pack_surface({w,h},{out.width,out.height}),std::memory_order_release);++raster_generation;
   scale_effective=want;scale_seen_generation=gen;++geometry_applied;
   __android_log_print(ANDROID_LOG_INFO,"Osmium","surface geometry native=%dx%d accepted=%dx%d scale=%d caller=%p",w,h,out.width,out.height,want,reinterpret_cast<void*>(pc));
   return result;
  }
  ++geometry_failed;
  __android_log_print(ANDROID_LOG_WARN,"Osmium","scaled geometry rejected rc=%d; forwarding original %dx%d",result,w,h);
 }
 auto rc=geometry_original(window,w,h,format);
 if(!rc){
  old={window,w,h,w,h,format};
  if(binding.window==window){binding.w=w;binding.h=h;binding.format=format;binding.accepted_w=w;binding.accepted_h=h;binding.attempted_generation=gen;binding.waiting=false;live_waiting=false;}applied_w=w;applied_h=h;scale_effective=want?0:100;
  raster_size_pair.store(0,std::memory_order_release);++raster_generation;
  // Positive unsupported or rejected scale remains pending rather than
  // claiming that a native geometry event applied the requested value.
  if(!want)scale_seen_generation=gen;
 }
 return rc;
}
struct Modern2670Scope{std::array<float,3> eye{};bool valid=false,far=false,omit=false;void* builder=nullptr;int next=0;float x=0,y=0,z=0;int radius=0;uint64_t centers=0,far_count=0,quads=0,omitted=0,raster=0,vertices=0,rejected=0;};
thread_local Modern2670Scope* modern2670_scope=nullptr;
thread_local unsigned scale_scope=0;
thread_local void* scale_option=nullptr;

std::atomic<unsigned> particle_hooks{0},particle_proof{0},particle_pattern_mask{0},particle_edge_mask{0};
std::atomic<uint64_t> legacy_scopes{0},modern_scopes{0},particle_groups{0},particle_collapsed{0},particle_unknown{0},particle_sequence_reject{0};
std::array<uintptr_t,8> particle_pc{};
struct ParticleScope {void* builder=nullptr;uintptr_t identity=0;unsigned group=0;int expected=0;bool collapse=false;float x=0,y=0,z=0;int level=0;};
thread_local ParticleScope* particle_scope=nullptr;
struct ParticleGuard{ParticleScope* previous;ParticleGuard(ParticleScope& s):previous(particle_scope){particle_scope=&s;}~ParticleGuard(){particle_scope=previous;}};
std::atomic<unsigned> particle_active_scopes{0};
struct ParticleCountGuard{ParticleCountGuard(){particle_active_scopes.fetch_add(1,std::memory_order_relaxed);}~ParticleCountGuard(){particle_active_scopes.fetch_sub(1,std::memory_order_relaxed);}};

std::atomic<unsigned> entity_identity_mask{0};std::atomic<uint64_t> culler_native_returns{0};
template<class T>bool read(const void* base,size_t off,T& out){
    uintptr_t a=reinterpret_cast<uintptr_t>(base)&0x00ffffffffffffffULL;
    if(!a||off>0x00ffffffffffffffULL-a||sizeof(T)>0x00ffffffffffffffULL-a-off)return false;
    iovec l{&out,sizeof(T)},r{reinterpret_cast<void*>(a+off),sizeof(T)};
#if defined(SYS_process_vm_readv)
    return syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)==static_cast<long>(sizeof(T));
#else
    return false;
#endif
}

__attribute__((noinline)) void world_render_camera(void* self,void* screen,void* view){
 if(!world_render_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 // Capture by value within the lifetime of the verified world-render
 // invocation. Never retain renderer/actor pointers across calls.
 FrameCamera frame{};
 auto* previous=frame_camera;
 if(entity_radius.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_acquire)&&self&&screen&&view&&(pc==client_base+0x9287a3c||pc==client_base+0x9287acc)){
  void* renderer=nullptr;std::array<float,6> coords{};
  if(read(self,0x440,renderer)&&renderer&&read(renderer,0x61c,coords)){
   std::copy_n(coords.begin(),3,frame.eye.begin());
   std::copy_n(coords.begin()+3,3,frame.origin.begin());
   frame.epoch=world_epoch.load(std::memory_order_acquire);
   frame.valid=osmium::native_actor_squared(frame.eye,frame.origin)>=0;
  }
  if(frame.valid)++frame_camera_captures;else ++frame_camera_rejects;
 }
 // Nested unrelated rendering must not inherit the outer camera.
 struct Restore{const FrameCamera* prev;~Restore(){frame_camera=prev;}} restore{previous};
 frame_camera=frame.valid?&frame:nullptr;
 world_render_orig(self,screen,view);
}
__attribute__((noinline)) void camera_set(void* context,const void* value){
 if(!camera_set_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 camera_set_orig(context,value);
 if(!context||!value||!client_world.load(std::memory_order_relaxed)||!entity_radius.load(std::memory_order_relaxed))return;
 if(pc!=client_base+0xad7558c&&pc!=client_base+0xad901b0)return;
 void* storage=nullptr;std::array<float,3> eye{},origin{};
 // Both verified world callsites pass renderer+0x61c and immediately
 // afterward renderer+0x628 to the two camera setters. Copy values only.
 if(!read(context,0xa8,storage)||!storage||!read(storage,0x2c,eye)||!read(value,12,origin))return;
 if(osmium::native_actor_squared(eye,eye)<0||osmium::native_actor_squared(origin,origin)<0)return;
 world_camera={context,storage,eye,origin,world_epoch.load(std::memory_order_acquire)};
 {std::lock_guard lock(world_camera_mu);
  if(shared_world_camera.epoch!=world_camera.epoch){shared_world_camera=world_camera;shared_camera_ambiguous=false;}
  else if(osmium::native_actor_squared(shared_world_camera.eye,eye)>1.0||osmium::native_actor_squared(shared_world_camera.origin,origin)>1.0){
   shared_camera_ambiguous=true;++camera_conflicts;
  }
 }
 ++world_camera_captures;
}
void distance_legacy(void* actor,void* context){
 if(!distance_orig)return;
 ++distance_raw;
 int radius=particle_level.load(std::memory_order_relaxed);
 if(!radius||!distance_hook.load(std::memory_order_relaxed)){distance_orig(actor,context);return;}
 ++distance_calls;
 std::array<float,3> a{},b{},eye{};void* camera=nullptr;float t=0,minimum=0;
 if(!actor||!context||!read(actor,0xe4,a)||!read(actor,0xf0,b)||!read(context,0x10,camera)||!camera||!read(camera,0,eye)||!read(context,0x30,t)||!read(context,0x20,minimum)){++distance_invalid;distance_orig(actor,context);return;}
 if(osmium::distant_particle(a,b,eye,t,minimum,radius)){++distance_skips;return;}
 distance_orig(actor,context);
}
void modern2670(void* self,void* context,void* c,void* eye,void* batch){
 if(!modern2670_orig)return;
 int radius=particle_level.load(std::memory_order_relaxed);
 if(!radius||modern2670_hooks.load()!=7){modern2670_orig(self,context,c,eye,batch);return;}
 ++modern2670_calls;
 Modern2670Scope scope;scope.radius=radius;scope.valid=eye&&read(eye,0,scope.eye);
 auto* prev=modern2670_scope;
 struct Restore{Modern2670Scope* prev;~Restore(){modern2670_scope=prev;}} restore{prev};
 modern2670_scope=&scope;
 modern2670_orig(self,context,c,eye,batch);
 if(scope.next)++scope.rejected;
 modern2670_centers+=scope.centers;modern2670_far+=scope.far_count;modern2670_quads+=scope.quads;particle_quads_omitted+=scope.omitted;particle_quads_raster+=scope.raster;particle_vertices_omitted+=scope.vertices;modern2670_rejected+=scope.rejected;
}
__attribute__((noinline)) void modern2670_color(void* builder,const void* particle){
 if(!color2670_orig)return;
 auto* s=modern2670_scope;
 if(!s){color2670_orig(builder,particle);return;}
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(pc==client_base+0xa6326e8){
  if(s->next)++s->rejected;
  s->next=0;s->far=false;s->omit=false;s->builder=builder;
  if(s->valid&&builder&&particle){
   std::array<float,3> p{};
   if(read(particle,0x34,p)){
    ++s->centers;s->far=osmium::modern_distant(p,s->eye,s->radius);
    if(s->far)++s->far_count;
   }else ++s->rejected;
  }
 }
 color2670_orig(builder,particle);
}
__attribute__((noinline)) void modern2670_writer(void* builder,float x,float y,float z,float u,float v){
 if(!writer2670_orig)return;
 auto* s=modern2670_scope;
 if(s&&s->far&&s->builder==builder){
  auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  constexpr uintptr_t ret[]={0xa633608,0xa63362c,0xa633648,0xa63366c};
  int i=-1;for(int k=0;k<4;++k)if(pc==client_base+ret[k])i=k;
  if(i==0&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)){
   if(s->next)++s->rejected;
   s->x=x;s->y=y;s->z=z;s->next=1;
   unsigned count=0;std::array<unsigned char,0x105> fields{};
   bool ok=read(builder,0x194,fields);if(ok)std::memcpy(&count,fields.data()+0xfc,4);
   s->omit=ok&&osmium::quad_omit_eligible(count,fields[0x104],fields[0],fields[0xc1]);
   if(s->omit){++s->vertices;return;}
  }
  else if(i>=1&&i==s->next){
   bool omit=s->omit;x=s->x;y=s->y;z=s->z;++s->next;
   if(i==3){++s->quads;if(omit)++s->omitted;else ++s->raster;s->next=0;s->far=false;s->omit=false;}
   if(omit){++s->vertices;return;}
  }
  else if(i>=0||s->next){++s->rejected;s->far=false;s->omit=false;s->next=0;}
 }
 writer2670_orig(builder,x,y,z,u,v);
}
void visibility_dispatch(void* self,void* context,void* actor,const void* arg3,const void* arg4,uint32_t flags){
 if(!visibility_dispatch_orig)return;
 if(visibility_inspector_enabled.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_acquire)&&visibility_dispatch_hook.load(std::memory_order_acquire)){
  auto id=vis_calls.fetch_add(1,std::memory_order_relaxed)+1;
  if((id&63u)==1){
   vis_samples.fetch_add(1,std::memory_order_relaxed);
   std::array<void*,2> comp{};std::array<float,3> pos{};std::array<float,6> box{};uint32_t category=0;
   if(!self||!context||!actor||!arg3||!arg4)vis_null.fetch_add(1,std::memory_order_relaxed);
   else if(!read(actor,0x230,comp)||!comp[0]||!comp[1]||!read(comp[0],0,pos)||!read(comp[1],0,box)||!read(actor,0x228,category))
    vis_read_fail.fetch_add(1,std::memory_order_relaxed);
   else{
    using namespace osmium::visibility;
    Vec p{pos[0],pos[1],pos[2]};
    Box bounds{{box[0],box[1],box[2]},{box[3],box[4],box[5]}};
    if(valid(bounds)&&finite(p)){
     vis_valid_bounds.fetch_add(1,std::memory_order_relaxed);
     if(!contains(bounds,p,1.0))vis_position_disagree.fetch_add(1,std::memory_order_relaxed);
     const auto epoch=world_epoch.load(std::memory_order_acquire);
     const bool same=world_camera.epoch==epoch&&world_camera.context==context&&world_camera.storage;
     (same?vis_camera_same:vis_camera_unknown).fetch_add(1,std::memory_order_relaxed);
     Subject subject{Kind::actor,bounds,0,0,0,false,true};
     View view{};
     if(classify(subject,view,{})==Decision::keep)vis_kept.fetch_add(1,std::memory_order_relaxed);
     auto count=vis_log_lines.load(std::memory_order_relaxed);
     if(count<32&&vis_log_lines.compare_exchange_strong(count,count+1,std::memory_order_relaxed))
      __android_log_print(ANDROID_LOG_INFO,"Osmium","visibility sample=%llu epoch=%llu category=%u pos=(%.2f,%.2f,%.2f) box=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) same_context=%d decision=keep",
       static_cast<unsigned long long>(id),static_cast<unsigned long long>(epoch),category,
       double(pos[0]),double(pos[1]),double(pos[2]),double(box[0]),double(box[1]),double(box[2]),double(box[3]),double(box[4]),double(box[5]),int(same));
    }else vis_read_fail.fetch_add(1,std::memory_order_relaxed);
   }
  }
 }
 visibility_dispatch_orig(self,context,actor,arg3,arg4,flags);
}
void actor_render_observe(void* self,void* context,void* data){
 if(!actor_render_orig)return;
 int radius=entity_radius.load(std::memory_order_relaxed);
 if(!radius){actor_render_orig(self,context,data);return;}
 ++actor_render_calls;
 ActorScope scope;
 if(radius&&actor_distance_ready.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_relaxed)&&self&&context&&data){
  ++actor_candidates;
  void* camera_object=nullptr;
  std::array<float,3> position{},packet{};std::array<unsigned char,28> packet_fields{};std::array<void*,2> components{};
  const auto epoch=world_epoch.load(std::memory_order_acquire);
  WorldCamera snapshot=world_camera;
  const auto* anchor=frame_camera;
  const bool anchored=anchor&&anchor->valid&&anchor->epoch==epoch;
  if(anchored){snapshot={nullptr,nullptr,anchor->eye,anchor->origin,epoch};++actor_frame_camera_used;}
  else{++actor_frame_camera_missing;std::unique_lock lock(world_camera_mu,std::try_to_lock);if(!lock.owns_lock()){snapshot={};++actor_camera_busy;}else if(shared_camera_ambiguous&&shared_world_camera.epoch==epoch)snapshot={};else if(snapshot.epoch!=epoch)snapshot=shared_world_camera;}
  if(snapshot.epoch!=epoch||(!anchored&&!snapshot.storage)){++actor_no_world_snapshot;}
  else if(!read(context,0xa8,camera_object)||!camera_object||!read(data,0,packet_fields)){++actor_read_fail;}
  else{
   std::memcpy(&scope.actor,packet_fields.data(),sizeof(scope.actor));std::memcpy(packet.data(),packet_fields.data()+16,sizeof(packet));
   if(!scope.actor||!read(scope.actor,0x230,components)||!components[0]||!read(components[0],0,position)){++actor_read_fail;}
   else{
   // The exact outer renderer consumes data+0x10 as model translation.
   // Direct storage identity alone excludes most world actor passes.
   // For other contexts require agreement with the captured world basis.
   unsigned basis=osmium::world_packet_basis(position,snapshot.eye,snapshot.origin,packet);
   bool same=!anchored&&camera_object==snapshot.storage;
   // +0x628 is also used by the world renderer to compute view direction.
   // Do not infer a world-coordinate origin from it alone.
   if(!same&&!osmium::independent_camera_basis(basis)){++actor_world_context_reject;++actor_packet_reject;if(basis==2)++actor_target_only_reject;if(anchored)++actor_frame_camera_disagree;}
   else{
    ++actor_world_context_match;if(!same)++actor_cross_context;
    if(basis&1)++actor_packet_camera;if(basis&2)++actor_packet_origin;if(basis&4)++actor_packet_world;
    double squared=osmium::native_actor_squared(position,snapshot.eye);
    if(squared<0)++actor_invalid_distance;
    else{
     uint64_t mm=static_cast<uint64_t>(std::sqrt(squared)*1000);
     auto old=actor_max_distance_mm.load();while(mm>old&&!actor_max_distance_mm.compare_exchange_weak(old,mm)){}
     if(osmium::exact_distance_limit(squared,radius)){
      ++actor_far_native;if(anchored)++actor_frame_camera_far;std::array<float,6> box{};
      double bound=-1;
      if(actor_bounds_proof.load(std::memory_order_relaxed)&&components[1]&&read(components[1],0,box))bound=osmium::bounded_actor_squared(box,position,snapshot.eye);
      if(bound<0)++actor_bounds_rejected;
      else{++actor_bounds_checked;if(osmium::exact_distance_limit(bound,radius)){++actor_distance_verified;scope.cull=true;scope.epoch=epoch;scope.radius=radius;}else ++actor_bounds_near;}
     }else ++actor_near;
    }
   }
   }
  }
 }
 auto* previous=actor_scope;struct Restore{ActorScope* prev;~Restore(){actor_scope=prev;}} restore{previous};actor_scope=&scope;
 actor_render_orig(self,context,data);
 if(scope.cull&&!scope.pass_seen)++actor_far_no_pass;
}
// The outer renderer updates actor state. Preserve it and omit only its
// exact per-actor pass dispatch. Do not omit special passes 5 and 6.
// The actor dispatch has two independent native pass families. Both
// receive the actual Actor* in x4, and pass kind via x2. Preserve all
// special passes and mismatched object identities.
bool skip_actor_pass(void* pass,void* actor,uintptr_t pc,bool alternate){
 auto* s=actor_scope;
 if(!s||!client_world.load(std::memory_order_relaxed)||!entity_radius.load(std::memory_order_relaxed))return false;
 ++actor_submit_calls;if(alternate)++actor_alt_calls;
 if(!s->cull)return false;
 if(s->epoch!=world_epoch.load(std::memory_order_acquire)||s->radius!=entity_radius.load(std::memory_order_relaxed)){++actor_stale_scope;return false;}
 s->pass_seen=true;++actor_far_pass_calls;
 if(!actor||actor!=s->actor){++actor_far_identity_reject;return false;}
 constexpr uintptr_t normal[]={0x983d0c0,0x983d0ec,0x983d118,0x983d144,0x983d170};
 constexpr uintptr_t other[]={0x983c794,0x983c7c0,0x983c7ec,0x983c818,0x983c844};
 bool exact=false;
 if(actor_is_player&&pass&&pc>=client_base){
  auto offset=pc-client_base;for(unsigned k=0;k<5;++k)if(offset==(alternate?other[k]:normal[k])){exact=true;break;}
 }
 if(!exact){++actor_submit_other;++actor_far_site_reject;return false;}
 // Each of the ten exact callsites stores its constant kind into the
 // same stack slot immediately before BL; proved at install. No syscall
 // needed to rediscover that value on each pass.
 ++actor_pass_reads_avoided;
 if(!s->type_checked){
  s->type_checked=true;
  // No guessed mapping of the observed runtime type 886. Classify by a
  // separately proven native player predicate and actor category mask.
  // Never omit on a failed read or without the predicate.
  uint32_t categories=0;
  if(!actor_is_player||!read(actor,0x228,categories))++actor_category_read_failed;
  else if(actor_is_player(actor)){++actor_player_protected;}
  else if(osmium::distance_mob_category(categories)){
   s->allowed=true;++actor_category_accepted;
  }else ++actor_category_rejected;
  if(!s->allowed)++actor_type_reject;
 }
 if(!s->allowed)return false;
 ++actor_skips;if(alternate)++actor_alt_skips;// No claim of a specific mob type from a category decision.
 return true;
}
__attribute__((noinline)) void actor_submit(void* a,void* b,void* pass,void* d,void* actor){
 if(!actor_submit_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(!skip_actor_pass(pass,actor,pc,false))actor_submit_orig(a,b,pass,d,actor);
}
__attribute__((noinline)) void actor_submit_alt(void* a,void* b,void* pass,void* d,void* actor){
 if(!actor_submit_alt_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(!skip_actor_pass(pass,actor,pc,true))actor_submit_alt_orig(a,b,pass,d,actor);
}

void scale_apply(void* options){
 ++scale_apply_calls;auto prev=scale_scope;auto* p=scale_option;scale_scope=1;scale_option=nullptr;
 scale_apply_orig(options);scale_option=p;scale_scope=prev;
}
void scale_notify(void* callback,void* option){
 ++scale_notify_calls;auto prev=scale_scope;auto* p=scale_option;scale_scope=2;scale_option=option;
 scale_notify_orig(callback,option);scale_option=p;scale_scope=prev;
}
// Inspect the actual discrete native option list. Do not write native objects or alter callbacks' bookkeeping.
bool allowed_scale(void* option,int requested){
 uintptr_t table=0;void* meta=nullptr;void* redirect=nullptr;unsigned id=0;
 if(!option||!read(option,0,table)||table!=client_base+0x13cb1230||!read(option,8,meta)||!meta||!read(meta,0x1a0,redirect)||redirect)return false;
 // The integer identifier is not needed for the exact caller at initial
 // application; the live callback is dedicated to option 578.
 unsigned char discrete=0;uintptr_t begin=0,end=0;
 if(!read(option,0x20,discrete)||discrete!=1||!read(option,0x28,begin)||!read(option,0x30,end)||!begin||end<begin||(end-begin)%4||end-begin>128)return false;
 for(uintptr_t off=0;off<end-begin;off+=4){int value=0;if(!read(reinterpret_cast<void*>(begin),off,value))return false;if(value==requested)return true;}
 (void)id;return false;
}
__attribute__((noinline)) int scale_get(void* option){
 int value=scale_get_orig(option);
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 bool exact=(scale_scope==1&&pc==client_base+0xa6dcac0)||(scale_scope==2&&option==scale_option&&pc==client_base+0xa6fe7f4);
 if(!exact)return value;
 ++scale_reads;scale_native=value;int want=scale_request.load(std::memory_order_relaxed);
 if(!want){scale_effective=value;scale_seen_generation=scale_generation.load();return value;}
 ++scale_requested_reads;scale_seen_generation=scale_generation.load();
 bool permitted=allowed_scale(option,want);
 int result=osmium::client_scale(value,want,permitted);
 if(result!=value)++scale_routes;else if(!permitted)++scale_unsupported;
 scale_effective=result;return result;
}
void particle_legacy(void* actor,void* context){
 if(!particle_legacy_orig)return;
 int level=particle_level.load(std::memory_order_relaxed);
 if(!level||!(particle_hooks.load()&1u)){particle_legacy_orig(actor,context);return;}
 void* b=nullptr;if(!context||!actor||!read(context,8,b)||!b){particle_legacy_orig(actor,context);return;}
 ++legacy_scopes;
 ParticleScope scope{b,reinterpret_cast<uintptr_t>(actor),0,0,false,0,0,0,level};
 ParticleGuard guard(scope);ParticleCountGuard count;particle_legacy_orig(actor,context);
 if(scope.expected)++particle_sequence_reject;
}
void particle_modern(void* a,void* context,void* d,void* e,void* g){
 if(!particle_modern_orig)return;
 int level=particle_level.load(std::memory_order_relaxed);
 if(!level||!(particle_hooks.load()&2u)){particle_modern_orig(a,context,d,e,g);return;}
 void* b=nullptr;if(!context||!read(context,0xb0,b)||!b){particle_modern_orig(a,context,d,e,g);return;}
 ++modern_scopes;
 // Modern batches may contain many particles: record exact writer groups, but
 // do not thin them using a per-batch identity.
 ParticleScope scope{b,0,1,0,false,0,0,0,0};
 ParticleGuard guard(scope);ParticleCountGuard count;particle_modern_orig(a,context,d,e,g);
 if(scope.expected)++particle_sequence_reject;
}
__attribute__((noinline)) void particle_writer(void* b,float x,float y,float z,float u,float v){
 if(!particle_writer_orig)return;
 if(!particle_active_scopes.load(std::memory_order_relaxed)){particle_writer_orig(b,x,y,z,u,v);return;}
 auto* s=particle_scope;
 if(!s||b!=s->builder){particle_writer_orig(b,x,y,z,u,v);return;}
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 int call=-1;for(int i=0;i<4;++i)if(pc==particle_pc[s->group*4+i]){call=i;break;}
 if(call<0){if(s->expected){++particle_sequence_reject;s->expected=0;s->collapse=false;}++particle_unknown;particle_writer_orig(b,x,y,z,u,v);return;}
 if(call==0){
 if(s->expected)++particle_sequence_reject;
 s->expected=1;s->x=x;s->y=y;s->z=z;
 s->collapse=s->group==0&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&osmium::particle_reduce(s->identity,s->level);
 }else if(call!=s->expected){++particle_sequence_reject;s->expected=0;s->collapse=false;}
 else {++s->expected;if(s->collapse){x=s->x;y=s->y;z=s->z;}if(call==3){++particle_groups;if(s->collapse)++particle_collapsed;s->expected=0;s->collapse=false;}}
 particle_writer_orig(b,x,y,z,u,v);
}
bool culler_state(void* self,uint8_t& mode,uintptr_t& table){
 std::array<unsigned char,17> fields{};void* object=nullptr;
 if(!self||!read(self,0x988,fields))return false;
 std::memcpy(&object,fields.data(),sizeof(object));mode=fields[16];
 return object&&read(object,0,table);
}
template<unsigned I>void select_culler(void* self,uint8_t mode){
    auto original=origSelect[I];if(!original)return;
    if(!nativeOptionActive.load(std::memory_order_relaxed)){original(self,mode);if(mode==3&&caveHook.load()){uint8_t actual=255;uintptr_t table=0;if(culler_state(self,actual,table)&&actual==3&&table==manhattanTable)++culler_native_returns;}return;}
    ++roleCalls[I];
    cullerCalls++;if(mode<cullerModes.size())cullerModes[mode]++;
    lastNativeMode=mode;
    bool requested=caveRequest.load(std::memory_order_relaxed);
    if(requested)cullerRequestedCalls++;
    auto effective=culler_mode(mode,requested,caveHook.load(std::memory_order_relaxed)&&!cullerQuarantine.load(std::memory_order_relaxed)&&self);
    if(requested&&mode==1)cullerAlready++;
    if(requested&&mode!=1&&effective==mode)cullerPreserved++;
    if(effective!=mode){cullerRouted++;roleRoutes[I]++;}
    lastRequestedMode=effective;
    original(self,effective);
    uint8_t actual=255;uintptr_t table=0;
    if(culler_state(self,actual,table)){
        lastActualMode=actual;
        if(actual==1&&table==perspectiveTable){cullerPerspectiveVerified++;if(effective!=mode){cullerRoutedVerified++;roleVerified[I]++;}else if(requested&&mode==1)cullerAlreadyVerified++;}
        // Native engine may refuse a change while a task runs or honor
        // its own override. Do not force a second change.
        if(effective!=mode&&actual==effective&&table!=perspectiveTable){
            cullerResultRejected++;cullerQuarantine=true;
        }else if(effective!=mode&&actual!=effective)cullerResultRejected++;
    }else if(effective!=mode)cullerResultRejected++;
}

struct Range {uintptr_t a=0;size_t n=0;};
bool contains(Range r,uintptr_t a,size_t n){return a>=r.a&&a-r.a<=r.n&&n<=r.n-(a-r.a);}
struct Image{
    uintptr_t base=0;std::vector<Range> ro,exec,readable;Range relro{};
    bool executable(uintptr_t a,size_t n=4)const{for(auto r:exec)if(contains(r,a,n))return true;return false;}
};
int inspect(dl_phdr_info* i,size_t,void* out){
    if(!i->dlpi_name)return 0;std::string_view name(i->dlpi_name);auto slash=name.find_last_of('/');
    if(name.substr(slash==std::string_view::npos?0:slash+1)!="libminecraftpe.so")return 0;
    auto& im=*static_cast<Image*>(out);im.base=i->dlpi_addr;
    for(unsigned k=0;k<i->dlpi_phnum;++k){
        const auto& p=i->dlpi_phdr[k];Range r{im.base+p.p_vaddr,size_t(p.p_filesz)};
        if(p.p_type==PT_GNU_RELRO)im.relro={r.a,size_t(p.p_memsz)};
        if(p.p_type!=PT_LOAD||!(p.p_flags&PF_R)||!r.n||r.n>512ull*1024*1024)continue;
        im.readable.push_back({r.a,size_t(p.p_memsz)});
        if(!(p.p_flags&PF_W))im.ro.push_back(r);
        if(p.p_flags&PF_X)im.exec.push_back(r);
    }
    bool ok=false;for(auto r:im.readable)if(contains(r,im.relro.a,im.relro.n))ok=true;
    if(!ok||im.relro.n>128ull*1024*1024||im.relro.a%8)im.relro={};
    return 1;
}
uintptr_t unique_string(const Image& im,const char* text,unsigned& count){
    uintptr_t result=0;size_t len=std::strlen(text)+1;
    for(auto r:im.ro){
        auto* p=reinterpret_cast<const char*>(r.a);size_t n=r.n;
        while(n>=len){
            auto* q=static_cast<const char*>(std::memchr(p,text[0],n-len+1));if(!q)break;
            if(!std::memcmp(q,text,len)){result=reinterpret_cast<uintptr_t>(q);if(++count>1)return 0;}
            size_t step=size_t(q-p)+1;p+=step;n-=step;
        }
    }
    return count==1?result:0;
}
uintptr_t word(Range r,size_t i){uintptr_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(r.a+i),8);return v;}

// Resolve primary vtable address points from unique live RTTI names.
uintptr_t primary_table(const Image& im,const char* name){
    unsigned count=0;auto n=unique_string(im,name,count);if(!n||im.relro.n<24)return 0;
    uintptr_t type=0,table=0;unsigned types=0,tables=0;
    for(size_t k=8;k+8<=im.relro.n;k+=8)if(word(im.relro,k)==n&&word(im.relro,k-8)){type=im.relro.a+k-8;++types;}
    if(types!=1)return 0;
    for(size_t k=8;k+16<=im.relro.n;k+=8)if(word(im.relro,k)==type&&word(im.relro,k-8)==0&&im.executable(word(im.relro,k+8))){
        table=im.relro.a+k+8;++tables;
    }
    return tables==1?table:0;
}
uint32_t instruction(uintptr_t addr){uint32_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(addr),4);return v;}
template<size_t N>bool exact_words(const Image& im,uintptr_t a,const std::array<uint32_t,N>& words){
    if(!im.executable(a,N*4))return false;
    for(size_t i=0;i<N;++i)if(instruction(a+4*i)!=words[i])return false;
    return true;
}
std::array<uintptr_t,2> resolve_culler(const Image& im){
    // Archived 26.60-series ELF selector prologue at 0xb7b843c.
    // Match the whole structural contract in the *current* image, not an RVA.
    constexpr std::array<uint32_t,8> selector={0xd101c3ff,0xa9037bfd,0xf90023f7,0xa90557f6,0xa9064ff4,0x9100c3fd,0xd53bd057,0xaa0003f3};
    constexpr std::array<uint32_t,22> factory={0xd101c3ff,0xa9027bfd,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910083fd,0xd53bd05a,0x12001c28,0xaa0403f6,0xf9401749,0xaa0303f5,0xaa0203f8,0xaa0003f3,0x7100091f,0xf81f83a9,0x5400038c,0x34000688,0x7100051f,0x54000d00,0x7100091f,0x54000c01};
    perspectiveTable=primary_table(im,"35LevelCullerDistanceFieldPerspective");
    manhattanTable=primary_table(im,"20LevelCullerManhattan");
    if(!perspectiveTable||!manhattanTable||perspectiveTable==manhattanTable)return {};
    std::array<uintptr_t,2> resolved{},factories{};std::array<unsigned,2> roles{};unsigned matches=0,proven=0;
    for(auto x:im.exec){
        if(x.n<32)continue;
        for(size_t off=0;off+32<=x.n;off+=4){
            auto a=x.a+off;
            if(instruction(a)!=selector[0]||!exact_words(im,a,selector))continue;
            ++matches;
            if(!im.executable(a,0x1bc))continue;
            // Mode comparison, original factory ABI, and coordinator stored mode.
            if(instruction(a+0xd4)!=0x39664268||instruction(a+0xd8)!=0x6b34011f||
               instruction(a+0x118)!=0x91140104||instruction(a+0x11c)!=0x2a1403e1||
               instruction(a+0x120)!=0xaa1603e2||instruction(a+0x124)!=0xaa1503e3||
               instruction(a+0x1a4)!=0x39264274)continue;
            auto f=branch_target(a+0x128,instruction(a+0x128));
            if(!f||!exact_words(im,f,factory)||!im.executable(f,0x588))continue;
            // Exact switch for 3,4,5 and vtable stores for cases 1 and 3.
            if(instruction(f+0xb0)!=0x71000d1f||instruction(f+0xb4)!=0x540006a0||
               instruction(f+0x580+4)!=0xf90002e8)continue;
            auto v1=address_pair(f+0x57c,instruction(f+0x57c),instruction(f+0x580));
            auto v3=address_pair(f+0x2cc,instruction(f+0x2cc),instruction(f+0x2d0));
            if(v1!=perspectiveTable||v3!=manhattanTable)continue;
            ++proven;
            const auto role=selector_role(instruction(a+0x7c),instruction(a+0x110));
            if(role<0||instruction(a+0x138)!=0x3d826260||instruction(a+0x1a8)!=0xaa1303e0||!im.executable(branch_target(a+0x1ac,instruction(a+0x1ac)))||instruction(a+0x1b4)!=0x52800028||instruction(a+0x1b8)!=0x39264668)continue;
            resolved[role]=a;factories[role]=f;++roles[role];
        }
    }
    selectorMatches=matches;factoryProof=proven;
    unsigned mask=(roles[0]==1?1u:0u)|(roles[1]==1?2u:0u);cullerRoleProof=mask;
    // Require both known variants, exactly one of each, sharing a factory.
    // Reject unknown or duplicate candidates rather than guessing.
    if(proven!=2||mask!=3||factories[0]!=factories[1]||resolved[0]==resolved[1])return {};
    return resolved;
}

osmium::client26::HookRegistry<> client26_registry;
template<class F>bool attach(Hook h,uintptr_t addr,F detour,F& orig){
    bool found=h&&addr&&detour;int rc=-1;
    if(orig){
        __android_log_print(ANDROID_LOG_WARN,"Osmium","native attach refused target=%p: original slot already populated",reinterpret_cast<void*>(addr));
        return false;
    }
    if(!found){
        __android_log_print(ANDROID_LOG_WARN,"Osmium","native target=%p resolved=0 hooked=0",reinterpret_cast<void*>(addr));
        return false;
    }
    auto reservation=client26_registry.reserve(addr);
    if(reservation!=osmium::client26::Reservation::accepted){
        __android_log_print(ANDROID_LOG_WARN,"Osmium","native target=%p resolved=1 hooked=0 registry=%u",reinterpret_cast<void*>(addr),unsigned(reservation));
        return false;
    }
    rc=h(reinterpret_cast<void*>(addr),reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),PL_HOOK_PRIORITY_NORMAL);
    bool ok=rc==0&&orig;
    client26_registry.finish(addr,ok);
    __android_log_print(ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","native target=%p resolved=%d hooked=%d rc=%d original=%p",reinterpret_cast<void*>(addr),int(found),int(ok),rc,reinterpret_cast<void*>(orig));
    return ok;
}

bool masked_at(const Image& im,uintptr_t at,std::string_view signature){
 std::size_t n=0;for(char ch:signature)if(ch==' ')++n;++n;
 if(!im.executable(at,n))return false;
 auto digit=[](char x)->int{return x>='0'&&x<='9'?x-'0':x>='A'&&x<='F'?x-'A'+10:-1;};
 size_t i=0,j=0;while(i<signature.size()){
 auto end=signature.find(' ',i);if(end==std::string_view::npos)end=signature.size();
 auto token=signature.substr(i,end-i);
 if(token!="?"){if(token.size()!=2)return false;int a=digit(token[0]),b=digit(token[1]);if(a<0||b<0)return false;unsigned char value=0;std::memcpy(&value,reinterpret_cast<const void*>(at+j),1);if(value!=unsigned((a<<4)|b))return false;}
 ++j;i=end+1;
 }return true;
}
bool particle_edge(const Image& im,uintptr_t a,uintptr_t target){
 return im.executable(a)&&branch_target(a,instruction(a))==target;
}
void install_particles(Hook h,const Image& im){
 auto w=im.base+0xac2b23c,l=im.base+0xb0c32e4,m=im.base+0xb05d2dc,lg=im.base+0xb0c3b24,mg=im.base+0xb05e504;
 // Exact ELF identity checked by caller. Match complete reference patterns,
 // validate each route independently and record the failing stage.
 unsigned pm=0;
 if(masked_at(im,w,"? 10 2E 1E ? 03 22 1E ? 10 2E 1E ? 20 25 1E ? ? ? ? ? 20 25 1E ? ? ? ? ? ? ? 39 ? ? ? BD ? ? ? ? ? ? ? 39 ? ? ? BD ? ? ? ? ? ? ? ? ? E4 00 2F ? 20 20 1E ? CC 26 1E ? 20 25 1E ? ? ? ? ? E4 00 2F ? 20 20 1E ? CC 23 1E ? ? ? 39 ? ? ? BD ? ? ? ? ? ? ? 52 ? ? ? 39 ? ? ? 39 ? ? ? BD ? ? ? ?"))pm|=1;
 if(masked_at(im,l,"? ? ? D1 ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? 2D ? ? ? BD ? ? ? 2D ? ? ? BD ? ? ? BD ? ? ? F9 ? 38 25 1E ? 38 23 1E ? 38 22 1E ? 08 2F 1E ? 08 2F 1E ? 08 2F 1E ? 28 24 1E ? 28 20 1E ? 28 21 1E ? ? ? 2D ? 38 22 1E ? 38 23 1E"))pm|=2;
 if(masked_at(im,m,"? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 ? D0 3B D5 ? 03 00 AA ? 03 04 AA ? ? ? F9 ? 03 03 AA ? 03 02 AA ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 ? 03 08 AA ? ? ? ? ? ? ? AD ? ? ? 91 ? ? ? AD ? ? ? AD ? ? ? 91 ? ? ? AD ? ? ? ? ? ? ? AD ? ? 00 2F ? ? 01 0F ? ? 80 52 ? ? ? F9"))pm|=4;
 if(masked_at(im,lg,"? 41 20 1E ? ? ? BD ? ? ? 2D ? 29 37 1E ? 29 2F 1E ? 29 34 1E ? 03 14 AA ? ? ? ? ? ? ? 2D ? ? ? BD ? ? ? 2D ? 29 22 1E ? 29 20 1E ? 29 21 1E ? 03 14 AA ? ? ? ? ? ? ? 2D ? 29 2E 1E ? ? ? 2D ? 29 20 1E ? 29 22 1E ? 03 14 AA ? ? ? ? ? ? ? BD ? ? ? BD ? 29 29 1E ? ? ? BD ? 29 28 1E ? 29 22 1E ? 03 14 AA ? ? ? ?"))pm|=8;
 if(masked_at(im,mg,"? ? ? BD ? ? ? BD ? ? ? BD ? 29 2E 1E ? 29 28 1E ? 29 2A 1E ? 41 20 1E ? 41 20 1E ? 03 18 AA ? 41 20 1E ? ? ? ? ? ? ? BD ? ? ? BD ? ? ? BD ? ? ? BD ? 29 20 1E ? 29 21 1E ? 29 22 1E ? 41 20 1E ? 41 20 1E ? 03 18 AA ? ? ? ? ? ? ? BD ? ? ? BD ? ? ? BD ? 29 20 1E ? 29 21 1E ? 29 22 1E ? 41 20 1E ? 41 20 1E ? 03 18 AA ? ? ? ? ? ? ? BD ? ? ? BD ? ? ? BD ? 29 20 1E ? 29 21 1E ? 29 22 1E ? 41 20 1E ? 41 20 1E ? 03 18 AA ? ? ? ?"))pm|=16;
 particle_pattern_mask=pm;
 if(!(pm&1))return;
 constexpr unsigned lo[]={28,60,88,120},mo[]={40,88,128,168};
 unsigned edges=0,proof=0;
 for(unsigned i=0;i<4;++i){if(particle_edge(im,lg+lo[i],w)){edges|=1u<<i;particle_pc[i]=lg+lo[i]+4;++proof;}if(particle_edge(im,mg+mo[i],w)){edges|=1u<<(i+4);particle_pc[i+4]=mg+mo[i]+4;++proof;}}
 particle_edge_mask=edges;particle_proof=proof;
 bool legacy=(pm&11)==11&&(edges&15)==15&&lg-l==0x840;
 bool modern=(pm&21)==21&&(edges&240)==240&&mg-m==0x1228;
 if(!legacy&&!modern)return;
 unsigned mask=0;
 if(attach(h,w,particle_writer,particle_writer_orig)){mask|=4;
 if(legacy&&attach(h,l,particle_legacy,particle_legacy_orig))mask|=1;
 if(modern&&attach(h,m,particle_modern,particle_modern_orig))mask|=2;
 }
 particle_hooks=mask;
}
void install_distance_2670(Hook h,const Image& im){
 const uintptr_t a=im.base+0xa604838,w=im.base+0xa1c84c4;
 constexpr uint32_t prefix[]={0xd10503ff,0x6d0b3bef,0x6d0c33ed,0x6d0d2beb,0x6d0e23e9,0xa90f7bfd,0xa91067fc,0xa9115ff8,0xa91257f6,0xa9134ff4,0x9103c3fd,0xd53bd057};
 constexpr uint32_t body[]={0x2d5c8400,0xbd40ec04,0x2d5e0803,0xbd40f805,0xbd40302f,0xf9400828,0x1e253884,0x1e233800,0x1e223821,0x1e2f0884,0x1e2f0800,0x1e2f0821,0x1e2428a4,0x1e202860,0x1e212841,0x2d400d02,0x1e223809,0x1e23382a,0xbd400900,0x529999a8,0x1e20388c,0x72a7b988,0x1e270102,0x1e290920,0x1e2a0941,0x1e212800,0x1e2c0981,0x1e212808,0xbd407800,0xbd402021,0x1e20084b,0x1e212110,0x540042e4};
 if(!im.executable(a,0x950)||!im.executable(w))return;
 unsigned mask=0;
 if(!std::memcmp(reinterpret_cast<const void*>(a),prefix,sizeof(prefix)))mask|=1;
 if(!std::memcmp(reinterpret_cast<const void*>(a+0x38),body,sizeof(body)))mask|=2;
 if(instruction(im.base+0xa60514c)==0xf94016e8&&instruction(im.base+0xa605184)==0xd65f03c0)mask|=4;
 particle_pattern_mask=mask;
 unsigned edges=0;constexpr uintptr_t sites[]={0xa605084,0xa6050a0,0xa6050c0,0xa6050e0};
 for(unsigned i=0;i<4;++i)if(particle_edge(im,im.base+sites[i],w))edges|=1u<<i;
 particle_edge_mask=edges;particle_proof=__builtin_popcount(edges);
 if(mask!=7||edges!=15)return;
 if(attach(h,a,distance_legacy,distance_orig)){distance_hook=true;particle_hooks=1;}
}
template<size_t N>bool words_at(const Image& im,uintptr_t a,const uint32_t (&words)[N]){
 return im.executable(a,sizeof(words))&&!std::memcmp(reinterpret_cast<const void*>(a),words,sizeof(words));
}
void install_chunk2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t selector[]={0xd101c3ff,0xa9037bfd,0xf90023f7,0xa90557f6,0xa9064ff4,0x9100c3fd,0xd53bd057,0xaa0003f3};
 constexpr uint32_t factory[]={0xd101c3ff,0xa9027bfd,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910083fd,0xd53bd05a,0x12001c28,0xaa0403f6,0xf9401749,0xaa0303f5,0xaa0203f8,0xaa0003f3,0x7100091f,0xf81f83a9,0x5400038c,0x34000688,0x7100051f,0x54000d00,0x7100091f,0x54000c01};
 const auto a=at(0xad596c0),b=at(0xad79040),factory_at=at(0xad59934);
 if(!words_at(im,a,selector)||!words_at(im,b,selector)||!words_at(im,factory_at,factory))return;
 if(!im.executable(a,0x1c0)||!im.executable(b,0x1c0)||!im.executable(factory_at,0x588))return;
 if(instruction(a+0x7c)!=0x39407114||instruction(b+0x7c)!=0x39407514||instruction(a+0x110)!=0xf944c268||instruction(b+0x110)!=0xf946e268)return;
 for(auto x:{a,b}){
  if(instruction(x+0xd4)!=0x39666268||instruction(x+0xd8)!=0x6b34011f||instruction(x+0x118)!=0x911a8104||instruction(x+0x11c)!=0x2a1403e1||instruction(x+0x120)!=0xaa1603e2||instruction(x+0x124)!=0xaa1503e3||!particle_edge(im,x+0x128,factory_at)||instruction(x+0x13c)!=0x3d800100||instruction(x+0x1a8)!=0x39266274||instruction(x+0x1bc)!=0x39266668)return;
 }
 if(instruction(factory_at+0xb0)!=0x71000d1f||instruction(factory_at+0xb4)!=0x540006a0||instruction(factory_at+0x584)!=0xf90002e8)return;
 auto v1=address_pair(factory_at+0x57c,instruction(factory_at+0x57c),instruction(factory_at+0x580));
 auto v3=address_pair(factory_at+0x2cc,instruction(factory_at+0x2cc),instruction(factory_at+0x2d0));
 if(v1!=at(0x13be5988)||v3!=at(0x13be5a30)||!contains(im.relro,v1,0x58)||!contains(im.relro,v3,0x58))return;
 // Factory modes and vtable stores match the preceding native selector
 // contract; check relocated function pointers rather than requiring RTTI.
 for(auto table:{v1,v3}){for(unsigned k=0;k<3;++k){uintptr_t slot=0;if(!read(reinterpret_cast<void*>(table),8*k,slot)||!im.executable(slot))return;}}
 perspectiveTable=v1;manhattanTable=v3;selectorMatches=2;factoryProof=2;cullerRoleProof=3;
 unsigned mask=0;if(attach(h,a,select_culler<0>,origSelect[0]))mask|=1;if(attach(h,b,select_culler<1>,origSelect[1]))mask|=2;
 cullerHookMask=mask;caveHook=mask==3;nativeOptionActive=caveHook.load()&&caveRequest.load();
}
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
template<class F>bool install_resource_audit_target(Hook h,const char* name,F replacement,F& original){
 if(!h||!name||!raster_library)return false;
 auto target=dlsym(raster_library,name);
 auto egl_target=reinterpret_cast<void*>(eglGetProcAddress(name));
 bool proof=target&&target==egl_target;
 __android_log_print(proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","resource audit %s address=%p resolved=%d",name,target,int(proof));
 if(!proof)return false;
 const bool installed=attach(h,reinterpret_cast<uintptr_t>(target),replacement,original);
 __android_log_print(installed?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","resource audit %s applied=%d",name,int(installed));
 return installed;
}
void install_resource_audit(Hook h){
 unsigned mask=0;
 if(install_resource_audit_target(h,"glTexImage2D",tex_image_audit,tex_image_original))mask|=1;
 if(install_resource_audit_target(h,"glTexSubImage2D",tex_sub_audit,tex_sub_original))mask|=2;
 if(install_resource_audit_target(h,"glDeleteTextures",tex_delete_audit,tex_delete_original))mask|=4;
 if(install_resource_audit_target(h,"glFramebufferTexture2D",tex_attach_audit,tex_attach_original))mask|=8;
 if(install_resource_audit_target(h,"glUseProgram",program_use_audit,program_use_original))mask|=16;
 resource_audit_mask.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","resource audit mask=%u observation_only=1",mask);
}
void install_fbo_audit(Hook h,const Image& im){
 // All direct B/BL references to these PLT entries were enumerated in the
 // exact supplied ELF. This is bounded evidence, not a proof of every
 // runtime route (indirect calls and other mods remain possible).
 const auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t bind_plt[]={0xf00045d0,0xf9420e11,0x91106210,0xd61f0220};
 constexpr uint32_t del_plt[]={0xf00045d0,0xf942a611,0x91152210,0xd61f0220};
 constexpr uintptr_t binds[]={0x135ca914,0x135cab44,0x135cac20,0x135cb1ec,0x135cb428,0x135cb6f0,0x135cbccc,0x135cc3a4,0x135cc3b0,0x135cc428,0x135cc458,0x135ce388,0x135cf520,0x135cf52c,0x135cf538,0x135cf588,0x135d05f8,0x135d16c4,0x135d2a70,0x135d3084,0x135d3134,0x135d3248,0x135d32e8};
 constexpr uintptr_t deletes[]={0x135c66bc,0x135cb290,0x135d1728,0x135d2078,0x135d3008,0x135d32f4};
 bool static_ok=words_at(im,at(0x137b4690),bind_plt)&&words_at(im,at(0x137b48f0),del_plt);
 unsigned matched=0;
 for(auto pc:binds)if(particle_edge(im,at(pc),at(0x137b4690)))++matched;
 for(auto pc:deletes)if(particle_edge(im,at(pc),at(0x137b48f0)))++matched;
 static_ok=static_ok&&matched==29;
 fbo_static_proof.store(static_ok,std::memory_order_release);
 __android_log_print(static_ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","FBO ELF direct routes validated=%u/29 PLT=%d",matched,int(static_ok));
 if(!h||!raster_library||raster_lifecycle_hooks.load(std::memory_order_acquire)!=7)return;
 auto bind=dlsym(raster_library,"glBindFramebuffer");
 auto del=dlsym(raster_library,"glDeleteFramebuffers");
 bool proof=bind&&del&&bind!=del&&reinterpret_cast<void*>(eglGetProcAddress("glBindFramebuffer"))==bind&&reinterpret_cast<void*>(eglGetProcAddress("glDeleteFramebuffers"))==del;
 __android_log_print(proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","fbo audit resolved bind=%p delete=%p proof=%d",bind,del,int(proof));
 if(!proof)return;
 unsigned mask=0;
 if(attach(h,reinterpret_cast<uintptr_t>(bind),fbo_bind_audit,fbo_bind_original))mask|=1;
 if(attach(h,reinterpret_cast<uintptr_t>(del),fbo_delete_audit,fbo_delete_original))mask|=2;
 fbo_audit_mask.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","fbo audit installed mask=%u authoritative=0",mask);
}
#endif
void install_raster_lifecycle(Hook h){
 if(!h)return;
 raster_egl_library=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 if(!raster_egl_library)return;
 auto make=dlsym(raster_egl_library,"eglMakeCurrent"),release=dlsym(raster_egl_library,"eglReleaseThread"),terminate=dlsym(raster_egl_library,"eglTerminate");
 auto matches=[](const char* n,void* p){return p&&reinterpret_cast<void*>(eglGetProcAddress(n))==p;};
 bool proof=matches("eglMakeCurrent",make)&&matches("eglReleaseThread",release)&&matches("eglTerminate",terminate)&&make!=release&&make!=terminate&&release!=terminate;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","raster context lifecycle proof=%d make=%p release=%p terminate=%p",int(proof),make,release,terminate);
 if(!proof){dlclose(raster_egl_library);raster_egl_library=nullptr;return;}
 unsigned mask=0;
 if(attach(h,reinterpret_cast<uintptr_t>(make),raster_make,raster_make_original))mask|=1;
 if(attach(h,reinterpret_cast<uintptr_t>(release),raster_release,raster_release_original))mask|=2;
 if(attach(h,reinterpret_cast<uintptr_t>(terminate),raster_terminate,raster_terminate_original))mask|=4;
 raster_lifecycle_hooks.store(mask,std::memory_order_release);
}
bool install_raster2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 // Exact imported PLT entries and direct call sites from the uploaded ELF.
 constexpr uint32_t vp[]={0xf00045d0,0xf9424211,0x91120210,0xd61f0220};
 constexpr uint32_t sc[]={0xf00045d0,0xf9429a11,0x9114c210,0xd61f0220};
 constexpr uint32_t vp_full[]={0x2a1f03e0,0x2a1f03e1,0x2a1503e2,0x2a1603e3,0x94078737};
 constexpr uint32_t vp_pass[]={0x4b0a0121,0x12003d00,0x940798dc};
 constexpr uint32_t sc_a[]={0xb942b7e8,0x4b090108,0x4b030101,0x9407a02e};
 constexpr uint32_t sc_b[]={0x12003d00,0xf94147e8,0x12003d02,0x9407a019};
 constexpr uint32_t sc_c[]={0xb942b7e9,0x0b080068,0x4b080121,0x940798c2};
 bool proof=words_at(im,at(0x137b4760),vp)&&words_at(im,at(0x137b48c0),sc)&&words_at(im,at(0x135d2a74),vp_full)&&words_at(im,at(0x135ce3e8),vp_pass)&&words_at(im,at(0x135cc7fc),sc_a)&&words_at(im,at(0x135cc850),sc_b)&&words_at(im,at(0x135ce5ac),sc_c);
 for(auto site:{0x135ce3f0u,0x135d2a84u})proof=proof&&particle_edge(im,at(site),at(0x137b4760));
 for(auto site:{0x135cc808u,0x135cc85cu,0x135ce5b8u})proof=proof&&particle_edge(im,at(site),at(0x137b48c0));
 __android_log_print(proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","surface raster caller proof=%d",int(proof));
 if(!proof||!h)return false;
 raster_library=dlopen("libGLESv2.so",RTLD_NOW|RTLD_LOCAL);
 auto v=raster_library?dlsym(raster_library,"glViewport"):nullptr;
 auto s=raster_library?dlsym(raster_library,"glScissor"):nullptr;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","glViewport resolved=%d target=%p glScissor resolved=%d target=%p",int(v!=nullptr),v,int(s!=nullptr),s);
 if(!v||!s||v==s)return false;
 unsigned mask=0;
 if(attach(h,reinterpret_cast<uintptr_t>(v),viewport_detour,viewport_original))mask|=1;
 if(attach(h,reinterpret_cast<uintptr_t>(s),scissor_detour,scissor_original))mask|=2;
 raster_hooks.store(mask,std::memory_order_release);
 if(mask==3){install_raster_lifecycle(h);
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
  install_fbo_audit(h,im);
  install_resource_audit(h);
#endif
 }
 return mask==3;
}
void install_live_surface2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t create_call[]={0xf9401260,0xf9400a61,0xaa1503e2,0xaa1f03e3,0x9409795f,0xf9001660};
 constexpr uint32_t recreate_call[]={0xf9401260,0xf9400a61,0xaa1603e2,0xaa1f03e3,0x94097291,0xf9001660};
 constexpr uint32_t create_plt[]={0x900043f0,0xf947e611,0x913f2210,0xd61f0220};
 constexpr uint32_t destroy_plt[]={0x900043f0,0xf947f211,0x913f8210,0xd61f0220};
 bool proof=words_at(im,at(0x135d3864),create_call)&&words_at(im,at(0x13831df0),create_plt)&&words_at(im,at(0x13831e20),destroy_plt)&&particle_edge(im,at(0x135d3874),at(0x13831df0))&&words_at(im,at(0x135d539c),recreate_call)&&particle_edge(im,at(0x135d53ac),at(0x13831df0))&&particle_edge(im,at(0x135d538c),at(0x13831e20))&&particle_edge(im,at(0x135d5448),at(0x13831e20));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","live surface lifecycle proof=%d",int(proof));
 if(!proof||!android_library||!h)return;
 window_acquire=reinterpret_cast<WindowRef>(dlsym(android_library,"ANativeWindow_acquire"));
 window_release=reinterpret_cast<WindowRef>(dlsym(android_library,"ANativeWindow_release"));
 auto egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 auto create=egl?dlsym(egl,"eglCreateWindowSurface"):nullptr;
 auto destroy=egl?dlsym(egl,"eglDestroySurface"):nullptr;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","window acquire=%p release=%p create=%p destroy=%p",reinterpret_cast<void*>(window_acquire),reinterpret_cast<void*>(window_release),create,destroy);
 if(!window_acquire||!window_release||!create||!destroy||create==destroy)return;
 bool a=attach(h,reinterpret_cast<uintptr_t>(destroy),destroy_surface,destroy_surface_orig);
 bool b=a&&attach(h,reinterpret_cast<uintptr_t>(create),create_surface,create_surface_orig);
 live_surface_hooks.store(a&&b,std::memory_order_release);
}
void install_geometry2670(Hook h,const Image& im){
 client_base=im.base;
 auto at=[&](uintptr_t r){return im.base+r;};
 // Both exact caller sequences and the named ELF PLT entry were checked
 // from the supplied 26.70 libminecraftpe.so. No guessed game symbol.
 constexpr uint32_t call_a[]={0xb9401fe3,0xb94017e2,0xaa1703e0,0x2a1603e1,0x9409d940,0xf9401a68};
 constexpr uint32_t call_b[]={0xf9401a60,0xb94007e3,0x2a1503e1,0x2a1403e2,0x9409d251,0xf94016e8};
 constexpr uint32_t plt[]={0x90004390,0xf947be11,0x913de210,0xd61f0220};
 bool proven=words_at(im,at(0x135d3840),call_a)&&words_at(im,at(0x135d53fc),call_b)&&words_at(im,at(0x13849d50),plt)&&particle_edge(im,at(0x135d3850),at(0x13849d50))&&particle_edge(im,at(0x135d540c),at(0x13849d50));
 __android_log_print(proven?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","surface geometry ELF caller proof=%d",int(proven));
 if(!proven||!h||!install_raster2670(h,im))return;
 android_library=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
 auto addr=android_library?dlsym(android_library,"ANativeWindow_setBuffersGeometry"):nullptr;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","ANativeWindow_setBuffersGeometry resolved=%d target=%p",int(addr!=nullptr),addr);
 if(addr&&attach(h,reinterpret_cast<uintptr_t>(addr),geometry_detour,geometry_original)){geometry_hook=true;install_live_surface2670(h,im);}
}
using BeaconRender=void(*)(void*,void*,void*);
using BeaconSegment=void(*)(void*,const void*,const void*,float,float,float,float);
BeaconRender beacon_render_orig=nullptr;BeaconSegment beacon_segment_orig=nullptr;
Image beacon_image;
std::atomic<unsigned> beacon_hooks{0};
std::atomic<bool> beacon_enabled{false};
std::atomic<uint64_t> beacon_calls{0},beacon_verified{0},beacon_rejected{0},beacon_far{0},beacon_segments_skipped{0};
struct BeaconScope{void* ctx=nullptr;void* data=nullptr;bool checked=false,far=false;};
thread_local BeaconScope* beacon_scope=nullptr;
std::atomic<uint64_t> beacon_segment_candidates{0},beacon_handle_reject{0},beacon_actor_reject{0},beacon_camera_reject{0};
void beacon_render(void* self,void* ctx,void* data){
 if(!beacon_render_orig)return;
 if(!beacon_enabled.load(std::memory_order_relaxed)||beacon_hooks.load()!=3||!client_world.load(std::memory_order_relaxed)||!self||!ctx||!data){beacon_render_orig(self,ctx,data);return;}
 ++beacon_calls;BeaconScope scope{ctx,data};auto* previous=beacon_scope;beacon_scope=&scope;
 beacon_render_orig(self,ctx,data);beacon_scope=previous;
}
bool beacon_far_verified(BeaconScope& scope){
 void* handle=nullptr;void* actor=nullptr;void* camera=nullptr;uintptr_t table=0,fn=0;
 std::array<int,3> pos{};std::array<float,3> eye{};unsigned char type=0;
 if(!read(scope.data,8,handle)||!handle||!read(handle,0,table)||!contains(beacon_image.relro,table,8)||!read(reinterpret_cast<void*>(table),0,fn)||!beacon_image.executable(fn,4)){++beacon_handle_reject;return false;}
 // The original renderer already invoked this exact handle getter and
 // accepted the beacon type before reaching the verified segment caller.
 using Getter=void*(*)(void*);
 actor=reinterpret_cast<Getter>(fn)(handle);
 if(!actor||!read(actor,0x14,type)||type!=21||!read(actor,8,pos)){++beacon_actor_reject;return false;}
 if(!read(scope.ctx,0xa8,camera)||!camera||!read(camera,0x2c,eye)||osmium::native_actor_squared(eye,eye)<0){++beacon_camera_reject;return false;}
 ++beacon_verified;bool far=osmium::beacon_outside(pos,eye);if(far)++beacon_far;return far;
}
__attribute__((noinline)) void beacon_segment(void* tess,const void* pos,const void* color,float h,float v,float t,float scale){
 if(!beacon_segment_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto* scope=beacon_scope;
 if(scope&&beacon_enabled.load(std::memory_order_relaxed)&&pc==client_base+0x9f7b3bc&&tess&&pos&&color){
  ++beacon_segment_candidates;
  if(!scope->checked){scope->checked=true;auto before=beacon_verified.load();scope->far=beacon_far_verified(*scope);if(beacon_verified.load()==before)++beacon_rejected;}
  if(scope->far){++beacon_segments_skipped;return;}
 }
 beacon_segment_orig(tess,pos,color,h,v,t,scale);
}
void install_beacon2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t ctor[]={0xf004e008,0x91012108,0xaa1303f5,0x910062c9,0xf10002df,0xf907d7f4,0xf80b86a8};
 constexpr uint32_t opaque[]={0x90fbfd49,0x91336d29};
 constexpr uint32_t transparent[]={0x90fc0909,0x91358529};
 constexpr uint32_t render[]={0xd10303ff,0x6d042beb,0x6d0523e9,0xa9067bfd,0xf9003bfb,0xa90867fa,0xa9095ff8,0xa90a57f6,0xa90b4ff4,0x910183fd};
 constexpr uint32_t segment[]={0xd10203ff,0x6d013bef,0x6d0233ed,0x6d032beb,0x6d0423e9,0xa9057bfd,0xf90033f5,0xa9074ff4,0x910143fd};
 constexpr uint32_t camera[]={0xf9405408,0x9100b100,0xd65f03c0};
 constexpr uint32_t position[]={0x91002000,0xd65f03c0};
 constexpr uint32_t actor_get[]={0xf94002e8,0xaa1703e0,0x1e204008,0xf9400108,0xd63f0100,0xf9400008,0xaa0003f7,0xf9404508,0x528002a1,0xd63f0100};
 uintptr_t slot=0;
 bool proof=words_at(im,at(0x9f7d6a8),ctor)&&words_at(im,at(0x9f7d7bc),opaque)&&words_at(im,at(0x9f7d838),transparent)&&words_at(im,at(0x9f7b1b8),render)&&words_at(im,at(0x9f7b550),segment)&&words_at(im,at(0xa278f60),camera)&&words_at(im,at(0x1086a498),position)&&words_at(im,at(0x9f7b250),actor_get)&&contains(im.relro,at(0x13b80048),32)&&read(reinterpret_cast<void*>(at(0x13b80048)),24,slot)&&slot==at(0x9f7b1b8)&&particle_edge(im,at(0x9f7b2a0),at(0xa278f60))&&particle_edge(im,at(0x9f7b2ac),at(0x1086a498))&&particle_edge(im,at(0x9f7b3b8),at(0x9f7b550));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Beacon render proof=%d slot=%p",int(proof),reinterpret_cast<void*>(slot));
 if(!proof)return;
 beacon_image=im;unsigned mask=0;
 if(attach(h,at(0x9f7b550),beacon_segment,beacon_segment_orig))mask|=2;
 if(mask&&attach(h,at(0x9f7b1b8),beacon_render,beacon_render_orig))mask|=1;
 beacon_hooks=mask;
}
using TextureQueue=uint16_t(*)(void*,void*,uint32_t,uint32_t,bool);
TextureQueue texture_queue_orig=nullptr;
std::atomic<bool> texture_hook{false},texture_backend_proof{false},texture_queue_hook{false},texture_enabled{false},native_tex_proof{false},texture_quarantined{false};
std::atomic<uint64_t> texture_candidates{0},texture_eligible{0},texture_trimmed{0},texture_unverified{0},texture_source_bytes{0},texture_native_tex{0},texture_dds{0},texture_other{0},texture_read_reject{0},texture_plan_reject{0};
std::array<std::atomic<uint64_t>,7> texture_reject_reason{};
std::atomic<uint64_t> texture_header_unreadable{0};
std::array<std::atomic<uint64_t>,8> texture_shape_samples{};
std::atomic<uint64_t> tex_owned_reject{0},tex_nonreplicated{0},tex_alloc_fail{0},tex_queue_ok{0},tex_queue_fail{0},tex_ledger_full{0},tex_ledger_mismatch{0};
std::atomic<uint64_t> tex_outer_invalid{0},tex_payload_invalid{0},tex_payload_external{0},tex_payload_inline{0},tex_external_eligible{0},tex_inline_eligible{0};
std::atomic<unsigned> tex_samples{0};
std::atomic<unsigned> sample_world_budget{0},sample_load_budget{0};
std::atomic<uint64_t> sample_attempts{0},sample_attempts_world{0},sample_copied_bytes{0},sample_reduced{0},sample_reduced_world{0},sample_source_bytes{0},sample_output_bytes{0},sample_read_fail{0},sample_alpha_reject{0},sample_alloc_fail{0},sample_other_reject{0},sample_queue_accepted{0},sample_queue_rejected{0},sample_cpu_ns{0};
bool reserve_texture_sample(std::atomic<unsigned>& budget,unsigned limit){
 auto used=budget.load(std::memory_order_relaxed);
 while(used<limit){if(budget.compare_exchange_weak(used,used+1,std::memory_order_relaxed))return true;}
 return false;
}
bool copy_texture_bytes(const void* data,std::span<uint8_t> out){
 const auto a=reinterpret_cast<uintptr_t>(data)&0x00ffffffffffffffULL;
 if(!a||out.empty()||out.size()>262144||out.size()>0x00ffffffffffffffULL-a)return false;
#if defined(SYS_process_vm_readv)
 iovec l{out.data(),out.size()},rr{reinterpret_cast<void*>(a),out.size()};
 return syscall(SYS_process_vm_readv,getpid(),&l,1,&rr,1,0)==static_cast<long>(out.size());
#else
 return false;
#endif
}
bool test_texture_copy(const void* data,const osmium::OwnedHalfPlan& plan){
 if(!plan.half_bytes||!texture_enabled.load(std::memory_order_acquire))return false;
 const bool world=client_world.load(std::memory_order_acquire);
 // Bound total work even if many resource threads invoke this hook.
 if(!reserve_texture_sample(world?sample_world_budget:sample_load_budget,world?32u:16u))return false;
 sample_attempts.fetch_add(1,std::memory_order_relaxed);
 if(world)sample_attempts_world.fetch_add(1,std::memory_order_relaxed);
 const auto start=std::chrono::steady_clock::now();
 struct Timer {std::chrono::steady_clock::time_point start;~Timer(){sample_cpu_ns.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count()),std::memory_order_relaxed);}} timer{start};
 try{
  std::vector<uint8_t> copy(plan.bytes);
  if(!copy_texture_bytes(data,copy)){sample_read_fail.fetch_add(1,std::memory_order_relaxed);return false;}
  sample_copied_bytes.fetch_add(copy.size(),std::memory_order_relaxed);
  osmium::terrain::Image result;
  osmium::terrain::Source source{plan.w,plan.h,std::size_t(plan.w)*4,copy,false,false};
  const auto status=osmium::terrain::half_sample(source,result);
  if(status!=osmium::terrain::Result::reduced){
   if(status==osmium::terrain::Result::alpha_detail)++sample_alpha_reject;
   else if(status==osmium::terrain::Result::no_memory)++sample_alloc_fail;
   else ++sample_other_reject;
   return false;
  }
  if(result.width!=plan.w/2||result.height!=plan.h/2||result.rgba.size()!=plan.half_bytes){++sample_other_reject;return false;}
  ++sample_reduced;if(world)++sample_reduced_world;
  sample_source_bytes.fetch_add(copy.size(),std::memory_order_relaxed);
  sample_output_bytes.fetch_add(result.rgba.size(),std::memory_order_relaxed);
  __android_log_print(ANDROID_LOG_INFO,"Osmium","Texture Downscaling CPU sample world=%d %ux%u -> %ux%u bytes=%u -> %u upload_modified=0 terrain_certified=0",int(world),plan.w,plan.h,result.width,result.height,plan.bytes,plan.half_bytes);
  return true;
 }catch(const std::bad_alloc&){++sample_alloc_fail;return false;}
 catch(...){++sample_other_reject;return false;}
}

struct MemoryView{void* data=nullptr;uint32_t size=0;};
static_assert(offsetof(MemoryView,size)==8);
void record_tex_shape(const std::array<uint8_t,28>& h){
 uint64_t v=uint64_t(osmium::le16(h,8))|(uint64_t(osmium::le16(h,10))<<16)|(uint64_t(osmium::le16(h,12)&255)<<32)|(uint64_t(osmium::le16(h,14)&255)<<40)|(uint64_t(h[16])<<48)|(uint64_t(h[17])<<56);
 if(!v)return;
 for(auto& slot:texture_shape_samples){auto old=slot.load(std::memory_order_relaxed);if(old==v)return;if(!old&&slot.compare_exchange_strong(old,v,std::memory_order_relaxed))return;}
}
__attribute__((noinline)) uint16_t texture_queue(void* ctx,void* mem,uint32_t flags,uint32_t ratio,bool immutable){
 if(!texture_queue_orig)return 0xffff;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto original=[&]{return texture_queue_orig(ctx,mem,flags,ratio,immutable);};
 if(!texture_enabled.load(std::memory_order_relaxed)||!texture_queue_hook.load()||pc!=client_base+0x135bc7d0||!ctx||!mem||flags||ratio!=6||!immutable)return original();
 ++texture_candidates;
 MemoryView outer{},pixels{};std::array<uint8_t,28> header{};
 if(!read(mem,0,outer)||!outer.data||outer.size!=28||!read(outer.data,0,header)){++tex_outer_invalid;++tex_owned_reject;return original();}
 if(osmium::le32(header,0)!=0x00584554){++texture_other;return original();}
 ++texture_native_tex;record_tex_shape(header);
 auto* payload=reinterpret_cast<void*>(osmium::tex_payload_ptr(header));
 if(!payload||payload==mem||!read(payload,0,pixels)||!pixels.data||!pixels.size){++tex_payload_invalid;++tex_owned_reject;return original();}
 bool in=osmium::owned_inline(reinterpret_cast<uintptr_t>(payload),reinterpret_cast<uintptr_t>(pixels.data));
 if(in)++tex_payload_inline;else{++tex_payload_external;++tex_owned_reject;}
 auto plan=osmium::owned_half_plan(header,pixels.size);
 if(plan.half_bytes){++texture_eligible;if(in)++tex_inline_eligible;else ++tex_external_eligible;}
 else ++texture_plan_reject;
 // The sampled reduction uses an Osmium-owned copy, not native memory.
 // Nothing is substituted in the original command or upload.
 const bool reduced=test_texture_copy(pixels.data,plan);
 if(tex_samples.load(std::memory_order_relaxed)<8&&tex_samples.fetch_add(1,std::memory_order_relaxed)<8)
  __android_log_print(ANDROID_LOG_INFO,"Osmium","texture audit inline=%d w=%u h=%u fmt=%u mips=%u bytes=%u half_candidate=%d",int(in),osmium::le16(header,8),osmium::le16(header,10),osmium::le32(header,4),unsigned(header[16]),pixels.size,int(plan.half_bytes!=0));
 const auto handle=original();
 if(reduced){if(handle!=0xffff)++sample_queue_accepted;else ++sample_queue_rejected;}
 return handle;
}

// 26.70 exact-build terrain atlas packer. The native function takes an
// area budget, not a dimension, and owns the placement/mip/UV buffers.
// Never replace a borrowed pixel pointer or mutate an already published atlas.
using TerrainPack=void(*)(void*,const void*,uint32_t,uint64_t,uint32_t,uint32_t);
TerrainPack terrain_pack_orig=nullptr;
std::atomic<bool> terrain_pack_hook{false},terrain_pack_proof{false};
std::atomic<uint64_t> terrain_calls{0},terrain_named{0},terrain_skips{0},terrain_replans{0},terrain_reduced{0},terrain_restored{0},terrain_unverified{0};
std::atomic<uint64_t> terrain_before_area{0},terrain_after_area{0},terrain_before_bytes{0},terrain_after_bytes{0};
std::atomic<uint32_t> terrain_before_w{0},terrain_before_h{0},terrain_after_w{0},terrain_after_h{0},terrain_before_mips{0},terrain_after_mips{0},terrain_shift{0},terrain_cap{0};
bool terrain_name(void* self){
 const auto a=reinterpret_cast<uintptr_t>(self);
 if(!self||(a&0x00ffffffffffffffULL)<0x170)return false;
 const auto* parent=reinterpret_cast<const void*>(a-0x170);
 uintptr_t vt=0;
 if(!read(parent,0,vt)||vt!=client_base+0x13be4a38)return false;
 std::array<uint8_t,24> name{};
 if(!read(parent,0x58,name))return false;
 constexpr char expected[]="atlas.terrain";
 if(!(name[0]&1))return (name[0]>>1)==sizeof(expected)-1&&std::memcmp(name.data()+1,expected,sizeof(expected))==0;
 uint64_t n=0;uintptr_t p=0;std::memcpy(&n,name.data()+8,8);std::memcpy(&p,name.data()+16,8);
 std::array<char,sizeof(expected)> value{};
 return n==sizeof(expected)-1&&p&&read(reinterpret_cast<const void*>(p),0,value)&&std::memcmp(value.data(),expected,sizeof(expected))==0;
}
bool atlas_vector(const void* p,size_t off,size_t stride,size_t maximum,size_t& count,uintptr_t& data){
 std::array<uintptr_t,3> v{};
 if(!read(p,off,v)||!v[0]||v[1]<v[0]||v[2]<v[1]||(v[1]-v[0])%stride||(v[2]-v[0])%stride)return false;
 count=(v[1]-v[0])/stride;data=v[0];
 return count&&count<=maximum&&(v[2]-v[0])/stride<=maximum*4;
}
bool terrain_meta(void* self,size_t tiles,osmium::terrain_atlas::Meta& m){
 std::array<uint32_t,9> fields{};
 if(!read(self,0x30,fields)||!read(self,0x58,m.bytes))return false;
 m.w=fields[0];m.h=fields[1];m.levels=fields[5];m.padding=fields[6];m.shift=fields[8];
 if(fields[2]!=28||!osmium::terrain_atlas::valid(m))return false;
 size_t levels=0,uvs=0;uintptr_t buffers=0,uv=0;
 if(!atlas_vector(self,0,0x30,13,levels,buffers)||levels!=m.levels||
    !atlas_vector(self,0x18,16,65536,uvs,uv)||uvs!=tiles)return false;
 uint64_t total=0;
 for(size_t i=0;i<levels;++i){
  uintptr_t pixels=0;uint64_t bytes=0;std::array<uint32_t,2> dims{};
  const auto* b=reinterpret_cast<const void*>(buffers+i*0x30);
  if(!read(b,0,pixels)||!pixels||!read(b,0x10,bytes)||!bytes||
     !read(b,0x18,dims)||dims[0]!=(m.w>>i)||dims[1]!=(m.h>>i)||bytes>m.bytes-total)return false;
  total+=bytes;
 }
 if(total!=m.bytes)return false;
 // Validate native normalized UVs in bounded chunks. Rotated entries may
 // reverse endpoints; zero extent is rejected. No UV is written by Osmium.
 for(size_t i=0;i<uvs;){
  std::array<std::array<float,4>,64> group{};
  size_t n=std::min<size_t>(group.size(),uvs-i);
  if(n==group.size()){
   if(!read(reinterpret_cast<const void*>(uv),i*16,group))return false;
  }else{
   for(size_t k=0;k<n;++k)if(!read(reinterpret_cast<const void*>(uv),(i+k)*16,group[k]))return false;
  }
  for(size_t k=0;k<n;++k){
   const auto& v=group[k];
   for(float f:v)if(!std::isfinite(f)||f<-0.00001f||f>1.00001f)return false;
   if(v[0]==v[2]||v[1]==v[3])return false;
  }
  i+=n;
 }
 return true;
}
__attribute__((noinline)) void terrain_pack(void* self,const void* tiles,uint32_t budget,uint64_t flags,uint32_t mode,uint32_t mips){
 if(!terrain_pack_orig)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 // The only verified call is the atlas constructor, before publishing
 // dimensions or UVs. Other callers pass through unchanged.
 if(pc!=client_base+0xace86cc){terrain_pack_orig(self,tiles,budget,flags,mode,mips);return;}
 ++terrain_calls;
 size_t n=0;uintptr_t data=0;
 const bool named=terrain_name(self);
 if(named)++terrain_named;
 const bool eligible=named&&texture_enabled.load(std::memory_order_acquire)&&tiles&&budget&&
   mips>=1&&mips<=13&&atlas_vector(tiles,0,12,65536,n,data);
 // Build baseline once using the original parameters; engine-native
 // allocation/resize and cleanup are synchronous, before UV publication.
 terrain_pack_orig(self,tiles,budget,flags,mode,mips);
 if(!eligible){++terrain_skips;return;}
 osmium::terrain_atlas::Meta before{},after{};
 if(!terrain_meta(self,n,before)){++terrain_unverified;return;}
 const uint32_t cap=osmium::terrain_atlas::target(before,budget);
 if(!cap||!texture_enabled.load(std::memory_order_acquire)){++terrain_skips;return;}
 ++terrain_replans;
 terrain_pack_orig(self,tiles,cap,flags,mode,mips);
 const bool verified=terrain_meta(self,n,after);
 if(!verified||!osmium::terrain_atlas::accepted(before,after,cap)){
  // Restore the original native budget once, never mutate pointers.
  terrain_pack_orig(self,tiles,budget,flags,mode,mips);
  ++terrain_restored;
  osmium::terrain_atlas::Meta restored{};
  if(!terrain_meta(self,n,restored))++terrain_unverified;
  __android_log_print(ANDROID_LOG_WARN,"Osmium","terrain atlas replan rejected; restored native budget=%u",budget);
  return;
 }
 ++terrain_reduced;terrain_before_w=before.w;terrain_before_h=before.h;terrain_after_w=after.w;terrain_after_h=after.h;
 terrain_before_mips=before.levels;terrain_after_mips=after.levels;terrain_shift=after.shift;terrain_cap=cap;
 terrain_before_area=osmium::terrain_atlas::area(before);terrain_after_area=osmium::terrain_atlas::area(after);
 terrain_before_bytes=before.bytes;terrain_after_bytes=after.bytes;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","terrain atlas native allocation %ux%u -> %ux%u mip=%u->%u shift=%u bytes=%llu->%llu cap=%u UVs=%zu",before.w,before.h,after.w,after.h,before.levels,after.levels,after.shift,static_cast<unsigned long long>(before.bytes),static_cast<unsigned long long>(after.bytes),cap,n);
}
void install_terrain2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t pro[]={0xd10283ff,0xfd0023e8,0xa904fbfd,0xf9002ffb,0xa90667fa,0xa9075ff8,0xa90857f6,0xa9094ff4,0x910123fd,0xd53bd056,0x12001c88,0x2a0203f4};
 constexpr uint32_t caller[]={0xb9416b68,0xb940d369,0x1b187f02,0x7100011f,0x1a9f17e8,0x1a9f0129,0xaa088123,0xb9406be4,0xb940dbe5,0x9105c360,0x910683e1,0x94b45969};
 constexpr uint32_t ctor[]={0xd0047808,0x9128e108,0xa9000268};
 constexpr uint32_t name[]={0xd0fb9a61,0x911f0421,0x9100c260,0x528001a2,0x94b43fb0};
 constexpr uint32_t limit[]={0x1b017c49,0xb900527f,0x6b14013f,0x54000469};
 constexpr uint32_t result[]={0xb900526a,0x2906326b,0xb9004a69};
 constexpr uint32_t resample[]={0xb9405268,0xb81243ab,0x0b1b0108,0xbd00cff5,0x1e21cc87,0x1e24cc30,0x1e2220d0,0x1e201860,0x1ac82294};
 bool ok=words_at(im,at(0x135d5d38),pro)&&words_at(im,at(0xace869c),caller)&&words_at(im,at(0xace22d4),ctor)&&
  words_at(im,at(0xacebfc0),name)&&words_at(im,at(0x135d63c4),limit)&&words_at(im,at(0x135d6450),result)&&
  words_at(im,at(0x135d6c1c),resample)&&im.executable(at(0xd9fec6c))&&instruction(at(0xd9fec6c))==0x156f5c33&&
  particle_edge(im,at(0xace86c8),at(0xd9fec6c))&&particle_edge(im,at(0x135d6518),at(0x135de950))&&
  contains(im.relro,at(0x13be4a38),24);
 terrain_pack_proof=ok;
 __android_log_print(ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","terrain atlas target=%p resolved=%d",reinterpret_cast<void*>(at(0x135d5d38)),int(ok));
 if(ok)terrain_pack_hook=attach(h,at(0x135d5d38),terrain_pack,terrain_pack_orig);
 __android_log_print(terrain_pack_hook.load()?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","terrain atlas hook applied=%d",int(terrain_pack_hook.load()));
}

void install_texture2670(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t prologue[]={0xd105c3ff,0xfd0083e8,0xa9117bfd,0xa9126ffc,0xa91367fa,0xa9145ff8,0xa91557f6,0xa9164ff4,0x910443fd,0xd53bd05c,0xaa0103f5,0x2a0203f3,0xf9401788,0x2a0303f8,0xaa0003f4};
 constexpr uint32_t call[]={0xaa1503e1,0x2a1403e2,0x2a1303e3,0x97ffd9d6,0xaa1f03e0};
 constexpr uint32_t clamp[]={0x12001f08,0x51000789,0x1a8b13f8,0x6b09011f,0x1280000b,0x5280002a,0x1a89310c};
 bool proof=words_at(im,at(0x135c7828),prologue)&&words_at(im,at(0x135d10c4),call)&&words_at(im,at(0x135c792c),clamp)&&particle_edge(im,at(0x135d10d0),at(0x135c7828))&&instruction(at(0x135c79b8))==0x3900b29b&&instruction(at(0x135c79c4))==0xfc01c280;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","texture create/mip skip proof=%d address=%p",int(proof),reinterpret_cast<void*>(at(0x135c7828)));
 // bimg::imageParse native TEX record layout independently checked in
 // the same ELF. Format enum names and block sizes verified in ELF tables.
 constexpr uint32_t tex_parse[]={0xf94002c8,0xb81f03bf,0x910023e1,0xd10083a3,0xaa1603e0,0x52800302};
 constexpr uint32_t tex_fields[]={0x79401be8,0xf100027f,0xb9001a89,0x79401fe9,0x794023ea,0x7803129f,0x29042688};
 native_tex_proof=words_at(im,at(0x74c7464),tex_parse)&&words_at(im,at(0x74c74f4),tex_fields)&&instruction(at(0x74c74a0))==0x29027e88&&instruction(at(0x74c74a8))==0xf9400128&&instruction(at(0x74c74ac))==0xb9400929&&instruction(at(0x74c7530))==0x3900ba88;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","native TEX layout proof=%d",int(native_tex_proof.load()));
 // Do not install a backend hook that no longer modifies or verifies resources.
 texture_backend_proof=proof&&native_tex_proof.load();
 // Exact 2D command creator parses TEX before calculating resource size
 // and enqueues its original owned Memory pointer. The consumer releases
 // inline payload and record with the game's allocator; no callback for
 // data==Memory+16. Reject all other allocation shapes and callers.
 constexpr uint32_t queue_prologue[]={0xd10383ff,0xa9087bfd,0xf9004bfb,0xa90a67fa,0xa90b5ff8,0xa90c57f6,0xa90d4ff4,0x910203fd,0xd53bd059,0xaa0003f3,0x91070000,0xf9401728,0x2a0403f4,0x2a0303f5,0x2a0203f6,0xaa0103f7};
 constexpr uint32_t queue_parse[]={0xf94002e1,0xb9400ae2,0x910043e0,0xaa1f03e3,0x940a36b8,0x360007e0};
 constexpr uint32_t queue_call[]={0xf942d740,0xf100029f,0xaa1803e1,0x1a9f07e4,0x2a1303e2,0x2a1503e3,0x97fffe58};
 constexpr uint32_t record_alloc[]={0x91004300,0x9100c12a,0x52800388,0x9100b3e1,0xa9032be9,0x5288aa89,0x52800082,0x72a00b09,0xb9000b08,0xb9002fe9,0x9100c3e9,0x9100e129,0xf9000300};
 constexpr uint32_t release_owned[]={0xaa1703e8,0xf8410500,0xeb08001f,0x540000a0,0xf9400108,0xb4000068,0xf9400ee1,0xd63f0100};
 bool queue_proof=texture_backend_proof.load()&&words_at(im,at(0x135bc12c),queue_prologue)&&words_at(im,at(0x135bc180),queue_parse)&&words_at(im,at(0x135bc7b4),queue_call)&&words_at(im,at(0x135bc6ec),record_alloc)&&words_at(im,at(0x135b3b9c),release_owned)&&words_at(im,at(0x135b3bec),release_owned)&&particle_edge(im,at(0x135bc7cc),at(0x135bc12c))&&instruction(at(0x135bc1c4))==0x940a365b&&instruction(at(0x135bc434))==0x940a357b&&instruction(at(0x135bc4bc))==0xd65f03c0;
 __android_log_print(queue_proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","owned TEX command proof=%d target=%p",int(queue_proof),reinterpret_cast<void*>(at(0x135bc12c)));
 if(queue_proof&&attach(h,at(0x135bc12c),texture_queue,texture_queue_orig))texture_queue_hook=true;
 __android_log_print(texture_queue_hook.load()?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","texture CPU sample hook applied=%d; native writes disabled",int(texture_queue_hook.load()));
}
void install_client2670(Hook h,const Image& im){
 client_base=im.base;
 auto at=[&](uintptr_t r){return im.base+r;};
 // Modern batch: independent exact prologue, position-minus-camera block,
 // caller edge and four XYZ/UV submission edges verified from uploaded ELF.
 constexpr uint32_t modern[]={0x6db63bef,0x6d0133ed,0x6d022beb,0x6d0323e9,0xa9047bfd,0xa9056ffc,0xa90667fa,0xa9075ff8,0xa90857f6,0xa9094ff4,0x910103fd,0xd11543ff};
 constexpr uint32_t center[]={0x2d400b61,0xaa1a03e0,0xf9400129,0xd503201f,0x9b0a2517,0xbd400b64,0x2d468ee0,0xaa1703e1,0x1e213808,0xbd403ee0,0x1e22386c,0x1e243809,0xbd0133e8,0xbd0137ec,0xbd013be9,0x97ee56d7};
 constexpr uint32_t color[]={0x52a86fe8,0x2d400420,0x1e270102,0x2d411023,0x3949500c,0x1e220800,0x1e220821,0x1e220863};
 constexpr uint32_t writer[]={0x1e2e1005,0x1e2203e6,0x1e2e1006,0x1e252070,0x5400014d,0x1e252090,0x540001ad,0x39465008};
 bool edges=particle_edge(im,at(0xa636048),at(0xa63232c))&&particle_edge(im,at(0xa6326e4),at(0xa1c8240));
 for(auto site:{0xa633604u,0xa633628u,0xa633644u,0xa633668u})edges=edges&&particle_edge(im,at(site),at(0xa1c84c4));
 // Confirm builder count increment, quad mode reservation and actual
 // finalization by emitted position array length. The exact four writer
 // calls are in one straight-line block without other BL/conditional branches.
 constexpr uint32_t reserve[]={0x2a0303e4,0x2a0203e3,0x52800022,0x17ffff78};
 constexpr uint32_t count[]={0xb9429008,0xb9429409,0x6b09011f,0x54007ac0,0x11000508,0x39484009,0xaa0003fa,0xb9029008};
 constexpr uint32_t finish[]={0xa9412269,0xcb090108,0x52955569,0xd342fd08,0x72b55549,0x1b097d08,0x340004a8};
 bool straight=true;for(uintptr_t i=0xa633608;i<0xa633668;i+=4){auto v=instruction(at(i));bool callsite=i==0xa633628||i==0xa633644;if(!callsite&&((v&0x7c000000u)==0x14000000u||(v&0xff000010u)==0x54000000u||(v&0x7e000000u)==0x34000000u||(v&0x7e000000u)==0x36000000u||(v&0xfffffc1fu)==0xd63f0000u))straight=false;}
 if(edges&&straight&&words_at(im,at(0xa1c7f54),reserve)&&words_at(im,at(0xa1c85c4),count)&&words_at(im,at(0xa1ca30c),finish)&&words_at(im,at(0xa63232c),modern)&&words_at(im,at(0xa6326a8),center)&&words_at(im,at(0xa1c8240),color)&&words_at(im,at(0xa1c84c4),writer)){
  unsigned m=0;if(attach(h,at(0xa1c84c4),modern2670_writer,writer2670_orig))m|=4;
  if((m&4)&&attach(h,at(0xa1c8240),modern2670_color,color2670_orig))m|=2;
  if((m&6)==6&&attach(h,at(0xa63232c),modern2670,modern2670_orig))m|=1;
  modern2670_hooks=m;
 }
 // Reference: BedrockTools identifies the world renderer via RenderLevel.
 // The exact supplied 26.70 binary has one matching routine. Its own
 // instructions prove the camera owner at +0x440 and six floats +0x61c.
 constexpr uint32_t world_entry[]={0xd10783ff,0xfd00abee,0x6d15b3ed,0x6d16abeb,0x6d17a3e9,0xa918fbfd,0xf900cffc,0xa91a67fa,0xa91b5ff8,0xa91c57f6,0xa91d4ff4,0x910623fd,0xd53bd057,0xaa0003f3,0xaa0203f4,0xf94016e8,0xaa0103f5};
 constexpr uint32_t camera_reads[]={0xf9422268,0x2f00e40c,0x2f00e40d,0x2f00e40e,0xbd461d09,0xbd46210a,0xbd462900,0xbd462d01,0xbd46250b,0xbd463102};
 constexpr uint32_t world_call_a[]={0xaa1603e0,0xaa1303e1,0xaa1803e2,0x946af123};
 constexpr uint32_t world_call_b[]={0xaa1603e0,0xaa1303e1,0xaa1803e2,0x946af0ff};
 bool world_proof=words_at(im,at(0xad43ec4),world_entry)&&words_at(im,at(0xad43f34),camera_reads)&&words_at(im,at(0x9287a2c),world_call_a)&&words_at(im,at(0x9287abc),world_call_b)&&particle_edge(im,at(0x9287a38),at(0xad43ec4))&&particle_edge(im,at(0x9287ac8),at(0xad43ec4));
 __android_log_print(world_proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","world render camera proof=%d address=%p",int(world_proof),reinterpret_cast<void*>(at(0xad43ec4)));
 if(world_proof&&attach(h,at(0xad43ec4),world_render_camera,world_render_orig))world_render_hook=true;
 constexpr uint32_t actor[]={0xd10543ff,0xfd0063ec,0x6d0d2beb,0x6d0e23e9,0xa90f7bfd,0xa9106ffc,0xa91167fa,0xa9125ff8,0xa91357f6,0xa9144ff4,0x9103c3fd,0xd53bd048};
 constexpr uint32_t camera_access[]={0xf9405408,0x9100b100,0xd65f03c0};
 constexpr uint32_t position_access[]={0xf9411800,0xd65f03c0};
 constexpr uint32_t actor_type[]={0xa9bf7bfd,0x910003fd,0xf9400809,0x5294832a,0x72a9ed6a,0xa943a12b};
 // Independently disassembled from the exact uploaded ELF. The player
 // predicate is a complete leaf ECS presence check with false fallback.
 constexpr uint32_t player[]={0xf9400809,0x5284b1ea,0x72bf2baa,0xa943a12b,0xcb0b0108,0xd343fd08,0x51000508,0x8a0a010c,0xb9401808,0x8b0c0d6b,0xf940292c,0xf940016b,0xb100057f,0x54000340,0x8b0b158b,0xb940096d,0x6b0a01bf,0x54ffff41,0xf9402d29,0xeb09017f,0x54000260,0xf9400969,0xb4000229,0xa940ad29,0xd34b450a,0xcb09016b,0xeb8b0d5f,0x54000182,0xf86a7929,0xb4000149,0x9240450a,0x120e3508,0x9240294a,0xb86a7929,0x4a080128,0x12bfff89,0x6b09011f,0x1a9f27e0,0xd65f03c0,0x2a1f03e0,0xd65f03c0};
 constexpr uint32_t category_get[]={0xb9422800,0xd65f03c0,0xb9400028,0xb9422809,0x2a080128,0xb9022808,0xd65f03c0};
 constexpr uint32_t category_test[]={0xb9422808,0x6a28003f,0x1a9f17e0,0xd65f03c0};
 bool classifier=words_at(im,at(0xf56a78c),player)&&words_at(im,at(0xf576d4c),category_get)&&words_at(im,at(0xf55fbec),category_test)&&particle_edge(im,at(0x983df00),at(0xf56a78c))&&instruction(at(0x80ba520))==0x52800041&&particle_edge(im,at(0x80ba524),at(0xf55fbec));
 if(classifier)actor_is_player=reinterpret_cast<PlayerPredicate>(at(0xf56a78c));
 __android_log_print(classifier?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","actor classifier resolved=%d player=%p category_get=%p category_test=%p",int(classifier),reinterpret_cast<void*>(actor_is_player),reinterpret_cast<void*>(at(0xf576d4c)),reinterpret_cast<void*>(at(0xf55fbec)));
 constexpr uint32_t translation[]={0x2d420660,0x2d401003,0xbd401a62};
 constexpr uint32_t camera_setter[]={0xf9405408,0xb9400829,0xf940002a,0xb9003509,0xf802c10a,0xd65f03c0};
 constexpr uint32_t camera_world_a[]={0x911872a1,0xaa1303e0,0x97d40e70,0x9118a2a1,0xaa1303e0,0x97d40e67};
 constexpr uint32_t camera_world_b[]={0x91187361,0xaa1303e0,0x97d3a367,0x9118a361,0xaa1303e0,0xf9000be1,0x97d3a35d};
 if(words_at(im,at(0xa278f48),camera_setter)&&words_at(im,at(0xad75580),camera_world_a)&&words_at(im,at(0xad901a4),camera_world_b)&&particle_edge(im,at(0xad75588),at(0xa278f48))&&particle_edge(im,at(0xad901ac),at(0xa278f48))&&attach(h,at(0xa278f48),camera_set,camera_set_orig))world_camera_hook=true;
 constexpr uint32_t distance_math[]={0x2d400f00,0x2d400801,0x1e203820,0x1e233841,0xbd400802,0xbd400b03,0xaa1303e0,0x1e233842,0x1e200800,0x1e210821,0x1e212800,0x1e220841,0x1e212800};
 constexpr uint32_t bounds_get[]={0xf9411c00,0xd65f03c0};
 constexpr uint32_t bounds_use[]={0x2d400801,0xd10053a1,0x2d411003,0x910083e2,0x2d421805};
 actor_bounds_proof=words_at(im,at(0xf567c80),bounds_get)&&particle_edge(im,at(0x80ba43c),at(0xf567c80))&&words_at(im,at(0x80ba440),bounds_use);
 __android_log_print(actor_bounds_proof.load()?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","actor AABB accessor proof=%d address=%p",int(actor_bounds_proof.load()),reinterpret_cast<void*>(at(0xf567c80)));
 bool actor_proof=words_at(im,at(0xa06f260),distance_math)&&words_at(im,at(0xa278f60),camera_access)&&words_at(im,at(0xf563b64),position_access)&&words_at(im,at(0xf565774),actor_type)&&words_at(im,at(0xa0f39fc),translation)&&particle_edge(im,at(0xa06f250),at(0xa278f60))&&particle_edge(im,at(0xa06f25c),at(0xf563b64))&&particle_edge(im,at(0xa0f3bdc),at(0xf565774));
 if(words_at(im,at(0xa0f3660),actor)&&instruction(at(0xa0f4778))==0xb0fbfd60&&instruction(at(0xa0f477c))==0x91398400&&attach(h,at(0xa0f3660),actor_render_observe,actor_render_orig)){
  actor_hook=1;if(actor_proof){
   constexpr uint32_t origin_access[]={0xf9405408,0x91008100,0xd65f03c0};
   constexpr uint32_t submit[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xaa0003f7,0xaa0403e0,0xaa0403f3,0xaa0303f4,0xaa0203f5,0xaa0103f6};
   bool pass_proof=particle_edge(im,at(0x983dab8),at(0xf565774))&&words_at(im,at(0xa26692c),origin_access)&&words_at(im,at(0x983da84),submit)&&particle_edge(im,at(0xa0f4430),at(0xa26692c))&&particle_edge(im,at(0xa0f4448),at(0x983c348));
   constexpr uintptr_t sites[]={0x983d0bc,0x983d0e8,0x983d114,0x983d140,0x983d16c};
   for(unsigned k=0;k<5;++k){auto site=sites[k];pass_proof=pass_proof&&particle_edge(im,at(site),at(0x983da84))&&instruction(at(site-4))==(k?0xb81103b5u:0xb81103bfu)&&(!k||instruction(at(site-0x20))==(0x52800015u+(k<<5)));}
   // Alternate pass entry, its type accessor, five BL edges and
   // tail-dispatch argument contract verified in the supplied 26.70 ELF.
   constexpr uint32_t alt[]={0xd101c3ff,0xa9017bfd,0xa9026ffc,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910043fd,0x39462008,0x34001088,0xf9400868,0xaa0303f4,0xb4001028,0xb9400048,0xaa0203f5,0x7100191f,0x54000fa8,0xaa0003f6,0xaa0403e0,0xaa0403f3,0xaa0103f7,0x95749fe1};
   constexpr uint32_t args[]={0xaa1503e2,0xaa1403e3,0xaa1303e4,0x52800026};
   bool alt_proof=words_at(im,at(0x983d79c),alt)&&words_at(im,at(0x983d98c),args)&&particle_edge(im,at(0x983d7f0),at(0xf565774));
   constexpr uintptr_t alt_sites[]={0x983c790,0x983c7bc,0x983c7e8,0x983c814,0x983c840};for(unsigned k=0;k<5;++k){auto site=alt_sites[k];alt_proof=alt_proof&&particle_edge(im,at(site),at(0x983d79c))&&instruction(at(site-4))==(k?0xb81103b3u:0xb81103bfu)&&(!k||instruction(at(site-0x20))==(0x52800013u+(k<<5)));}
   __android_log_print(ANDROID_LOG_INFO,"Osmium","actor normal pass proof=%d alternate pass proof=%d",int(pass_proof),int(alt_proof));
   unsigned mask=0;
   if(pass_proof&&attach(h,at(0x983da84),actor_submit,actor_submit_orig))mask|=1;
   if(alt_proof&&attach(h,at(0x983d79c),actor_submit_alt,actor_submit_alt_orig))mask|=2;
   actor_submit_hook=mask;actor_distance_ready=mask!=0&&world_camera_hook.load()&&classifier&&actor_bounds_proof.load();
  }
 }
 constexpr uint32_t dispatch_entry[]={0x2a0503e6,0xaa0403e5,0xaa0303e4,0xb0fc2863,0x913af063,0x14000001};
 constexpr uint32_t dispatch_body[]={0xd10343ff,0xfd0033e8,0xa9077bfd,0xa9086ffc,0xa90967fa,0xa90a5ff8,0xa90b57f6,0xa90c4ff4,0x9101c3fd,0xd53bd05b,0xaa0003f8,0xaa0203e0,0xf9401768,0x2a0603f9,0xaa0503f5,0xaa0403f6,0xaa0303f7,0xaa0203f3,0xaa0103f4,0xf81e83a8,0x95522fe1};
 constexpr uintptr_t dispatch_callers[]={0x8d4b144,0x8d4b260,0x8d50a0c,0x8d5141c,0x8d515d4,0x8d53bb4,0x8d53d84,0x8db6468,0x8dc2928,0x9f1982c,0x9f87144,0xa079f3c,0xa2667e0,0xa605ae0,0xa60dc20,0xadba674};
 unsigned dispatch_edges=0;for(auto pc:dispatch_callers)if(particle_edge(im,at(pc),at(0xa0d9788)))++dispatch_edges;
 bool dispatch_proof=classifier&&actor_bounds_proof.load()&&words_at(im,at(0xf563b64),position_access)&&
   words_at(im,at(0xa0d9788),dispatch_entry)&&words_at(im,at(0xa0d97a0),dispatch_body)&&
   particle_edge(im,at(0xa0d97f0),at(0xf565774))&&dispatch_edges==16;
 __android_log_print(dispatch_proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","visibility dispatcher address=%p resolved=%d direct_edges=%u/16",reinterpret_cast<void*>(at(0xa0d9788)),int(dispatch_proof),dispatch_edges);
 if(dispatch_proof&&attach(h,at(0xa0d9788),visibility_dispatch,visibility_dispatch_orig))visibility_dispatch_hook.store(true,std::memory_order_release);
 __android_log_print(visibility_dispatch_hook.load()?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","visibility dispatcher applied=%d observation_only=1",int(visibility_dispatch_hook.load()));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","entity distance test ready=%d; opaque world/AABB bridge unresolved",int(actor_distance_ready.load()));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","modern particle hook mask=%u signature/edge proof=%d",modern2670_hooks.load(),int(edges&&straight));
}
std::atomic<unsigned> native_probe_state{0},native_probe_attempts{0};
std::array<std::atomic<unsigned char>,64> observed_build{};
std::atomic<unsigned> observed_build_size{0};
bool exact_build(){
 struct Result{bool match=false;bool found=false;bool note=false;};Result result;
 dl_iterate_phdr([](dl_phdr_info* i,size_t,void* ptr)->int{
 if(!i->dlpi_name)return 0;std::string_view n(i->dlpi_name);auto slash=n.find_last_of('/');
 if(n.substr(slash==std::string_view::npos?0:slash+1)!="libminecraftpe.so")return 0;
 auto* result=static_cast<Result*>(ptr);result->found=true;
 constexpr unsigned char expected[]={0xc4,0x9c,0xfa,0x3e,0x05,0x86,0x91,0x04,0xc8,0x91,0x54,0x06,0xb8,0x86,0x59,0x45,0xb9,0xd9,0xc8,0xa7};
 for(unsigned k=0;k<i->dlpi_phnum;++k){const auto& p=i->dlpi_phdr[k];if(p.p_type!=PT_NOTE||p.p_filesz>65536)continue;
 uintptr_t address=i->dlpi_addr+p.p_vaddr;bool readable=false;
 for(unsigned j=0;j<i->dlpi_phnum;++j){const auto& r=i->dlpi_phdr[j];if(r.p_type==PT_LOAD&&(r.p_flags&PF_R)&&contains({i->dlpi_addr+r.p_vaddr,size_t(r.p_memsz)},address,size_t(p.p_filesz)))readable=true;}
 if(!readable)continue;auto* base=reinterpret_cast<const unsigned char*>(address);size_t off=0,nbytes=p.p_filesz;
 while(off+12<=nbytes){uint32_t namesz,descsz,type;memcpy(&namesz,base+off,4);memcpy(&descsz,base+off+4,4);memcpy(&type,base+off+8,4);off+=12;
 if(namesz>nbytes-off)break;size_t na=(size_t(namesz)+3)&~size_t(3);if(na>nbytes-off)break;const auto* name=base+off;off+=na;
 if(descsz>nbytes-off)break;size_t da=(size_t(descsz)+3)&~size_t(3);if(da>nbytes-off)break;
 if(type==NT_GNU_BUILD_ID&&namesz==4&&!memcmp(name,"GNU",4)&&descsz>0&&descsz<=observed_build.size()){
 result->note=true;result->match=descsz==sizeof(expected)&&!memcmp(base+off,expected,sizeof(expected));
 for(unsigned j=0;j<descsz;++j)observed_build[j]=base[off+j];observed_build_size=descsz;return 1;}off+=da;
 }}return 1;},&result);
 native_probe_state=result.match?3u:result.note?2u:result.found?1u:0u;
 return result.match;
}
}
void install_culler(Hook h){
 if(!h||attempted.load())return;
 // Single lifecycle/render-thread caller, bounded retry only if no usable note.
 if(native_probe_attempts.fetch_add(1)>=8){attempted=true;return;}
 build_match=exact_build();
 if(!build_match){__android_log_print(ANDROID_LOG_WARN,"Osmium","native build validation failed state=%u",native_probe_state.load());if(native_probe_state.load()==2)attempted=true;return;}
 if(attempted.exchange(true))return;
 Image im;dl_iterate_phdr(inspect,&im);if(!im.base){__android_log_print(ANDROID_LOG_WARN,"Osmium","26.70 image base not found");return;}
 __android_log_print(ANDROID_LOG_INFO,"Osmium","26.70 exact build resolved base=%p",reinterpret_cast<void*>(im.base));
 // 1.0 release baseline: install only the routes with observed effects
 // in the latest 26.70 gameplay logs. No speculative Actor, particle,
 // texture-audit or FBO-cache installation.
 install_geometry2670(h,im);h=resolve_backend(h);install_chunk2670(h,im);install_beacon2670(h,im);install_terrain2670(h,im);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","1.0 terrain atlas native test: surface, native chunk selector, beacon, native atlas allocation");
 __android_log_print(ANDROID_LOG_INFO,"Osmium","native installed chunk=%u legacy=%d modern=%u surface=%d entity=%d",cullerHookMask.load(),int(distance_hook.load()),modern2670_hooks.load(),int(geometry_hook.load()),int(actor_distance_ready.load()));
}
void enable_culler(bool enabled){caveRequest=enabled;nativeOptionActive=enabled&&caveHook.load();}
void set_particle_level(int){particle_level=0;}
bool particles_available(){return false;}
void set_scale(int n){n=(n==50||n==75)?n:0;if(scale_request.exchange(n)!=n)++scale_generation;}
void release_surface(){std::lock_guard lock(surface_mu);release_binding_locked();}
void apply_live_scale(EGLDisplay d,EGLSurface s){
 if(!live_surface_hooks.load(std::memory_order_acquire)||!geometry_original||d==EGL_NO_DISPLAY||s==EGL_NO_SURFACE)return;
 // Only run on the selected render thread AFTER a successful swap.
 auto gen=scale_generation.load(std::memory_order_acquire);
 if(!live_waiting.load(std::memory_order_acquire)&&gen==scale_seen_generation.load(std::memory_order_acquire))return;
 std::lock_guard lock(surface_mu);
 auto& b=binding;
 if(!b.window||b.display!=d||b.surface!=s||b.w<=0||b.h<=0||b.accepted_w<=0||b.accepted_h<=0)return;
 if(!b.waiting&&b.attempted_generation==gen)return;
 if(eglGetCurrentDisplay()!=d||eglGetCurrentSurface(EGL_DRAW)!=s||eglGetCurrentContext()==EGL_NO_CONTEXT)return;
 EGLint w=0,h=0;
 if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<=0||h<=0)return;
 if(b.waiting){
  if(w!=b.accepted_w||h!=b.accepted_h){if(++b.wait_frames==120){++live_resize_timeouts;__android_log_print(ANDROID_LOG_WARN,"Osmium","live resize awaiting EGL after 120 swaps; native recreation may be needed");}return;}
  raster_size_pair.store(osmium::pack_surface({b.w,b.h},{w,h}),std::memory_order_release);++raster_generation;
  b.waiting=false;live_waiting=false;scale_effective=b.pending_percent;scale_seen_generation=b.attempted_generation;++live_resize_confirmed;
  geometry_matches=true;egl_w=w;egl_h=h;++geometry_verified;
  __android_log_print(ANDROID_LOG_INFO,"Osmium","live scale EGL confirmed %dx%d",w,h);
 }
 if(b.attempted_generation==gen||w!=b.accepted_w||h!=b.accepted_h)return;
 int want=scale_request.load(std::memory_order_relaxed);
 auto out=want?osmium::scaled_surface(b.w,b.h,want):osmium::SurfaceSize{b.w,b.h};
 b.attempted_generation=gen;
 if(out.width<=0||out.height<=0)return;
 if(out.width==w&&out.height==h){scale_effective=want?want:100;scale_seen_generation=gen;return;}
 ++live_resize_calls;
 auto rc=geometry_original(b.window,out.width,out.height,b.format);
 if(rc){++live_resize_failed;__android_log_print(ANDROID_LOG_WARN,"Osmium","live scale rejected rc=%d",rc);return;}
 ++live_resize_accepted;geometry_matches=false;
 b.accepted_w=out.width;b.accepted_h=out.height;b.waiting=true;b.pending_percent=want?want:100;b.wait_frames=0;live_waiting=true;
 applied_w=out.width;applied_h=out.height;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","live scale accepted %dx%d -> %dx%d, awaiting EGL",w,h,out.width,out.height);
}
void set_entity_radius(int){entity_radius=0;}
bool entity_available(){return false;}
void set_beacon(bool enabled){beacon_enabled=enabled&&beacon_hooks.load()==3;}
bool beacon_available(){return beacon_hooks.load()==3;}
bool fbo_cache_available(){
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 return fbo_static_proof.load(std::memory_order_acquire)&&fbo_audit_mask.load(std::memory_order_acquire)==3&&
   raster_lifecycle_hooks.load(std::memory_order_acquire)==7&&!fbo_cache_quarantine.load(std::memory_order_acquire);
#else
 return false;
#endif
}
bool fbo_cache_requested(){
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 return (fbo_cache_epoch.token()&1u)!=0&&fbo_cache_available();
#else
 return false;
#endif
}
void set_fbo_cache(bool enabled){
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 const bool allowed=enabled&&fbo_cache_available()&&(graphics_audit_epoch.token()&1u);
 fbo_cache_epoch.set(allowed);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","experimental FBO cache requested=%d enabled=%d",int(enabled),int(allowed));
#else
 (void)enabled;
#endif
}
void set_texture(bool enabled){
 visibility_inspector_enabled.store(false,std::memory_order_release);
 texture_enabled.store(enabled,std::memory_order_release);
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 graphics_audit_epoch.set(false);
 fbo_cache_epoch.set(false);
#endif
}
bool texture_available(){return terrain_pack_hook.load(std::memory_order_acquire)&&terrain_pack_proof.load(std::memory_order_acquire);}
void set_client_world(bool v){client_world=v;++world_epoch;}
void configure_backend(unsigned n){backend_requested=n<=2?n:0;}
int scale_effective_value(){return scale_effective.load();}
bool scale_pending(){return live_waiting.load()||scale_generation.load()!=scale_seen_generation.load()||((scale_effective.load()==50||scale_effective.load()==75)&&!geometry_matches.load());}
bool scale_available(){return geometry_hook.load()&&raster_hooks.load()==3;}
void logical_ui_size(int physical_w,int physical_h,int& logical_w,int& logical_h){logical_w=physical_w;logical_h=physical_h;auto pair=raster_size_pair.load(std::memory_order_acquire);auto actual=osmium::physical_size(pair);if(pair&&actual.width==physical_w&&actual.height==physical_h){auto native=osmium::native_size(pair);logical_w=native.width;logical_h=native.height;}}
void observe_surface(int w,int h){if(w<=0||h<=0)return;egl_w=w;egl_h=h;bool match=applied_w.load()>0&&applied_h.load()>0&&w==applied_w.load()&&h==applied_h.load();if(match&&!geometry_matches.exchange(true)){++geometry_verified;__android_log_print(ANDROID_LOG_INFO,"Osmium","EGL surface dimensions verified %dx%d",w,h);}else if(!match)geometry_matches=false;}
std::string surface_summary(){std::ostringstream o;o<<"EGL "<<egl_w.load()<<"x"<<egl_h.load()<<" | Native request "<<requested_w.load()<<"x"<<requested_h.load()<<" | Accepted "<<applied_w.load()<<"x"<<applied_h.load()<<" | "<<(geometry_matches.load()?"Dimensions match":"Not verified")<<" | Rect fixes "<<viewport_fixes.load()<<"/"<<scissor_fixes.load();return o.str();}
bool culler_available(){return caveHook.load()&&!cullerQuarantine.load();}
std::string culler_metrics(){std::ostringstream o;
 o<<" terrain_atlas_hook="<<terrain_pack_hook.load()<<" terrain_atlas_proof="<<terrain_pack_proof.load()<<" terrain_atlas_calls="<<terrain_calls.load()<<" terrain_atlas_named="<<terrain_named.load()<<" terrain_atlas_skips="<<terrain_skips.load()<<" terrain_atlas_replans="<<terrain_replans.load()<<" terrain_atlas_reduced="<<terrain_reduced.load()<<" terrain_atlas_restored="<<terrain_restored.load()<<" terrain_atlas_unverified="<<terrain_unverified.load()<<" terrain_atlas_before_w="<<terrain_before_w.load()<<" terrain_atlas_before_h="<<terrain_before_h.load()<<" terrain_atlas_after_w="<<terrain_after_w.load()<<" terrain_atlas_after_h="<<terrain_after_h.load()<<" terrain_atlas_before_mips="<<terrain_before_mips.load()<<" terrain_atlas_after_mips="<<terrain_after_mips.load()<<" terrain_atlas_shift="<<terrain_shift.load()<<" terrain_atlas_cap="<<terrain_cap.load()<<" terrain_atlas_before_area="<<terrain_before_area.load()<<" terrain_atlas_after_area="<<terrain_after_area.load()<<" terrain_atlas_before_bytes="<<terrain_before_bytes.load()<<" terrain_atlas_after_bytes="<<terrain_after_bytes.load()<<" terrain_atlas_gpu_verified=0 ";
 o<<" texture_sample_enabled="<<texture_enabled.load()<<" texture_sample_attempts="<<sample_attempts.load()<<" texture_sample_attempts_world="<<sample_attempts_world.load()<<" texture_sample_copied_bytes="<<sample_copied_bytes.load()<<" texture_sample_reduced="<<sample_reduced.load()<<" texture_sample_reduced_world="<<sample_reduced_world.load()<<" texture_sample_source_bytes="<<sample_source_bytes.load()<<" texture_sample_output_bytes="<<sample_output_bytes.load()<<" texture_sample_read_fail="<<sample_read_fail.load()<<" texture_sample_alpha_reject="<<sample_alpha_reject.load()<<" texture_sample_alloc_fail="<<sample_alloc_fail.load()<<" texture_sample_other_reject="<<sample_other_reject.load()<<" texture_sample_original_queue_accepted="<<sample_queue_accepted.load()<<" texture_sample_original_queue_rejected="<<sample_queue_rejected.load()<<" texture_sample_cpu_ns="<<sample_cpu_ns.load()<<" texture_gpu_reduced=0 texture_terrain_certified="<<terrain_named.load()<<" ";
 o<<" visibility_dispatch_hook="<<visibility_dispatch_hook.load()<<" visibility_dispatch_calls="<<vis_calls.load()<<" visibility_samples="<<vis_samples.load()<<" visibility_null="<<vis_null.load()<<" visibility_read_fail="<<vis_read_fail.load()<<" visibility_valid_bounds="<<vis_valid_bounds.load()<<" visibility_position_disagree="<<vis_position_disagree.load()<<" visibility_camera_same="<<vis_camera_same.load()<<" visibility_camera_unknown="<<vis_camera_unknown.load()<<" visibility_kept="<<vis_kept.load()<<" visibility_block_bridge=0 visibility_world_opacity_bridge=0 visibility_early_skips=0 ";
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 o<<" fbo_static_proof="<<fbo_static_proof.load()<<" fbo_cache_requested="<<fbo_cache_requested()<<" fbo_cache_quarantine="<<fbo_cache_quarantine.load()<<" fbo_cache_hits="<<fbo_cache_hits.load()<<" fbo_driver_queries="<<fbo_driver_queries.load()<<" fbo_cache_confirmations="<<fbo_cache_confirmations.load()<<" fbo_audit_mask="<<fbo_audit_mask.load()<<" fbo_bind_calls="<<fbo_bind_calls.load()<<" fbo_delete_calls="<<fbo_delete_calls.load()<<" fbo_matches="<<fbo_matches.load()<<" fbo_mismatches="<<fbo_mismatches.load()<<" fbo_unknown="<<fbo_unknown.load()<<" fbo_authoritative=0 ";
 o<<" graphics_audit_enabled="<<(graphics_audit_epoch.token()&1u)<<" fbo_query_samples="<<fbo_query_samples.load()<<" fbo_query_ns="<<fbo_query_ns.load()<<" resource_audit_mask="<<resource_audit_mask.load()<<" tex_image_requests="<<tex_image_requests.load()<<" tex_sub_requests="<<tex_sub_requests.load()<<" tex_delete_requests="<<tex_delete_requests.load()<<" tex_attach_requests="<<tex_attach_requests.load()<<" program_use_requests="<<program_use_requests.load()<<" tex_image_requested_pixels="<<tex_image_area.load()<<" tex_sub_requested_pixels="<<tex_sub_area.load()<<" tex_null_data_requests="<<tex_null_data_requests.load()<<" ";
#endif
for(unsigned i=0;i<actor_type_samples.size();++i){auto v=actor_type_samples[i].load();if(v)o<<" entity_type_sample"<<i<<"="<<int32_t(v>>32)<<":"<<uint32_t(v);}o<<" entity_type_sample_overflow="<<actor_type_sample_overflow.load();for(unsigned i=0;i<texture_shape_samples.size();++i){auto v=texture_shape_samples[i].load();if(v)o<<" tex_shape"<<i<<"="<<(v&65535)<<":"<<((v>>16)&65535)<<":"<<((v>>32)&255)<<":"<<((v>>40)&255)<<":"<<((v>>48)&255)<<":"<<(v>>56);}o<<" native_probe_state="<<native_probe_state.load()<<" native_probe_attempts="<<native_probe_attempts.load()<<" native_build_id=";constexpr char hex[]="0123456789abcdef";unsigned n=observed_build_size.load();if(!n)o<<"unknown";else for(unsigned j=0;j<n;++j){auto v=observed_build[j].load();o<<hex[v>>4]<<hex[v&15];}o<<" culler_build_match="<<build_match.load()<<" culler_hook_mask="<<cullerHookMask.load()<<" culler_proof="<<factoryProof.load()<<" culler_calls="<<cullerCalls.load()<<" culler_routes="<<cullerRouted.load()<<" culler_verified="<<cullerRoutedVerified.load()<<" culler_already="<<cullerAlreadyVerified.load()<<" culler_rejected="<<cullerResultRejected.load()<<" culler_quarantine="<<cullerQuarantine.load()<<" culler_last_native="<<lastNativeMode.load()<<" culler_last_actual="<<lastActualMode.load()<<" culler_native_returns="<<culler_native_returns.load()<<" entity_identity_mask="<<entity_identity_mask.load()<<" entity_culling="<<(actor_distance_ready.load()?"experimental":"unresolved")<<" entity_radius="<<entity_radius.load()<<" entity_candidates="<<actor_candidates.load()<<" entity_distance_verified="<<actor_distance_verified.load()<<" entity_render_skips="<<actor_skips.load()<<" entity_read_fail="<<actor_read_fail.load()<<" entity_type_reject="<<actor_type_reject.load()<<" entity_player_protected="<<actor_player_protected.load()<<" entity_category_rejected="<<actor_category_rejected.load()<<" entity_category_accepted="<<actor_category_accepted.load()<<" entity_category_read_failed="<<actor_category_read_failed.load()<<" entity_submit_hook="<<actor_submit_hook.load()<<" entity_submit_calls="<<actor_submit_calls.load()<<" entity_alt_calls="<<actor_alt_calls.load()<<" entity_alt_skips="<<actor_alt_skips.load()<<" entity_far_pass_calls="<<actor_far_pass_calls.load()<<" entity_far_identity_reject="<<actor_far_identity_reject.load()<<" entity_far_site_reject="<<actor_far_site_reject.load()<<" entity_far_no_pass="<<actor_far_no_pass.load()<<" entity_far_native="<<actor_far_native.load()<<" world_camera_hook="<<world_camera_hook.load()<<" world_camera_captures="<<world_camera_captures.load()<<" entity_world_context_match="<<actor_world_context_match.load()<<" entity_world_context_reject="<<actor_world_context_reject.load()<<" entity_cross_context="<<actor_cross_context.load()<<" entity_no_world_snapshot="<<actor_no_world_snapshot.load()<<" entity_camera_conflicts="<<camera_conflicts.load()<<" entity_zombie_checks="<<actor_zombie_checks.load()<<" entity_zombie_skips="<<actor_zombie_skips.load()<<" entity_bounds_checked="<<actor_bounds_checked.load()<<" entity_bounds_rejected="<<actor_bounds_rejected.load()<<" entity_bounds_near="<<actor_bounds_near.load()<<" entity_camera_busy="<<actor_camera_busy.load()<<" entity_pass_reads_avoided="<<actor_pass_reads_avoided.load()<<" entity_stale_scope="<<actor_stale_scope.load()<<" world_render_camera_hook="<<world_render_hook.load()<<" world_render_camera_captures="<<frame_camera_captures.load()<<" world_render_camera_rejects="<<frame_camera_rejects.load()<<" entity_frame_camera_used="<<actor_frame_camera_used.load()<<" entity_frame_camera_missing="<<actor_frame_camera_missing.load()<<" entity_frame_camera_disagree="<<actor_frame_camera_disagree.load()<<" entity_frame_camera_far="<<actor_frame_camera_far.load()<<" entity_target_only_reject="<<actor_target_only_reject.load()<<" entity_near="<<actor_near.load()<<" entity_invalid_distance="<<actor_invalid_distance.load()<<" entity_max_distance_mm="<<actor_max_distance_mm.load()<<" entity_packet_camera="<<actor_packet_camera.load()<<" entity_packet_origin="<<actor_packet_origin.load()<<" entity_packet_world="<<actor_packet_world.load()<<" entity_packet_reject="<<actor_packet_reject.load()<<" entity_submit_other="<<actor_submit_other.load()<<" native_hook_backend_requested="<<backend_requested.load()<<" native_hook_backend="<<backend_effective.load()<<" native_hook_backend_available="<<backend_available.load()<<" native_hook_attempts="<<backend_attempts.load()<<" native_hook_successes="<<backend_successes.load()<<" particle_vertices_omitted="<<particle_vertices_omitted.load()<<" particle_quads_omitted="<<particle_quads_omitted.load()<<" particle_quads_raster="<<particle_quads_raster.load()<<" beacon_segment_candidates="<<beacon_segment_candidates.load()<<" beacon_handle_reject="<<beacon_handle_reject.load()<<" beacon_actor_reject="<<beacon_actor_reject.load()<<" beacon_camera_reject="<<beacon_camera_reject.load()<<" texture_native_tex_proof="<<native_tex_proof.load()<<" texture_native_tex="<<texture_native_tex.load()<<" texture_dds="<<texture_dds.load()<<" texture_other="<<texture_other.load()<<" texture_read_reject="<<texture_read_reject.load()<<" texture_plan_reject="<<texture_plan_reject.load()<<" texture_reject_header="<<texture_reject_reason[1].load()<<" texture_reject_shape="<<texture_reject_reason[2].load()<<" texture_reject_format="<<texture_reject_reason[3].load()<<" texture_reject_single_mip="<<texture_reject_reason[4].load()<<" texture_reject_levels="<<texture_reject_reason[5].load()<<" texture_reject_payload="<<texture_reject_reason[6].load()<<" texture_header_unreadable="<<texture_header_unreadable.load()<<" texture_audit_only=1 texture_outer_invalid="<<tex_outer_invalid.load()<<" texture_payload_invalid="<<tex_payload_invalid.load()<<" texture_payload_external="<<tex_payload_external.load()<<" texture_payload_inline="<<tex_payload_inline.load()<<" texture_external_eligible="<<tex_external_eligible.load()<<" texture_inline_eligible="<<tex_inline_eligible.load()<<" texture_queue_hook="<<texture_queue_hook.load()<<" texture_owned_reject="<<tex_owned_reject.load()<<" texture_nonreplicated="<<tex_nonreplicated.load()<<" texture_alloc_fail="<<tex_alloc_fail.load()<<" texture_queue_ok="<<tex_queue_ok.load()<<" texture_queue_fail="<<tex_queue_fail.load()<<" texture_ledger_full="<<tex_ledger_full.load()<<" texture_ledger_mismatch="<<tex_ledger_mismatch.load()<<" texture_backend_proof="<<texture_backend_proof.load()<<" texture_hook="<<texture_hook.load()<<" texture_enabled="<<texture_enabled.load()<<" texture_candidates="<<texture_candidates.load()<<" texture_eligible="<<texture_eligible.load()<<" texture_trimmed="<<texture_trimmed.load()<<" texture_unverified="<<texture_unverified.load()<<" texture_source_bytes="<<texture_source_bytes.load()<<" beacon_hooks="<<beacon_hooks.load()<<" beacon_enabled="<<beacon_enabled.load()<<" beacon_calls="<<beacon_calls.load()<<" beacon_verified="<<beacon_verified.load()<<" beacon_rejected="<<beacon_rejected.load()<<" beacon_far="<<beacon_far.load()<<" beacon_segments_skipped="<<beacon_segments_skipped.load()<<" live_recreate_bindings="<<live_recreate_bindings.load()<<" live_resize_timeouts="<<live_resize_timeouts.load()<<" live_surface_hooks="<<live_surface_hooks.load()<<" live_surface_bindings="<<live_surface_bindings.load()<<" live_surface_releases="<<live_surface_releases.load()<<" live_resize_calls="<<live_resize_calls.load()<<" live_resize_accepted="<<live_resize_accepted.load()<<" live_resize_failed="<<live_resize_failed.load()<<" live_resize_confirmed="<<live_resize_confirmed.load()<<" raster_lifecycle_hooks="<<raster_lifecycle_hooks.load()<<" raster_context_queries="<<raster_context_queries.load()<<" raster_context_cached="<<raster_context_cached.load()<<" raster_fast_forward="<<raster_fast_forward.load()<<" surface_raster_hooks="<<raster_hooks.load()<<" surface_viewport_fixes="<<viewport_fixes.load()<<" surface_scissor_fixes="<<scissor_fixes.load()<<" surface_raster_offscreen="<<raster_offscreen.load()<<" surface_raster_unconfirmed="<<raster_unconfirmed.load()<<" surface_geometry_hook="<<geometry_hook.load()<<" surface_geometry_events="<<geometry_events.load()<<" surface_geometry_applied="<<geometry_applied.load()<<" surface_geometry_failed="<<geometry_failed.load()<<" surface_geometry_ambiguous="<<geometry_ambiguous.load()<<" surface_geometry_verified="<<geometry_verified.load()<<" surface_geometry_matches="<<geometry_matches.load()<<" surface_native_width="<<requested_w.load()<<" surface_native_height="<<requested_h.load()<<" surface_accepted_width="<<applied_w.load()<<" surface_accepted_height="<<applied_h.load()<<" surface_actual_width="<<egl_w.load()<<" surface_actual_height="<<egl_h.load()<<" native_scale_requested_reads="<<scale_requested_reads.load()<<" native_scale_generation="<<scale_generation.load()<<" native_scale_seen_generation="<<scale_seen_generation.load()<<" actor_render_hook="<<actor_hook.load()<<" actor_render_calls="<<actor_render_calls.load()<<" native_scale_hooks="<<scale_hooks.load()<<" native_scale_request="<<scale_request.load()<<" native_scale_apply_calls="<<scale_apply_calls.load()<<" native_scale_notify_calls="<<scale_notify_calls.load()<<" native_scale_reads="<<scale_reads.load()<<" native_scale_routes="<<scale_routes.load()<<" native_scale_unsupported="<<scale_unsupported.load()<<" native_scale_original="<<scale_native.load()<<" native_scale_effective="<<scale_effective.load()<<" modern_particle_hooks="<<modern2670_hooks.load()<<" modern_particle_calls="<<modern2670_calls.load()<<" modern_particle_centers="<<modern2670_centers.load()<<" modern_particle_far="<<modern2670_far.load()<<" modern_particle_quads="<<modern2670_quads.load()<<" modern_particle_rejected="<<modern2670_rejected.load()<<" particle_distance_raw="<<distance_raw.load()<<" particle_distance_hook="<<distance_hook.load()<<" particle_distance_calls="<<distance_calls.load()<<" particle_distance_skips="<<distance_skips.load()<<" particle_distance_read_fail="<<distance_invalid.load()<<" particle_hooks="<<particle_hooks.load()<<" particle_proof="<<particle_proof.load()<<" particle_pattern_mask="<<particle_pattern_mask.load()<<" particle_edge_mask="<<particle_edge_mask.load()<<" particle_legacy_scopes="<<legacy_scopes.load()<<" particle_modern_scopes="<<modern_scopes.load()<<" particle_groups="<<particle_groups.load()<<" particle_collapsed="<<particle_collapsed.load()<<" particle_unknown_pc="<<particle_unknown.load()<<" particle_sequence_reject="<<particle_sequence_reject.load();return o.str();}
}
