#include "../hud_batch_policy.hpp"
#include "../hud_state_policy.hpp"
#include "../chunk_visibility.hpp"
// Native selector recovered from Osmium main/src/platform/native_phase.cpp.
#include "culler.h"
#include "bbe_chunk_scope.hpp"
#include "bbe_native_emitter.hpp"
#include "../../tools/vita-api/android/semantic_proof.hpp"
#include "client26_safety.hpp"
#include "../visibility_engine.hpp"
#include "../occlusion_policy.hpp"
#include "../mesh_policy.hpp"
#include "../ebe_policy.hpp"
#include "../block_entity_capture.hpp"
#include "../block_entity_geometry_capture.hpp"
#include "../block_entity_instance_capture.hpp"
#include "../block_entity_write_dedup.hpp"
#include "../particle_policy.hpp"
#include "../particle_distance.hpp"
#include "../client_render_policy.hpp"
#include <memory>
#include <cstdio>
#include <cstddef>
#include <chrono>
#include <algorithm>
#include <new>
#include <cmath>
#include "phase_policy.h"
#include "native_options_policy.h"
#include "storage.h"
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
#define OSMIUM_RELEASE_INFO(...) ((void)0)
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
ActorSubmit actor_submit_orig=nullptr,actor_submit_alt_orig=nullptr,actor_draw_orig=nullptr;
using ActorDrawAlt=void(*)(void*,void*,void*,void*,void*,uint32_t,uint32_t);
ActorDrawAlt actor_draw_alt_orig=nullptr;
std::array<std::atomic<uint64_t>,16> actor_type_samples{};
std::atomic<uint64_t> actor_type_sample_overflow{0};
// Encode type and count in a single atomic word, bounded memory, no per-pass allocation.
void record_actor_type(int type){
 uint64_t key=uint64_t(uint32_t(type))<<32;
 for(auto& slot:actor_type_samples){auto old=slot.load(std::memory_order_relaxed);
  if(!old){if(slot.compare_exchange_strong(old,key|1,std::memory_order_relaxed)){OSMIUM_RELEASE_INFO("Osmium","native actor type=%d",type);return;}}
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
struct WorldCamera{void* context=nullptr;void* storage=nullptr;std::array<float,3> eye{},origin{};uint64_t epoch=0;std::chrono::steady_clock::time_point captured{};};
thread_local WorldCamera world_camera;
using WorldRenderFn=void(*)(void*,void*,void*);
WorldRenderFn world_render_orig=nullptr;
std::atomic<bool> world_render_hook{false};
struct FrameCamera{std::array<float,3> eye{},origin{};uint64_t epoch=0;bool valid=false;};
thread_local const FrameCamera* frame_camera=nullptr;
struct VerifiedWorldRenderScope{uint64_t epoch=0;};
thread_local const VerifiedWorldRenderScope* block_world_render_scope=nullptr;
std::atomic<uint64_t> frame_camera_captures{0},frame_camera_rejects{0},actor_frame_camera_used{0},actor_frame_camera_disagree{0},actor_frame_camera_far{0},actor_frame_camera_missing{0},actor_target_only_reject{0};
std::mutex world_camera_mu;
WorldCamera shared_world_camera;
bool shared_camera_ambiguous=false;
// Bounded value-only snapshots; never dereference native pointers from
// another thread. Both producers have exact world-render callsite proofs.
struct CameraStamp{std::array<float,3> eye{},target{};uint64_t epoch=0;std::chrono::steady_clock::time_point time{};};
std::array<CameraStamp,4> camera_history{};
unsigned camera_history_next=0;
std::atomic<uint64_t> camera_shared_used{0},camera_relative_used{0},camera_direct_used{0},camera_basis_rejected{0},camera_history_missing{0};
struct CameraProbe{std::array<float,3> pos{},packet{},live{},world{};unsigned evidence=0;bool valid=false;};
std::mutex camera_probe_mu;
CameraProbe camera_probe_ok,camera_probe_reject;
void publish_world_eye(const std::array<float,3>& eye,const std::array<float,3>& target,uint64_t epoch){
 if(osmium::native_actor_squared(eye,target)<0)return;
 std::lock_guard lock(world_camera_mu);
 camera_history[camera_history_next++%camera_history.size()]={eye,target,epoch,std::chrono::steady_clock::now()};
}

std::atomic<uint64_t> actor_cross_context{0},actor_no_world_snapshot{0},actor_zombie_checks{0},actor_zombie_skips{0},camera_conflicts{0};
std::atomic<bool> actor_bounds_proof{false};
std::atomic<uint64_t> actor_bounds_checked{0},actor_bounds_rejected{0},actor_bounds_near{0},actor_camera_busy{0},actor_pass_reads_avoided{0},actor_stale_scope{0};
struct ActorScope{
 bool passive_fallback=false;
 void* actor=nullptr;void* packet_actor=nullptr;
 std::array<float,3> eye{},packet{};
 bool view_valid=false,shared=false,cull=false,pass_seen=false;
 uint64_t epoch=0;int radius=0;
};
std::atomic<uint64_t> actor_native_mobs{0},actor_native_nonmobs{0},actor_packet_owner_differs{0},actor_native_players{0},actor_unverified_view_passes{0};
std::atomic<uint64_t> actor_actual_sample_count{0};
thread_local ActorScope* actor_scope=nullptr;
using VisibilityDispatch=void(*)(void*,void*,void*,const void*,const void*,uint32_t);
VisibilityDispatch visibility_dispatch_orig=nullptr;
std::atomic<bool> visibility_dispatch_hook{false},visibility_inspector_enabled{false};
std::atomic<uint64_t> vis_calls{0},vis_samples{0},vis_null{0},vis_read_fail{0},vis_valid_bounds{0},vis_position_disagree{0},vis_camera_same{0},vis_camera_unknown{0},vis_kept{0},vis_log_lines{0};
using PlayerPredicate=bool(*)(void*);
PlayerPredicate actor_is_player=nullptr;
using NativeType=int(*)(void*);
std::atomic<NativeType> dispatch_type{nullptr};
std::atomic<uint64_t> passive_matches{0},passive_skips{0},unknown_far{0};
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
// Alpha 36: the UI producer has no EGL context. Use only verified caller
// sites on the real GLES backend; cache per thread/context/presentation.
std::atomic<bool> hud_perf_requested{false},hud_quarantined{false},hud_scissor_proof{false};
std::atomic<unsigned> hud_hooks{0};
std::atomic<uint64_t> hud_scene_calls{0},hud_stage_calls{0},hud_icon_calls{0},hud_scene_ns{0},hud_stage_ns{0},
 hud_state_calls{0},hud_state_skips{0},hud_state_audits{0},hud_state_mismatches{0},hud_no_context{0},
 hud_backend_epoch{1},hud_backend_frames{0},hud_scissor_calls{0},hud_scissor_skips{0},hud_scissor_audits{0},hud_scissor_unsupported{0};
std::atomic<unsigned> hud_scissor_capability_reason{0},hud_scissor_version_code{0};
struct HudBackend {
 osmium::HudStatePolicy caps;
 osmium::HudRepeatedValue<std::array<GLint,4>> rect;
 uint64_t epoch=0,generation=0,world=0;
 EGLContext context=EGL_NO_CONTEXT;
 bool scissor_supported=false;
 void clear(){caps.clear();rect.clear();}
};
thread_local HudBackend hud_backend;
void reset_raster_context(){
 hud_backend={};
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
bool hud_running(){return hud_perf_requested.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_relaxed);}
bool hud_scissor_context_supported(){
 // Preserve the conservative guard and record its exact rejection reason.
 const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
 if(!version){hud_scissor_capability_reason.store(1,std::memory_order_relaxed);return false;}
 const std::string_view ver(version);
 if(ver.starts_with("OpenGL ES ")&&ver.size()>12&&ver[10]>='0'&&ver[10]<='9'&&ver[11]=='.'&&ver[12]>='0'&&ver[12]<='9')
  hud_scissor_version_code.store(unsigned(ver[10]-'0')*10u+unsigned(ver[12]-'0'),std::memory_order_relaxed);
 if(!ver.starts_with("OpenGL ES 3.0")&&!ver.starts_with("OpenGL ES 3.1")){
  hud_scissor_capability_reason.store(2,std::memory_order_relaxed);return false;
 }
 GLint n=-1;glGetIntegerv(GL_NUM_EXTENSIONS,&n);
 if(n<0||n>2048){hud_scissor_capability_reason.store(3,std::memory_order_relaxed);return false;}
 for(GLint i=0;i<n;++i){
  const auto* ext=reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,GLuint(i)));
  if(!ext){hud_scissor_capability_reason.store(4,std::memory_order_relaxed);return false;}
  if(std::string_view(ext).find("viewport_array")!=std::string_view::npos){
   hud_scissor_capability_reason.store(5,std::memory_order_relaxed);return false;
  }
 }
 hud_scissor_capability_reason.store(6,std::memory_order_relaxed);
 return true;
}
bool hud_backend_ready(){
 if(!hud_running()||hud_quarantined.load(std::memory_order_relaxed)||raster_lifecycle_hooks.load(std::memory_order_acquire)!=7){hud_backend.clear();return false;}
 auto& state=hud_backend;
 const auto epoch=hud_backend_epoch.load(std::memory_order_acquire),gen=raster_generation.load(std::memory_order_acquire),world=world_epoch.load(std::memory_order_acquire);
 if(state.epoch!=epoch||state.generation!=gen||state.world!=world){
  auto ctx=eglGetCurrentContext();
  const bool changed=ctx!=state.context||gen!=state.generation;
  state.clear();state.epoch=epoch;state.generation=gen;state.world=world;state.context=ctx;
  if(changed)state.scissor_supported=ctx!=EGL_NO_CONTEXT&&hud_scissor_proof.load(std::memory_order_acquire)&&hud_scissor_context_supported();
  if(ctx!=EGL_NO_CONTEXT)hud_backend_frames.fetch_add(1,std::memory_order_relaxed);
 }
 if(state.context==EGL_NO_CONTEXT){hud_no_context.fetch_add(1,std::memory_order_relaxed);return false;}
 return true;
}
bool hud_backend_current(){
 return hud_running()&&!hud_quarantined.load(std::memory_order_relaxed)&&hud_backend.epoch==hud_backend_epoch.load(std::memory_order_acquire)&&hud_backend.generation==raster_generation.load(std::memory_order_acquire)&&hud_backend.world==world_epoch.load(std::memory_order_acquire);
}
void hud_scissor_forward(GLint x,GLint y,GLsizei w,GLsizei h,bool proven){
 if(!scissor_original)return;
 auto& r=hud_backend.rect;
 if(!proven||!hud_scissor_proof.load(std::memory_order_acquire)||w<0||h<0||!hud_backend_ready()){r.clear();scissor_original(x,y,w,h);return;}
 if(!hud_backend.scissor_supported){hud_scissor_unsupported.fetch_add(1,std::memory_order_relaxed);r.clear();scissor_original(x,y,w,h);return;}
 hud_scissor_calls.fetch_add(1,std::memory_order_relaxed);
 const std::array<GLint,4> value{x,y,w,h};
 using A=osmium::HudRepeatedValue<std::array<GLint,4>>::Action;
 auto action=r.action(value);
 if(action==A::Skip&&hud_backend_current()){hud_scissor_skips.fetch_add(1,std::memory_order_relaxed);return;}
 if(action==A::Confirm||action==A::Audit){
  std::array<GLint,4> actual{-1,-1,-1,-1};glGetIntegerv(GL_SCISSOR_BOX,actual.data());
  hud_scissor_audits.fetch_add(1,std::memory_order_relaxed);
  if(actual==value&&hud_backend_current()){r.confirm(true);hud_scissor_skips.fetch_add(1,std::memory_order_relaxed);return;}
  if(actual!=value){hud_state_mismatches.fetch_add(1,std::memory_order_relaxed);if(!hud_quarantined.exchange(true,std::memory_order_acq_rel))__android_log_print(ANDROID_LOG_WARN,"Osmium","HUD backend quarantined: scissor driver mismatch");}
  r.clear();
 }
 scissor_original(x,y,w,h);
}
bool raster_default(uint64_t pair,bool refresh){
 if(!pair||raster_hooks.load(std::memory_order_acquire)!=3)return false;
 auto gen=raster_generation.load(std::memory_order_acquire);auto& r=raster_context;
 bool cached=!refresh&&raster_lifecycle_hooks.load(std::memory_order_acquire)==7&&r.verified&&r.pair==pair&&r.generation==gen;
 if(!cached){
  (void)0;
  auto ctx=eglGetCurrentContext();auto surf=eglGetCurrentSurface(EGL_DRAW);
  if(ctx==EGL_NO_CONTEXT||surf==EGL_NO_SURFACE){reset_raster_context();return false;}
  if(ctx!=r.context||surf!=r.surface||pair!=r.pair||gen!=r.generation){reset_raster_context();r={ctx,surf,pair,gen,false,false};}
  if(!r.verified){
   auto display=eglGetCurrentDisplay();auto actual=osmium::physical_size(pair);EGLint w=0,h=0;
   if(display==EGL_NO_DISPLAY||!eglQuerySurface(display,surf,EGL_WIDTH,&w)||!eglQuerySurface(display,surf,EGL_HEIGHT,&h)||w!=actual.width||h!=actual.height){(void)0;return false;}
   r.verified=true;
  }
 }else (void)0;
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
 if(pair&&client_base&&(pc==client_base+0x135f4714||pc==client_base+0x135f8da8)&&raster_default(pair,true)){
  auto native=osmium::native_size(pair),physical=osmium::physical_size(pair);
  osmium::SurfaceRect r{x,y,w,h};
  // Establish the coordinate domain from an exact full-size viewport.
  // Physical-sized full viewports already match the reduced EGL surface.
  if(osmium::whole_rect(r,native))raster_context.logical=true;
  else if(osmium::whole_rect(r,physical))raster_context.logical=false;
  if(raster_context.logical&&osmium::rect_inside(r,native)){
   auto out=osmium::scale_rect(r,native,physical);if(!osmium::same_rect(r,out))++viewport_fixes;
   viewport_original(out.x,out.y,out.w,out.h);return;
  }
 }
 viewport_original(x,y,w,h);
}
__attribute__((noinline)) void scissor_detour(GLint x,GLint y,GLsizei w,GLsizei h){
 if(!scissor_original)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto pair=raster_size_pair.load(std::memory_order_acquire);
 const bool proven=client_base&&(pc==client_base+0x135f2b2c||pc==client_base+0x135f2b80||pc==client_base+0x135f48dc);
 if(pair&&proven){
  const auto native=osmium::native_size(pair),physical=osmium::physical_size(pair);
  const osmium::SurfaceRect r{x,y,w,h};
  if(raster_context.verified&&raster_context.logical&&
     raster_context.pair==pair&&
     raster_context.generation==raster_generation.load(std::memory_order_acquire)&&
     osmium::rect_inside(r,native)){
   const auto out=osmium::scale_rect(r,native,physical);
   if(!osmium::same_rect(r,out)){
    if(raster_default(pair,false)&&raster_context.logical){
     ++scissor_fixes;
     hud_scissor_forward(out.x,out.y,out.w,out.h,proven);return;
    }
   }else (void)0;
  }else (void)0;
 }
 hud_scissor_forward(x,y,w,h,proven);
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
std::atomic<bool> live_waiting{false};std::atomic<uint64_t> live_recreate_bindings{0},live_resize_timeouts{0};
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
 bool initial=pc==client_base+0x135f9b98,recreated=pc==client_base+0x135fb6d0;
 if(result==EGL_NO_SURFACE||!window||(!initial&&!recreated)||!window_acquire||!window_release||!live_surface_hooks.load())return result;
 if(initial&&(old.identity!=window||old.input_w<=0||old.input_h<=0))return result;
 std::lock_guard lock(surface_mu);release_binding_locked();window_acquire(window);
 if(initial)binding={d,result,window,old.input_w,old.input_h,old.format,old.output_w,old.output_h,scale_seen_generation.load(),false};
 else{binding={d,result,window};++live_recreate_bindings;}++live_surface_bindings;
 OSMIUM_RELEASE_INFO("Osmium","live surface bound egl=%p window=%p native=%dx%d",result,window,old.input_w,old.input_h);
 return result;
}
__attribute__((noinline)) int32_t geometry_detour(ANativeWindow* window,int32_t w,int32_t h,int32_t format){
 if(!geometry_original)return -EINVAL;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(!window||!client_base||(pc!=client_base+0x135f9b74&&pc!=client_base+0x135fb730))return geometry_original(window,w,h,format);
 std::lock_guard lock(surface_mu);
 ++geometry_events;
 auto gen=scale_generation.load(std::memory_order_acquire);
 int want=scale_available()?scale_request.load(std::memory_order_relaxed):0;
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
   OSMIUM_RELEASE_INFO("Osmium","surface geometry native=%dx%d accepted=%dx%d scale=%d caller=%p",w,h,out.width,out.height,want,reinterpret_cast<void*>(pc));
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
 if(entity_radius.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_acquire)&&self&&screen&&view&&(pc==client_base+0x92ad0dc||pc==client_base+0x92ad16c)){
  void* renderer=nullptr;std::array<float,6> coords{};
  if(read(self,0x440,renderer)&&renderer&&read(renderer,0x61c,coords)){
   std::copy_n(coords.begin(),3,frame.eye.begin());
   std::copy_n(coords.begin()+3,3,frame.origin.begin());
   frame.epoch=world_epoch.load(std::memory_order_acquire);
   frame.valid=osmium::native_actor_squared(frame.eye,frame.origin)>=0;
  }
  if(frame.valid){++frame_camera_captures;}else ++frame_camera_rejects;
 }
 // The verified world-render caller is the only scope in which the
 // Block Entity writer optimization may replace the native helper.
 const bool verified_world_call=client_world.load(std::memory_order_acquire)&&self&&screen&&view&&
  (pc==client_base+0x92ad0dc||pc==client_base+0x92ad16c);
 VerifiedWorldRenderScope world_scope{world_epoch.load(std::memory_order_acquire)};
 auto* previous_world_scope=block_world_render_scope;
 struct RestoreWorldScope{const VerifiedWorldRenderScope* prev;~RestoreWorldScope(){block_world_render_scope=prev;}} restore_world{previous_world_scope};
 block_world_render_scope=verified_world_call?&world_scope:nullptr;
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
 // Only these two native world callsites populate the camera eye.
 // Unknown callers invalidate the thread-local fallback instead of
 // reusing an eye from menus or another view.
 if(pc!=client_base+0xad9b048&&pc!=client_base+0xadb5c6c){world_camera={};return;}
 void* storage=nullptr;std::array<float,3> eye{},origin{};
 if(!read(context,0xa8,storage)||!storage||!read(storage,0x2c,eye)||!read(value,12,origin)||
    osmium::native_actor_squared(eye,eye)<0||osmium::native_actor_squared(origin,origin)<0){world_camera={};return;}
 world_camera={context,storage,eye,origin,world_epoch.load(std::memory_order_acquire),std::chrono::steady_clock::now()};
 publish_world_eye(eye,origin,world_camera.epoch);++world_camera_captures;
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
      OSMIUM_RELEASE_INFO("Osmium","visibility sample=%llu epoch=%llu category=%u pos=(%.2f,%.2f,%.2f) box=(%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f) same_context=%d decision=keep",
       static_cast<unsigned long long>(id),static_cast<unsigned long long>(epoch),category,
       double(pos[0]),double(pos[1]),double(pos[2]),double(box[0]),double(box[1]),double(box[2]),double(box[3]),double(box[4]),double(box[5]),int(same));
    }else vis_read_fail.fetch_add(1,std::memory_order_relaxed);
   }
  }
 }
 visibility_dispatch_orig(self,context,actor,arg3,arg4,flags);
}
std::atomic<uint64_t> early_skip24{0},early_skip48{0},early_no_frame{0},early_invalid{0},early_forward{0};
void evaluate_native_actor(ActorScope&,void*);
void actor_render_observe(void* self,void* context,void* data){
 if(!actor_render_orig)return;
 const int radius=entity_radius.load(std::memory_order_relaxed);
 if(!radius||!actor_distance_ready.load(std::memory_order_acquire)||!client_world.load(std::memory_order_acquire)||!self||!context||!data){
  actor_render_orig(self,context,data);return;
 }
 ++actor_render_calls;
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 const auto* frame=frame_camera;
 if(!frame||!frame->valid||frame->epoch!=epoch){++early_no_frame;++actor_frame_camera_missing;}
 else{
  ActorScope scope{};
  void* storage=nullptr;
  if(!read(context,0xa8,storage)||!storage||!read(storage,0x2c,scope.eye)||
     !read(data,0,scope.packet_actor)||!scope.packet_actor||!actor_is_player){++early_invalid;++actor_read_fail;}
  else if(!osmium::direct_world_eye_matches(scope.eye,frame->eye)){++actor_world_context_reject;++actor_frame_camera_disagree;}
  else{
   ++actor_world_context_match;++camera_direct_used;++actor_frame_camera_used;
   scope.epoch=epoch;scope.radius=radius;scope.view_valid=true;
   evaluate_native_actor(scope,scope.packet_actor);
   // Skip before the per-actor renderer enters any of its paired callbacks.
   if(scope.cull&&scope.actor==scope.packet_actor&&epoch==world_epoch.load(std::memory_order_acquire)&&
      radius==entity_radius.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_acquire)){
    ++actor_skips;
    if(radius==24)++early_skip24;else ++early_skip48;
    return;
   }
  }
 }
 ++early_forward;
 actor_render_orig(self,context,data);
}
std::atomic<uint64_t> detached_calls{0},detached_checked{0},detached_camera_miss{0},detached_skips{0},detached_nonplayers{0},selector_total{0},selector_outside_world{0},draw_attempts{0};
void evaluate_native_actor(ActorScope& s,void* actor){
 s.actor=actor;s.cull=false;
 ++actor_candidates;
 if(s.packet_actor&&s.packet_actor!=actor)++actor_packet_owner_differs;
 std::array<void*,2> components{};std::array<float,3> pos{};
 uint32_t categories=0;
 if(!read(actor,0x230,components)||!components[0]||!read(components[0],0,pos)){
  ++actor_read_fail;return;
 }
 const double distance=osmium::native_actor_squared(pos,s.eye);
 if(distance<0){++actor_invalid_distance;return;}
 const auto mm=static_cast<uint64_t>(std::sqrt(distance)*1000.0);
 auto old=actor_max_distance_mm.load();while(mm>old&&!actor_max_distance_mm.compare_exchange_weak(old,mm)){}
 if(!read(actor,0x228,categories)){++actor_category_read_failed;return;}
 const bool mob=osmium::distance_mob_category(categories);
 if(mob)++actor_native_mobs;else ++actor_native_nonmobs;
 // Separate player predicate, evaluated once per actual actor; never
 // suppress a player even if its category includes the mob flag.
 const bool player=actor_is_player&&actor_is_player(actor);
 
 if(player){++actor_native_players;++actor_player_protected;}
 const auto n=actor_actual_sample_count.fetch_add(1)+1;
 if(n==1||(n&255u)==0){
  std::unique_lock lock(camera_probe_mu,std::try_to_lock);
  if(lock.owns_lock()&&frame_camera)camera_probe_ok={pos,{},s.eye,frame_camera->eye,1,true};
 }
 int type=0;
 if(auto getter=dispatch_type.load();getter&&s.packet_actor==actor&&!player){
  type=getter(actor);
  record_actor_type(type);
 }
 const bool fallback=osmium::dispatch_passive_fallback(type,player,mob);
 if(fallback)++passive_matches;
 if(!osmium::exact_distance_limit(distance,s.radius)){++actor_near;return;}
 ++actor_far_native;
 if(!actor_is_player||player||(!mob&&!fallback)){if(!player)++unknown_far;++actor_type_reject;if(!mob)++actor_category_rejected;return;}
 ++actor_category_accepted;
 std::array<float,6> box{};
 const double bound=actor_bounds_proof.load(std::memory_order_relaxed)&&components[1]&&read(components[1],0,box)?
  osmium::bounded_actor_squared(box,pos,s.eye):-1;
 if(bound<0){++actor_bounds_rejected;return;}
 ++actor_bounds_checked;
 // Small margin for the verified cross-thread match and interpolated pose.
 const double threshold=double(s.radius+(s.shared?1:0));
 if(bound<=threshold*threshold){++actor_bounds_near;return;}
 ++actor_distance_verified;s.cull=true;s.passive_fallback=fallback;
}
// Only the world list passes this exact return site. Other callers include previews.
void publish_entity_chunk_camera(const std::array<float,3>&,uint64_t);
using WorldDispatch=void(*)(void*,void*,void*,uint32_t);
WorldDispatch dispatch_original=nullptr;
std::atomic<uint64_t> dispatch_other{0}, dispatch24{0}, dispatch48{0}, dispatch_native{0};
__attribute__((noinline)) void dispatch_world(void* self,void* context,void* actor,uint32_t flags){
 if(!dispatch_original)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 const int radius=entity_radius.load(std::memory_order_relaxed);
 if(pc!=client_base+0xadb6340||flags!=0){++dispatch_other;}
 else if(!radius){++dispatch_native;}
 else if(actor_distance_ready.load(std::memory_order_acquire)&&client_world.load(std::memory_order_acquire)){
  ++actor_render_calls;
  if(radius==24)++dispatch24;else ++dispatch48;
  ActorScope scope{};
  void* storage=nullptr;
  // The world loop fills this context before iterating. Use its own camera
  // even on a worker without the main thread's frame_camera.
  if(!self||!actor||!context||!actor_is_player||!read(context,0xa8,storage)||!storage||
     !read(storage,0x2c,scope.eye)||osmium::native_actor_squared(scope.eye,scope.eye)<0){
   ++early_invalid;
  }else{
   ++camera_direct_used;
   publish_entity_chunk_camera(scope.eye,epoch);
   scope.radius=radius;scope.epoch=epoch;scope.view_valid=true;scope.packet_actor=actor;
   evaluate_native_actor(scope,actor);
   if(scope.cull&&scope.actor==actor&&epoch==world_epoch.load(std::memory_order_acquire)&&
      radius==entity_radius.load(std::memory_order_relaxed)&&client_world.load(std::memory_order_acquire)){
    ++actor_skips;
    if(scope.passive_fallback)++passive_skips;
    if(radius==24)++early_skip24;else ++early_skip48;
    return;
   }
  }
  ++early_forward;
 }
 dispatch_original(self,context,actor,flags);
}
// World render task owns the queue context for this invocation only.
using BatchTask=void(*)(void*);
using BatchAdd=bool(*)(void*,void*,const void*,uint32_t);
BatchTask batch_task_original=nullptr;
BatchAdd batch_add_original=nullptr;
namespace occ=osmium::occlusion;
std::atomic<bool> occlusion_enabled{false},occlusion_proof{false};
std::atomic<uint64_t> occ_checks{0},occ_models{0},occ_shadows{0},occ_blocks{0},occ_queries{0},occ_unknown{0},occ_cache_hits{0},occ_budget{0};
enum class OccRoute:unsigned{Model,Shadow,Block};
struct OccRouteMetrics{
 std::atomic<uint64_t> checks{0},queries{0},open_hits{0},samples{0},nanoseconds{0};
};
std::array<OccRouteMetrics,3> occ_route{};
std::atomic<uint64_t> occ_open_hits{0};
bool actor_occluded(void*,const std::array<float,3>&,const std::array<float,3>&,const std::array<float,6>&,occ::CellCache&,OccRoute);
bool region_occluded(void*,const std::array<float,3>&,const occ::Bounds&,occ::CellCache&,OccRoute,unsigned query_limit=48);
thread_local occ::OpenCache open_cells;
struct BatchView{void* camera;void* context;uint64_t epoch;mutable occ::CellCache cells{};mutable bool chunk_published=false;};
void publish_entity_chunk_camera(const std::array<float,3>&,uint64_t);
thread_local const BatchView* batch_view=nullptr;
std::atomic<unsigned> batch_mask{0};
std::atomic<uint64_t> batch_calls{0},batch_native{0},batch_invalid{0},batch_24{0},batch_48{0},batch_skip24{0},batch_skip48{0},batch_sheep{0},batch_sheep_skip{0},batch_type_missing{0};
// Read the type component using the verified native accessor's table layout.
// Missing pages/keys/generation or bounded probe exhaustion keep the actor.
int checked_actor_type(void* actor){
 constexpr uint32_t key=0x4f6ba419;
 void* reg=nullptr;uint32_t id=0;
 if(!read(actor,16,reg)||!reg||!read(actor,24,id))return 0;
 std::array<uintptr_t,2> buckets{},entries{};
 if(!read(reg,56,buckets)||!read(reg,80,entries)||!buckets[0]||buckets[1]<=buckets[0]||
    (buckets[1]-buckets[0])%8||!entries[0]||entries[1]<=entries[0]||(entries[1]-entries[0])%32)return 0;
 auto n=(buckets[1]-buckets[0])/8, count=(entries[1]-entries[0])/32;
 if((n&(n-1))||n>1048576||count>1048576)return 0;
 uintptr_t index=0;
 if(!read(reinterpret_cast<void*>(buckets[0]),(key&(n-1))*8,index))return 0;
 void* component=nullptr;
 for(unsigned i=0;i<64&&index<count;++i){
  auto* entry=reinterpret_cast<void*>(entries[0]+index*32);
  uint32_t k=0;
  if(!read(entry,8,k))return 0;
  if(k==key){if(!read(entry,16,component))return 0;break;}
  if(!read(entry,0,index))return 0;
 }
 if(!component)return 0;
 std::array<uintptr_t,2> sparse{};
 if(!read(component,8,sparse)||!sparse[0]||sparse[1]<sparse[0]||(sparse[1]-sparse[0])%8)return 0;
 unsigned page=(id>>11)&127u;void* p=nullptr;uint32_t dense=0;
 if(page>=(sparse[1]-sparse[0])/8||!read(reinterpret_cast<void*>(sparse[0]),page*8,p)||!p||
    !read(p,(id&2047u)*4,dense)||((dense^(id&0xfffc0000u))>262142u))return 0;
 void* pages=nullptr;void* data=nullptr;int type=0;
 if(!read(component,80,pages)||!pages||!read(pages,(dense>>4)&0x3ff8u,data)||!data||!read(data,(dense&127u)*4,type))return 0;
 return type>0?type:0;
}
// Actor-shadow collection is separate from the model batch. Its exact
// status-predicate call site branches past the shadow record on true.
using ShadowPredicate=bool(*)(void*,int);
using ShadowCollection=void(*)();
ShadowPredicate shadow_pred_original=nullptr;
ShadowCollection shadow_collect_original=nullptr;
std::atomic<unsigned> shadow_mask{0};
std::atomic<bool> entity_shadows{true};
std::atomic<uint64_t> shadow_calls{0},shadow_disabled{0},shadow_distance_skips{0},shadow_invalid{0};
struct ShadowView{std::array<float,3> eye{};uint64_t epoch=0;bool valid=false;};
thread_local ShadowView shadow_view;
thread_local occ::CellCache shadow_cells;
extern "C" __attribute__((used,noinline,visibility("hidden"))) uintptr_t osmium_shadow_capture(void* camera){
 shadow_view={};
 if(occlusion_enabled.load(std::memory_order_relaxed))shadow_cells.reset();
 shadow_view.epoch=world_epoch.load(std::memory_order_acquire);
 shadow_view.valid=camera&&read(camera,1564,shadow_view.eye)&&osmium::native_actor_squared(shadow_view.eye,shadow_view.eye)>=0;
 return reinterpret_cast<uintptr_t>(shadow_collect_original);
}
// The native collector returns a non-trivial object via AAPCS64 x8.
// Preserve integer arguments, indirect-result register, and caller LR;
// tail-call the trampoline so the engine's own return/cleanup is unchanged.
#if defined(__aarch64__)
__attribute__((naked)) void shadow_collect(){
 __asm__ volatile(
  "sub sp, sp, #80\n"
  "stp x0,x1,[sp]\n" "stp x2,x3,[sp,#16]\n"
  "stp x4,x5,[sp,#32]\n" "stp x6,x7,[sp,#48]\n"
  "stp x8,x30,[sp,#64]\n"
  "bl osmium_shadow_capture\n" "mov x16,x0\n"
  "ldp x8,x30,[sp,#64]\n" "ldp x6,x7,[sp,#48]\n"
  "ldp x4,x5,[sp,#32]\n" "ldp x2,x3,[sp,#16]\n"
  "ldp x0,x1,[sp]\n" "add sp,sp,#80\n" "br x16\n");
}
#endif
__attribute__((noinline)) bool shadow_pred(void* actor,int flag){
 if(!shadow_pred_original)return false;
 bool native=shadow_pred_original(actor,flag);
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(pc!=client_base+0xad8c03c||flag!=25||shadow_mask.load()!=3||!client_world.load(std::memory_order_acquire))return native;
 ++shadow_calls;
 if(native||!actor)return native;
 if(!entity_shadows.load(std::memory_order_relaxed)){++shadow_disabled;return true;}
 int radius=entity_radius.load(std::memory_order_relaxed);
 const bool occlude=occlusion_enabled.load()&&occlusion_proof.load();
 if(!radius&&!occlude)return native;
 const auto v=shadow_view;
 if(!v.valid||v.epoch!=world_epoch.load(std::memory_order_acquire)||!actor_is_player){++shadow_invalid;return native;}
 std::array<void*,2> comp{};std::array<float,3> pos{};std::array<float,6> bounds{};
 uint32_t category=0;
 if(!read(actor,0x230,comp)||!comp[0]||!comp[1]||!read(comp[0],0,pos)||
    (!occlude&&!osmium::exact_distance_limit(osmium::native_actor_squared(pos,v.eye),radius))||
    !read(actor,0x228,category)||!read(comp[1],0,bounds))return native;
 const int type=checked_actor_type(actor);
 if(!osmium::batch_distance_type(type,actor_is_player(actor),osmium::distance_mob_category(category)))return native;
 if(radius&&osmium::bounded_actor_squared(bounds,pos,v.eye)>double(radius)*radius&&v.epoch==world_epoch.load(std::memory_order_acquire)&&radius==entity_radius.load()){
  ++shadow_distance_skips;return true;
 }
 if(occlude&&osmium::distance_test_actor(type)&&actor_occluded(actor,v.eye,pos,bounds,shadow_cells,OccRoute::Shadow)&&v.epoch==world_epoch.load()&&occlusion_enabled.load()&&client_world.load()){
  ++occ_shadows;return true;
 }
 return native;
}
void batch_task(void* task){
 if(!batch_task_original)return;
 BatchView v{nullptr,nullptr,world_epoch.load(std::memory_order_acquire)};
 std::array<void*,2> pair{};
 if(task&&read(task,0,pair)){v.camera=pair[0];v.context=pair[1];}
 struct Restore{const BatchView* old;~Restore(){batch_view=old;}} guard{batch_view};
 batch_view=v.camera&&v.context?&v:nullptr;
 batch_task_original(task);
}
__attribute__((noinline)) bool batch_add(void* queue,void* actor,const void* renderer,uint32_t flags){
 if(!batch_add_original)return false;
 auto forward=[&]{return batch_add_original(queue,actor,renderer,flags);};
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(pc!=client_base+0xadb6420)return forward();
 ++batch_calls;
 const int radius=entity_radius.load(std::memory_order_relaxed);
 const bool occlude=occlusion_enabled.load()&&occlusion_proof.load();
 if(!radius){++batch_native;if(!occlude)return forward();}
 else if(radius==24)++batch_24;else if(radius==48)++batch_48;else return forward();
 auto* v=batch_view;
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 if(!v||v->epoch!=epoch||!queue||!actor||!renderer||!actor_is_player||
    !actor_distance_ready.load(std::memory_order_acquire)||batch_mask.load()!=3||!client_world.load(std::memory_order_acquire)){
  ++batch_invalid;return forward();
 }
 void* storage=nullptr;std::array<float,3> eye{},expected{},pos{};
 std::array<void*,2> comp{};
 if(!read(v->camera,1564,expected)||!read(v->context,0xa8,storage)||!storage||    !read(storage,0x2c,eye)||!osmium::direct_world_eye_matches(eye,expected)){
  ++batch_invalid;return forward();
 }
 if(!v->chunk_published){v->chunk_published=true;publish_entity_chunk_camera(eye,epoch);}
 if(!read(actor,0x230,comp)||!comp[0]||!comp[1]||!read(comp[0],0,pos)){
  ++batch_invalid;return forward();
 }
 const double dist=osmium::native_actor_squared(pos,eye);
 const bool far=osmium::exact_distance_limit(dist,radius);
 if(!far&&!occlude&&(batch_calls.load()%31)!=1)return forward();
 const int type=checked_actor_type(actor);
 if(!type){++batch_type_missing;return forward();}
 record_actor_type(type);
 if(type==4877)++batch_sheep;
 if(!far&&!occlude)return forward();
 uint32_t category=0;
 if(!read(actor,0x228,category)||!osmium::batch_distance_type(type,actor_is_player(actor),osmium::distance_mob_category(category)))return forward();
 std::array<float,6> bounds{};
 if(!read(comp[1],0,bounds))return forward();
 const double closest=osmium::bounded_actor_squared(bounds,pos,eye);
 if(closest<0||epoch!=world_epoch.load(std::memory_order_acquire)||
    radius!=entity_radius.load(std::memory_order_relaxed)||!client_world.load(std::memory_order_acquire))return forward();
 if(!(far&&closest>double(radius)*radius)){
  if(occlude&&osmium::distance_test_actor(type)&&actor_occluded(actor,eye,pos,bounds,v->cells,OccRoute::Model)&&epoch==world_epoch.load()&&occlusion_enabled.load()&&client_world.load()){
   ++occ_models;++actor_skips;return true;
  }
  return forward();
 }
 // The native caller tests the returned bool. True continues its iteration;
 // false appends to the fallback renderer list. Do not enqueue in either.
 if(radius==24)++batch_skip24;else ++batch_skip48;
 if(type==4877)++batch_sheep_skip;
 ++actor_skips;
 return true;
}
bool detached_view(ActorScope& out){
 const uint64_t epoch=world_epoch.load(std::memory_order_acquire);
 const int radius=entity_radius.load(std::memory_order_relaxed);
 if(!radius||!actor_distance_ready.load(std::memory_order_acquire))return false;
 CameraStamp newest{},previous{};
 {
  std::unique_lock lock(world_camera_mu,std::try_to_lock);
  if(!lock.owns_lock()){++actor_camera_busy;return false;}
  newest=camera_history[(camera_history_next-1u)%camera_history.size()];
  previous=camera_history[(camera_history_next-2u)%camera_history.size()];
 }
 const auto now=std::chrono::steady_clock::now();
 auto age=[&](const CameraStamp& c){return std::chrono::duration_cast<std::chrono::milliseconds>(now-c.time).count();};
 if(!osmium::selector_view_pair(newest.eye,previous.eye,epoch,newest.epoch,previous.epoch,age(newest),age(previous)))return false;
 out.eye=newest.eye;out.epoch=epoch;out.radius=radius;out.shared=true;out.view_valid=true;
 return true;
}
bool skip_actor_pass(void* pass,void* actor,uintptr_t pc,bool alternate,ActorScope& local){
 if(!entity_radius.load(std::memory_order_relaxed))return false;
 ++selector_total;
 if(!client_world.load(std::memory_order_acquire)){++selector_outside_world;return false;}
 auto* s=actor_scope;
 if(!s)++detached_calls;
 ++actor_submit_calls;if(alternate)++actor_alt_calls;
 if(!actor||!pass||!actor_is_player){++actor_far_identity_reject;return false;}
 constexpr uintptr_t normal[]={0x98626c4,0x98626f0,0x986271c,0x9862748,0x9862774};
 constexpr uintptr_t other[]={0x9861d98,0x9861dc4,0x9861df0,0x9861e1c,0x9861e48};
 bool exact=false;
 if(pc>=client_base){
  auto offset=pc-client_base;for(unsigned k=0;k<5;++k)if(offset==(alternate?other[k]:normal[k])){exact=true;break;}
 }
 // Keep pass kinds 5 and 6 and all unknown call sites.
 if(!exact){++actor_submit_other;return false;}
 if(!s){
  if(!detached_view(local)){++detached_camera_miss;return false;}
  s=&local;++detached_checked;
 }
 if(!s->view_valid){++actor_unverified_view_passes;return false;}
 if(s->epoch!=world_epoch.load(std::memory_order_acquire)||s->radius!=entity_radius.load(std::memory_order_relaxed)){++actor_stale_scope;return false;}
 s->pass_seen=true;
 if(s->actor!=actor)evaluate_native_actor(*s,actor);else ++actor_pass_reads_avoided;
 if(s->cull){++actor_far_pass_calls;return true;}
 return false;
}
// The selectors themselves may perform render setup. Preserve their
// execution and arm only the immediately downstream, matching draw call.
struct ActorDrawScope{void* a;void* b;void* pass;void* d;void* actor;bool alt;bool omit;const ActorScope* decision;};
thread_local const ActorDrawScope* actor_draw_scope=nullptr;
struct ActorDrawRestore{const ActorDrawScope* old;~ActorDrawRestore(){actor_draw_scope=old;}};
__attribute__((noinline)) void actor_submit(void* a,void* b,void* pass,void* d,void* actor){
 if(!actor_submit_orig)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 ActorScope local{};
 ActorDrawScope scope{a,b,pass,d,actor,false,skip_actor_pass(pass,actor,pc,false,local),actor_scope?actor_scope:&local};
 ActorDrawRestore restore{actor_draw_scope};actor_draw_scope=&scope;
 actor_submit_orig(a,b,pass,d,actor);
}
__attribute__((noinline)) void actor_submit_alt(void* a,void* b,void* pass,void* d,void* actor){
 if(!actor_submit_alt_orig)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 ActorScope local{};
 ActorDrawScope scope{a,b,pass,d,actor,true,skip_actor_pass(pass,actor,pc,true,local),actor_scope?actor_scope:&local};
 ActorDrawRestore restore{actor_draw_scope};actor_draw_scope=&scope;
 actor_submit_alt_orig(a,b,pass,d,actor);
}
bool omit_actor_draw(void* a,void* b,void* pass,void* d,void* actor,bool alt){
 const auto* s=actor_draw_scope;const auto* outer=s?s->decision:nullptr;
 if(s&&s->omit)++draw_attempts;
 return s&&s->omit&&s->alt==alt&&s->a==a&&s->b==b&&s->pass==pass&&s->d==d&&s->actor==actor&&
  outer&&outer->view_valid&&outer->cull&&outer->actor==actor&&outer->radius==entity_radius.load(std::memory_order_relaxed)&&
  outer->epoch==world_epoch.load(std::memory_order_acquire)&&client_world.load(std::memory_order_acquire);
}
void actor_draw(void* a,void* b,void* pass,void* d,void* actor){
 if(!actor_draw_orig)return;
 if(omit_actor_draw(a,b,pass,d,actor,false)){if(!actor_scope)++detached_skips;++actor_skips;return;}
 actor_draw_orig(a,b,pass,d,actor);
}
void actor_draw_alt(void* a,void* b,void* pass,void* d,void* actor,uint32_t e,uint32_t flags){
 if(!actor_draw_alt_orig)return;
 if(flags==1&&omit_actor_draw(a,b,pass,d,actor,true)){if(!actor_scope)++detached_skips;++actor_skips;++actor_alt_skips;return;}
 actor_draw_alt_orig(a,b,pass,d,actor,e,flags);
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
 // Alpha 19: observation only. Mode 3 -> 1 was not proof of cave
 // visibility and could remove terrain. Always preserve native selection.
 const bool observe=client_world.load(std::memory_order_relaxed);
 if(!observe){original(self,mode);return;}
 ++roleCalls[I];const auto call=cullerCalls.fetch_add(1,std::memory_order_relaxed);
 if(mode<cullerModes.size())cullerModes[mode]++;
 lastNativeMode=mode;lastRequestedMode=mode;
 original(self,mode);++culler_native_returns;
 // Bounded state sampling; do not introduce a native mode override.
 if((call&255)==0){uint8_t actual=255;uintptr_t table=0;if(culler_state(self,actual,table))lastActualMode=actual;}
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
// Native 26.71 world lookup. Exact build + instruction and object layout proof.
// Actor renderer calls getRegion then IConstBlockSource slot 16; another
// native call tests slot 56 before sampling. Only known full opaque blocks
// count, with the complete identifier checked, never simply its hash.
Image occ_image;
using RegionGetter=void*(*)(void*);
using RegionHas=bool(*)(void*,const std::array<int,3>&);
using RegionBlock=const void*(*)(void*,const std::array<int,3>&);
RegionGetter region_getter=nullptr;
struct OpaqueName{const char* text;uint64_t hash;uintptr_t literal;};
constexpr OpaqueName opaque_names[]={
 {"minecraft:stone",0x2727739c84aa7913ULL,0x220c028},
 {"minecraft:cobblestone",0x3e53526998bb823eULL,0x206d342},
 {"minecraft:dirt",0x91be075ce7a8a757ULL,0x215e75c},
 {"minecraft:deepslate",0x133fc7e506a4f9a5ULL,0x204c23c},
 {"minecraft:stone_bricks",0x51525915ef422260ULL,0x20e46d3},
 {"minecraft:oak_planks",0xe3d06af7d13230a5ULL,0x1fe2a4e}
};
bool native_slot(void* object,size_t off,uintptr_t& fn){
 uintptr_t table=0;
 return object&&read(object,0,table)&&contains(occ_image.relro,table,off+8)&&read(reinterpret_cast<void*>(table),off,fn)&&occ_image.executable(fn);
}
// IConstBlockSource vtables are immutable RELRO data in the verified client.
// Resolve the two query slots once per vtable instead of re-reading/verifying
// both slots for every entity AABB. Entries are append-only and process-lived.
struct RegionOpsEntry {
 std::atomic<uintptr_t> table{0};
 std::atomic<uintptr_t> has{0};
 std::atomic<uintptr_t> get{0};
};
std::array<RegionOpsEntry,4> region_ops_cache{};
std::mutex region_ops_cache_mutex;
std::atomic<uint64_t> region_ops_cache_hits{0},region_ops_cache_misses{0},region_ops_cache_rejects{0};
bool resolve_region_ops(void* region,RegionHas& has,RegionBlock& get){
 has=nullptr;get=nullptr;
 uintptr_t table=0;
 if(!region||!read(region,0,table)||!contains(occ_image.relro,table,64)){
  region_ops_cache_rejects.fetch_add(1,std::memory_order_relaxed);return false;
 }
 auto lookup=[&]()->bool{
  for(auto& slot:region_ops_cache){
   if(slot.table.load(std::memory_order_acquire)!=table)continue;
   const auto h=slot.has.load(std::memory_order_relaxed);
   const auto g=slot.get.load(std::memory_order_relaxed);
   if(!h||!g)return false;
   has=reinterpret_cast<RegionHas>(h);
   get=reinterpret_cast<RegionBlock>(g);
   return true;
  }
  return false;
 };
 if(lookup()){
  region_ops_cache_hits.fetch_add(1,std::memory_order_relaxed);return true;
 }
 region_ops_cache_misses.fetch_add(1,std::memory_order_relaxed);
 uintptr_t h=0,g=0;
 if(!read(reinterpret_cast<void*>(table),56,h)||
    !read(reinterpret_cast<void*>(table),16,g)||
    !h||!g||!occ_image.executable(h)||!occ_image.executable(g)){
  region_ops_cache_rejects.fetch_add(1,std::memory_order_relaxed);return false;
 }
 {
  std::lock_guard guard(region_ops_cache_mutex);
  if(lookup()){
   region_ops_cache_hits.fetch_add(1,std::memory_order_relaxed);return true;
  }
  for(auto& slot:region_ops_cache){
   if(slot.table.load(std::memory_order_relaxed)!=0)continue;
   slot.has.store(h,std::memory_order_relaxed);
   slot.get.store(g,std::memory_order_relaxed);
   slot.table.store(table,std::memory_order_release);
   break;
  }
 }
 // If all four slots are occupied, use the freshly validated methods for
 // this call only. Never evict a published entry or retain an object pointer.
 has=reinterpret_cast<RegionHas>(h);
 get=reinterpret_cast<RegionBlock>(g);
 return true;
}
occ::Cell native_cell(void* region,RegionHas has,RegionBlock get,int x,int y,int z){
 if(y< -64||y>319)return occ::Cell::Unknown;
 std::array<int,3> pos{x,y,z};
 if(!has(region,pos))return occ::Cell::Unknown;
 const void* b=get(region,pos);void* legacy=nullptr;
 struct Name{uint64_t hash;std::array<unsigned char,24> storage;uint32_t tag;};
 Name name{};
 if(!b||!read(b,104,legacy)||!legacy||!read(legacy,208,name))return occ::Cell::Unknown;
 for(auto& entry:opaque_names){
  if(name.hash!=entry.hash)continue;
  size_t size=0;uintptr_t data=0;
  if(name.tag==0){
   if(!(name.storage[0]&1)){size=name.storage[0]>>1;if(size>22)return occ::Cell::Unknown;
    return size==std::strlen(entry.text)&&!std::memcmp(name.storage.data()+1,entry.text,size)?occ::Cell::OpaqueFull:occ::Cell::Unknown;}
   std::memcpy(&size,name.storage.data()+8,8);std::memcpy(&data,name.storage.data()+16,8);
  }else if(name.tag==1){std::memcpy(&data,name.storage.data(),8);std::memcpy(&size,name.storage.data()+8,8);}
  else return occ::Cell::Unknown;
  if(size!=std::strlen(entry.text)||!data||size>32)return occ::Cell::Unknown;
  // Read just the verified identifier length; no arbitrary C-string dereference.
  std::array<char,32> bytes{};
  iovec l{bytes.data(),size},r{reinterpret_cast<void*>(data&0x00ffffffffffffffULL),size};
  if(syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)!=static_cast<long>(size)||std::memcmp(bytes.data(),entry.text,size))return occ::Cell::Unknown;
  return occ::Cell::OpaqueFull;
 }
 return occ::Cell::Open;
}
bool region_occluded(void* region,const std::array<float,3>& eye,const occ::Bounds& box,occ::CellCache& cache,OccRoute route,unsigned query_limit){
 if(!occlusion_enabled.load()||!occlusion_proof.load()||!region||!cache.remaining()){++occ_budget;return false;}
 RegionHas has=nullptr;RegionBlock get=nullptr;
 if(!resolve_region_ops(region,has,get)){++occ_unknown;return false;}
 auto& metrics=occ_route[static_cast<unsigned>(route)];
 occ_checks.fetch_add(1,std::memory_order_relaxed);
 // Sample each route independently so the model/BE/shadow costs are distinct.
 const bool sample=(metrics.checks.fetch_add(1,std::memory_order_relaxed)&127u)==0; const auto start=std::chrono::steady_clock::now();
 const uint64_t now=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(start.time_since_epoch()).count());
 open_cells.begin(world_epoch.load(std::memory_order_acquire),now);
 const auto key=reinterpret_cast<uintptr_t>(region);
 uint64_t queries=0,unknown=0,hits=0,budget=0,open_hits=0;
 bool hidden=occ::hidden({eye[0],eye[1],eye[2]},box,[&](int x,int y,int z){
  if(std::abs(double(x)-eye[0])>25||std::abs(double(y)-eye[1])>25||std::abs(double(z)-eye[2])>25)return occ::Cell::Unknown;
  // No cross-call positive entries. The existing scoped cache remains
  // the only place where full opacity can be remembered.
  if(open_cells.contains(key,x,y,z)){++open_hits;return occ::Cell::Open;}
  return cache.lookup(key,x,y,z,[&]{
   ++queries;auto c=native_cell(region,has,get,x,y,z);
   if(c==occ::Cell::Unknown)++unknown;
   open_cells.remember(key,x,y,z,c);
   return c;
  },hits,budget);
 },query_limit);
 auto add=[](std::atomic<uint64_t>& counter,uint64_t n){if(n)counter.fetch_add(n,std::memory_order_relaxed);};
 add(occ_queries,queries);add(occ_unknown,unknown);add(occ_cache_hits,hits);add(occ_budget,budget);add(occ_open_hits,open_hits);
 add(metrics.queries,queries);add(metrics.open_hits,open_hits);
 if(sample){
  add(metrics.samples,1);
  add(metrics.nanoseconds,static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count()));
 }
 return hidden;
}
bool actor_occluded(void* actor,const std::array<float,3>& eye,const std::array<float,3>& pos,const std::array<float,6>& bounds,occ::CellCache& cache,OccRoute route){
 const double distance=osmium::native_actor_squared(pos,eye);
 if(distance<4||distance>32*32||!region_getter||!cache.remaining()||osmium::bounded_actor_squared(bounds,pos,eye)<0)return false;
 occ::Bounds b{};
 for(unsigned j=0;j<3;++j){
  if(bounds[j+3]-bounds[j]>3.0)return false;
  b.lo[j]=bounds[j]-(j==1?1.25:0.85);b.hi[j]=bounds[j+3]+0.85;
 }
 void* holder=nullptr;void* control=nullptr;uintptr_t fn=0;intptr_t count=0;
 if(!read(actor,480,holder)||!read(actor,488,control)||!control||!read(control,8,count)||count<0||!native_slot(holder,112,fn)){++occ_unknown;return false;}
 try{return region_occluded(region_getter(actor),eye,b,cache,route);}catch(...){++occ_unknown;return false;}
}
void install_occlusion2671(const Image& im){
 auto at=[&](uintptr_t a){return im.base+a;};
 constexpr uint32_t pf585cfc[]={0xa9be7bfd,0xa9014ff4,0x910003fd,0xaa0003f3,0xf940f400,0x95095260,0xf940f273,0xaa0003f4,0x91002001,0x92800000,0x9618d537,0xb40000e0,0xf9400268,0xf9403901,0xaa1303e0,0xa9414ff4,0xa8c27bfd,0xd61f0020};
 constexpr uint32_t pa0996c0[]={0x9553b18f,0xaa0003f7,0xaa1503e0,0x9553c1bb,0xaa0003e1,0x9101c3e0,0x95ec6e7a,0xf94002e8,0x9101c3e1,0xaa1703e0,0xf9400908,0xd63f0100,0xf0051568,0x913b6108,0xaa0003f7,0xa9402109,0xf9403400};
 constexpr uint32_t pa11ad2c[]={0x9551abf4,0xf9400008,0x9100b3e1,0xaa0003f6,0xf9400908,0xd63f0100,0xf94036a8,0xf9403409,0xeb08013f};
 constexpr uint32_t pa505784[]={0x9542015e,0xaa0003f6,0x910033e0,0xaa1503e1,0x95dabe4b,0xf94002c8,0x910033e1,0xaa1603e0,0xf9401d08,0xd63f0100,0x36000100};
 constexpr uint32_t p10893a28[]={0xf9403408,0x91034115,0xaa1503e0,0x94b6e836};
 constexpr uint32_t p1364db0c[]={0xf9400000,0xd65f03c0};
 constexpr uint32_t p1365839c[]={0x39400028,0xa940a42a,0xd341fd0b,0x7200011f,0x9a811520,0x9a8a0161,0xd65f03c0,0xa9400420,0xd65f03c0};
 constexpr uint32_t p1364d74c[]={0xf9000001,0xaa0203e0,0x940633b3,0xaa0003e2,0x910003e0,0xaa1303e1,0x94063593,0x3dc003e0,0xf9400be8,0xb900229f,0xf900169f,0x3c808280,0xf9000e88};
 bool ok=words_at(im,at(0xf585cfc),pf585cfc)&&words_at(im,at(0xa0996c0),pa0996c0)&&words_at(im,at(0xa11ad2c),pa11ad2c)&&words_at(im,at(0xa505784),pa505784)&&words_at(im,at(0x10893a28),p10893a28)&&words_at(im,at(0x1364db0c),p1364db0c)&&words_at(im,at(0x1365839c),p1365839c)&&words_at(im,at(0x1364d74c),p1364d74c);
 ok=ok&&particle_edge(im,at(0xa0996c0),at(0xf585cfc))&&particle_edge(im,at(0xa11ad2c),at(0xf585cfc))&&particle_edge(im,at(0xa505784),at(0xf585cfc));
 for(const auto& n:opaque_names){
  bool valid=false;for(auto range:im.ro)if(contains(range,at(n.literal),std::strlen(n.text)+1)&&!std::memcmp(reinterpret_cast<const void*>(at(n.literal)),n.text,std::strlen(n.text)+1))valid=true;
  ok=ok&&valid;
 }
 if(ok){occ_image=im;region_getter=reinterpret_cast<RegionGetter>(at(0xf585cfc));occlusion_proof.store(true,std::memory_order_release);}
 __android_log_print(ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","Occlusion block source address=%p verified=%d; using separately verified batch/shadow hooks",reinterpret_cast<void*>(at(0xf585cfc)),int(ok));
}

// Geometry gate: the original per-block caller supplies an inclusion mask
// by value and an exclusion-mask/cache pair. Both verified consumers test
// these masks BEFORE tessellating faces. Clear inclusion bits for shared
// faces; restore requested solid faces bordering cutout leaves or a leaf
// underside over air in a local copy, leaving native pass selection intact.
// Never remove individual vertices or modify chunk memory after packing.
namespace mp=osmium::mesh;
std::atomic<unsigned> mesh_hooks{0};
std::atomic<bool> mesh_leaves{false},mesh_opaque{false},mesh_native_requested{false};
std::atomic<uint64_t> mesh_calls{0},mesh_valid{0},mesh_rejects{0},mesh_opaque_faces{0},mesh_leaf_faces{0},mesh_neighbors{0},mesh_leaf_candidates{0},mesh_leaf_ground{0},mesh_leaf_family{0},mesh_leaf_cache_edges{0},mesh_leaf_air_shell{0},mesh_leaf_bottom_excluded{0},mesh_leaf_bottom_restored{0},mesh_solid_leaf_restored{0},mesh_grass_restored{0},mesh_logs_restored{0},mesh_reused_bottom{0},mesh_opaque_trials{0};
struct MeshPos{int x,y,z;};
static_assert(sizeof(MeshPos)==12);
using MeshGet=const void*(*)(void*,const MeshPos*);
using MeshNeighbor=MeshPos(*)(const MeshPos*,unsigned,int);
using MeshSmooth=bool(*)(void*,void*,const void*,MeshPos,const void*,const void*,uint64_t,int);
using MeshFlat=bool(*)(void*,void*,const void*,const MeshPos*,const void*,const void*,uint64_t,int);
MeshGet mesh_get=nullptr;
MeshSmooth mesh_smooth_orig=nullptr;MeshFlat mesh_flat_orig=nullptr;
constexpr OpaqueName leaf_names[]={
 {"minecraft:spruce_leaves",0x67aa0b34ad50c7bdULL,0x1ef1124},
 {"minecraft:acacia_leaves",0x35d100021dff2599ULL,0x1f137ee},
 {"minecraft:azalea_leaves",0xec5201eff9101697ULL,0x1f38456},
 {"minecraft:jungle_leaves",0x86c6bcd307e0d696ULL,0x1fc15a8},
 {"minecraft:azalea_leaves_flowered",0xaf4cfa4b653cf22cULL,0x204c108},
 {"minecraft:dark_oak_leaves",0xa35458a938ac3b29ULL,0x204c222},
 {"minecraft:mangrove_leaves",0xbc4184afd5fd88acULL,0x215e7bf},
 {"minecraft:oak_leaves",0x2aa80da8468c3b7aULL,0x2183dc6},
 {"minecraft:birch_leaves",0x52b668a876184019ULL,0x222ce2c},
 {"minecraft:cherry_leaves",0x9501168642cf4e22ULL,0x2296a28}
};
// The existing verified block hashes all match FNV-1, not FNV-1a.
constexpr uint64_t mesh_identifier_hash(const char* str){
 uint64_t h=14695981039346656037ULL;
 for(;*str;++str)h=(h*1099511628211ULL)^static_cast<unsigned char>(*str);
 return h;
}
static_assert(mesh_identifier_hash("minecraft:stone")==0x2727739c84aa7913ULL);
static_assert(mesh_identifier_hash("minecraft:oak_leaves")==0x2aa80da8468c3b7aULL);
// Exact identifiers present in the supplied 26.71 native binary. These
// are only used for visibility restoration, not the opaque mesh whitelist.
constexpr OpaqueName support_ground_names[]={
 {"minecraft:grass_block",mesh_identifier_hash("minecraft:grass_block"),0x23240d5},
 {"minecraft:sand",mesh_identifier_hash("minecraft:sand"),0x1ff3fe4},
 {"minecraft:gravel",mesh_identifier_hash("minecraft:gravel"),0x211b0e5}
};
constexpr OpaqueName support_log_names[]={
 {"minecraft:oak_log",mesh_identifier_hash("minecraft:oak_log"),0x2183ddb},
 {"minecraft:spruce_log",mesh_identifier_hash("minecraft:spruce_log"),0x21a65f0},
 {"minecraft:birch_log",mesh_identifier_hash("minecraft:birch_log"),0x1f9e728},
 {"minecraft:jungle_log",mesh_identifier_hash("minecraft:jungle_log"),0x1ef0eef},
 {"minecraft:acacia_log",mesh_identifier_hash("minecraft:acacia_log"),0x1fe28ba},
 {"minecraft:dark_oak_log",mesh_identifier_hash("minecraft:dark_oak_log"),0x21eaef7},
 {"minecraft:mangrove_log",mesh_identifier_hash("minecraft:mangrove_log"),0x21eaff6},
 {"minecraft:cherry_log",mesh_identifier_hash("minecraft:cherry_log"),0x220bd2f},
 {"minecraft:pale_oak_log",mesh_identifier_hash("minecraft:pale_oak_log"),0x20f841b},
 {"minecraft:oak_wood",mesh_identifier_hash("minecraft:oak_wood"),0x1f13a73},
 {"minecraft:stripped_oak_log",mesh_identifier_hash("minecraft:stripped_oak_log"),0x1fc17a1}
};
struct MeshName{uint64_t hash;std::array<unsigned char,24> storage;uint32_t tag;};
bool mesh_name_matches(const MeshName& name,const OpaqueName& entry,bool check_hash=true){
 if(check_hash&&name.hash!=entry.hash)return false;
 size_t size=0;uintptr_t data=0;
 if(name.tag==0){
  if(!(name.storage[0]&1)){size=name.storage[0]>>1;return size<=22&&size==std::strlen(entry.text)&&!std::memcmp(name.storage.data()+1,entry.text,size);}
  std::memcpy(&size,name.storage.data()+8,8);std::memcpy(&data,name.storage.data()+16,8);
 }else if(name.tag==1){std::memcpy(&data,name.storage.data(),8);std::memcpy(&size,name.storage.data()+8,8);}
 else return false;
 if(!data||size!=std::strlen(entry.text)||size>40)return false;
 std::array<char,40> bytes{};
 iovec l{bytes.data(),size},r{reinterpret_cast<void*>(data&0x00ffffffffffffffULL),size};
 return syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)==static_cast<long>(size)&&!std::memcmp(bytes.data(),entry.text,size);
}
struct MeshClassification {mp::Kind kind=mp::Kind::Other;void* legacy=nullptr;bool air=false;};
MeshClassification classify_mesh(const void* block,bool leaves,bool opaque,bool protect=false,bool check_air=false){
 MeshClassification out;MeshName name{};
 if(!block||!read(block,104,out.legacy)||!out.legacy||!read(out.legacy,208,name))return {};
 if(leaves)for(auto& n:leaf_names)if(mesh_name_matches(name,n)){out.kind=mp::Kind::Leaves;return out;}
 if(opaque||protect)for(auto& n:opaque_names)if(mesh_name_matches(name,n)){out.kind=mp::Kind::FullOpaque;return out;}
 if(protect){
  for(const auto& n:support_ground_names)if(mesh_name_matches(name,n)){out.kind=mp::Kind::SupportGround;return out;}
  for(const auto& n:support_log_names)if(mesh_name_matches(name,n)){out.kind=mp::Kind::SupportLog;return out;}
 }
 if(check_air)out.air=mesh_name_matches(name,{"minecraft:air",mesh_identifier_hash("minecraft:air"),0});
 return out;
}
mp::Kind mesh_kind(const void* block,bool leaves,bool opaque,bool protect=false){
 return classify_mesh(block,leaves,opaque,protect).kind;
}
// The source vtable is in verified RELRO. Read the same three slots
// together, with the original checks and a fallback for partial reads.
// No persistent pointers or cross-world memoization.
bool mesh_cache_guard(const void* cache,std::array<int,3>& origin){
 struct Header{std::array<int,3> origin;uint32_t reserved;void* source;};
 static_assert(offsetof(Header,source)==16&&sizeof(Header)==24);
 Header header{};
 if(!read(cache,8,header))return false;
 origin=header.origin;
 uintptr_t table=0;
 if(!header.source||!read(header.source,0,table)||!contains(occ_image.relro,table,296))return false;
 std::array<uintptr_t,35> slots{};
 if(read(reinterpret_cast<void*>(table),16,slots)){
  const auto selected=mp::source_slots(slots);
  return std::all_of(selected.begin(),selected.end(),[](uintptr_t fn){return occ_image.executable(fn);});
 }
 uintptr_t a=0,b=0,c=0;
 return native_slot(header.source,16,a)&&native_slot(header.source,280,b)&&native_slot(header.source,288,c);
}
MeshPos mesh_adjacent(const MeshPos& pos,unsigned face){
 const auto q=mp::adjacent({pos.x,pos.y,pos.z},face);
 return {q[0],q[1],q[2]};
}
uint64_t mesh_filter(void* self,const void* block,const MeshPos& pos,const void* mask,uint64_t include,std::array<uintptr_t,2>& replacement,bool& replaced){
 const bool leaves=mesh_leaves.load(std::memory_order_relaxed);
 const bool opaque_requested=mesh_opaque.load(std::memory_order_relaxed);
 const bool opaque=opaque_requested&&osmium::chunk::opaque_trial_allowed(mesh_opaque_trials.load(std::memory_order_relaxed),mesh_opaque_faces.load(std::memory_order_relaxed));
 if(opaque_requested&&!opaque&&!leaves)return include;
 if(!(leaves||opaque)||mesh_hooks.load(std::memory_order_acquire)!=3||!client_world.load(std::memory_order_acquire)||!(include&63)||!self||!block||!mask)return include;
 mesh_calls.fetch_add(1,std::memory_order_relaxed);
 const auto classification=classify_mesh(block,leaves,opaque,leaves);
 const auto k=classification.kind;
 if(k==mp::Kind::Other)return include;
 // The native caller constructs the pair on its own stack, with the
 // verified subchunk cache address (self+1656) in the second word.
 std::array<uintptr_t,2> pair{};std::array<int,3> origin{};
 auto* cache=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(self)+1656);
 if(!read(mask,0,pair)||pair[1]!=reinterpret_cast<uintptr_t>(cache)){++mesh_rejects;return include;}
 const bool protect_solid=leaves&&k!=mp::Kind::Leaves;
 if(k==mp::Kind::FullOpaque&&opaque&&(include&~pair[0]&63))mesh_opaque_trials.fetch_add(1,std::memory_order_relaxed);
 if(k!=mp::Kind::Leaves&&!(opaque&&k==mp::Kind::FullOpaque&&(include&~pair[0]&63))&&
    !(protect_solid&&(include&pair[0]&(k==mp::Kind::SupportLog?63:2))))return include;
 if(!mesh_cache_guard(cache,origin)||!mp::proper_cell({pos.x,pos.y,pos.z},origin)){
  ++mesh_rejects;return include;
 }
 // A current-world cache lookup must identify the same block object.
 // Reject previews, mismatching terrain snapshots and custom paths.
 if(mesh_get(cache,&pos)!=block){++mesh_rejects;return include;}
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 uint64_t removed=0,restored_solid=0;unsigned queries=0,leaf_candidates=0,leaf_ground=0,leaf_family=0,leaf_cache_edges=0,leaf_air_shell=0;
 bool bottom_excluded=false,bottom_restored=false;
 const auto leaf_legacy=classification.legacy;
 if(k==mp::Kind::Leaves&&!leaf_legacy){++mesh_rejects;return include;}
 // Classify the lower neighbour once, using the same proven cache.
 // Keep the outward bottom even when the native exclusion mask rejects it
 // over known air; pass selection and all other mask bits are unchanged.
 mp::Support support=mp::Support::ExteriorOrUnknown;
 bool air_below=false,below_cached=false;const void* below_block=nullptr;void* below_legacy=nullptr;
 if(k==mp::Kind::Leaves&&((include&3)!=0)){
  const MeshPos below=mesh_adjacent(pos,0);
  if(mp::proper_cell({below.x,below.y,below.z},origin)){
   below_block=mesh_get(cache,&below);below_cached=true;++queries;
   const auto info=below_block==block?classification:classify_mesh(below_block,true,false,true,true);
   below_legacy=info.legacy;const auto below_kind=info.kind;
   if(below_kind==mp::Kind::Leaves)support=mp::Support::Leaf;
   else{
    air_below=info.air;
    if(air_below||below_kind==mp::Kind::SupportGround||below_kind==mp::Kind::FullOpaque||below_kind==mp::Kind::SupportLog)
     support=mp::Support::VerifiedExterior;
   }
  }
  bottom_excluded=bool((include&1)&&(pair[0]&1));
  bottom_restored=mp::restore_leaf_bottom(include,pair[0],air_below);
 }
 for(unsigned face=0;face<6;++face){
  const auto bit=uint64_t(1)<<face;
  const bool candidate=mp::face_candidate(include,pair[0],face);
  const bool support_candidate=protect_solid&&(include&pair[0]&bit)&&
     mp::solid_leaf_boundary(k,mp::Kind::Leaves,face);
  if(!candidate&&!support_candidate)continue;
  if(k!=mp::Kind::Leaves&&!support_candidate&&!(opaque&&k==mp::Kind::FullOpaque))continue;
  const MeshPos next=mesh_adjacent(pos,face);
  if(!mp::proper_cell({next.x,next.y,next.z},origin)){
   if(k==mp::Kind::Leaves)++leaf_cache_edges;
   continue;
  }
  const bool reuse=face==0&&below_cached;
  const auto* neighbor=reuse?below_block:mesh_get(cache,&next);
  if(reuse)mesh_reused_bottom.fetch_add(1,std::memory_order_relaxed);else ++queries;
  const bool same=neighbor==block;
  if(support_candidate){
   if(!same&&mp::restore_solid_face(include,pair[0],k,mesh_kind(neighbor,true,false),face))restored_solid|=bit;
   continue;
  }
  if(k==mp::Kind::Leaves){
   void* neighbor_legacy=nullptr;
   const bool family=same||(neighbor&&((reuse&&below_legacy)?(below_legacy==leaf_legacy):(read(neighbor,104,neighbor_legacy)&&neighbor_legacy==leaf_legacy)));
   if(!family)continue;
   ++leaf_candidates;
   if(!same)++leaf_family;
   if(mp::leaf_face(face,family,support))removed|=uint64_t(1)<<face;
   else if(air_below)++leaf_air_shell;
   else ++leaf_ground;
  }else{
   const auto other=same?k:mesh_kind(neighbor,false,true);
   if(mp::internal_face(k,other,same,leaves,opaque))removed|=uint64_t(1)<<face;
  }
 }
 if(queries)mesh_neighbors.fetch_add(queries,std::memory_order_relaxed);mesh_valid.fetch_add(1,std::memory_order_relaxed);
 if(epoch!=world_epoch.load(std::memory_order_acquire)||!client_world.load())return include;
 if(k==mp::Kind::Leaves&&!mesh_leaves.load())return include;
 if(k!=mp::Kind::Leaves&&!mesh_opaque.load())removed=0;
 if(!mesh_leaves.load())restored_solid=0;
 if(leaf_candidates)mesh_leaf_candidates.fetch_add(leaf_candidates,std::memory_order_relaxed);if(leaf_ground)mesh_leaf_ground.fetch_add(leaf_ground,std::memory_order_relaxed);if(leaf_family)mesh_leaf_family.fetch_add(leaf_family,std::memory_order_relaxed);if(leaf_cache_edges)mesh_leaf_cache_edges.fetch_add(leaf_cache_edges,std::memory_order_relaxed);
 if(leaf_air_shell)mesh_leaf_air_shell.fetch_add(leaf_air_shell,std::memory_order_relaxed);
 if(bottom_excluded)mesh_leaf_bottom_excluded.fetch_add(1,std::memory_order_relaxed);
 if(bottom_restored)mesh_leaf_bottom_restored.fetch_add(1,std::memory_order_relaxed);
 if(restored_solid||bottom_restored){
  replacement=pair;replacement[0]&=~uintptr_t(restored_solid|(bottom_restored?1:0));replaced=true;
  const auto n=__builtin_popcountll(restored_solid);
  mesh_solid_leaf_restored.fetch_add(n,std::memory_order_relaxed);
  if(k==mp::Kind::SupportGround||k==mp::Kind::FullOpaque)mesh_grass_restored.fetch_add(n,std::memory_order_relaxed);
  if(k==mp::Kind::SupportLog)mesh_logs_restored.fetch_add(n,std::memory_order_relaxed);
 }
 if(removed){const auto n=__builtin_popcountll(removed);if(k==mp::Kind::Leaves)mesh_leaf_faces.fetch_add(n,std::memory_order_relaxed);else mesh_opaque_faces.fetch_add(n,std::memory_order_relaxed);}
 return include&~removed;
}
// Bounded geometric candidates, not merge permission: same exact stone
// state, coplanar adjacent cell and confirmed air on the two outward sides.
// UV/light/material compatibility and the neighbour's actual emission
// remain unproven; leave both faces untouched.
std::atomic<uint64_t> mesh_merge_visits{0},mesh_merge_samples{0},mesh_merge_stone{0},mesh_merge_pairs{0},mesh_merge_cache_rejects{0};
[[maybe_unused]] void mesh_merge_probe(void* self,const void* block,const MeshPos& p,const void* mask,uint64_t include){
 if(!mesh_native_requested.load(std::memory_order_relaxed)||!client_world.load(std::memory_order_relaxed)||mesh_hooks.load(std::memory_order_acquire)!=3||!self||!block||!mask||!(include&63))return;
 if((mesh_merge_visits.fetch_add(1,std::memory_order_relaxed)&255)!=0)return;
 ++mesh_merge_samples;
 void* legacy=nullptr;MeshName name{};
 if(!read(block,104,legacy)||!legacy||!read(legacy,208,name)||!mesh_name_matches(name,opaque_names[0]))return;
 ++mesh_merge_stone;
 std::array<uintptr_t,2> pair{};std::array<int,3> origin{};
 auto* cache=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(self)+1656);
 if(!read(mask,0,pair)||pair[1]!=reinterpret_cast<uintptr_t>(cache)||!mesh_cache_guard(cache,origin)||
  !mp::proper_cell({p.x,p.y,p.z},origin)||mesh_get(cache,&p)!=block){++mesh_merge_cache_rejects;return;}
 const auto inside=[&](const MeshPos& q){return mp::proper_cell({q.x,q.y,q.z},origin);};
 const auto air=[&](const MeshPos& q){return inside(q)&&classify_mesh(mesh_get(cache,&q),false,false,false,true).air;};
 unsigned candidates=0;
 for(unsigned face=0;face<6;++face){
  if(!mp::face_candidate(include,pair[0],face))continue;
  const auto adjacent=mesh_adjacent(p,mp::tangent_face(face));
  if(!inside(adjacent)||mesh_get(cache,&adjacent)!=block)continue;
  if(air(mesh_adjacent(p,face))&&air(mesh_adjacent(adjacent,face)))++candidates;
 }
 if(candidates)mesh_merge_pairs+=candidates;
}
// Observe actual vertex submissions inside a bounded window of terrain
// tessellation. Store only numeric tile values. Never edit live geometry.
ParticleWriter terrain_writer_orig=nullptr;
std::atomic<bool> terrain_writer_ready{false};
std::atomic<uint64_t> audit_windows{0},audit_vertices{0},audit_quads{0},audit_tiles{0},audit_stone{0},audit_pairs{0},audit_repeat{0},audit_seam{0},audit_preview{0},audit_partial{0};
struct TileWindow {
 uint64_t epoch=0,serial=0;
 unsigned size=0,next=0;
 std::array<mp::Tile,64> tiles{};
};
thread_local TileWindow tile_window;
std::atomic<uint64_t> mesh_config_serial{1};
struct TerrainCapture {
 void* tess;const void* block;
 unsigned used=0;int stone=-1;
 std::array<mp::Corner,4> quad{};
};
thread_local TerrainCapture* terrain_capture=nullptr;
struct CaptureScope {
 TerrainCapture* previous=terrain_capture;
 TerrainCapture state;
 CaptureScope(bool eligible,void* tess,const void* block):state{tess,block}{
  terrain_capture=nullptr;
  if(!eligible||!tess||!block||!terrain_writer_ready.load(std::memory_order_relaxed)||!mesh_native_requested.load(std::memory_order_relaxed)||!client_world.load(std::memory_order_relaxed))return;
  auto& w=tile_window;
  const auto epoch=world_epoch.load(),serial=mesh_config_serial.load();
  if(w.epoch!=epoch||w.serial!=serial){w.size=w.next=0;w.epoch=epoch;w.serial=serial;}
  const auto slot=w.next++%4096;
  if(slot==0){w.size=0;++audit_windows;}
  if(slot<256)terrain_capture=&state;
 }
 ~CaptureScope(){if(state.used)++audit_partial;terrain_capture=previous;}
};
void inspect_tile(TerrainCapture& cap){
 ++audit_quads;
 mp::Tile t{};
 if(!mp::tile_from_quad(cap.quad,t))return;
 ++audit_tiles;
 if(cap.stone<0){
  void* legacy=nullptr;MeshName name{};
  cap.stone=read(cap.block,104,legacy)&&legacy&&read(legacy,208,name)&&mesh_name_matches(name,opaque_names[0]);
 }
 if(!cap.stone)return;
 ++audit_stone;
 auto& w=tile_window;
 for(unsigned i=0;i<w.size;++i){
  mp::Rectangle rect{};
  const auto result=mp::preview_join(w.tiles[i],t,rect);
  if(result==mp::Join::Separate)continue;
  ++audit_pairs;
  if(result==mp::Join::Repeat)++audit_repeat;
  else if(result==mp::Join::Seam)++audit_seam;
  else ++audit_preview;
 }
 if(w.size<64)w.tiles[w.size++]=t;
 else w.tiles[(w.next+3*t.axis)%64]=t;
}
__attribute__((noinline)) void terrain_writer(void* tess,float x,float y,float z,float u,float v){
 if(!terrain_writer_orig)return;
 auto* cap=terrain_capture;
 if(cap&&cap->tess==tess){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  if(pc>=client_base+0xa013154&&pc<client_base+0xa01691c){
   ++audit_vertices;cap->quad[cap->used++]={x,y,z,u,v};
   if(cap->used==4){cap->used=0;inspect_tile(*cap);}
  }
 }
 terrain_writer_orig(tess,x,y,z,u,v);
}
[[maybe_unused]] void install_terrain_writer(Hook h,const Image& im){
 constexpr uint32_t entry[]={0x1e2e1005,0x1e2203e6,0x1e2e1006,0x1e252070,0x5400014d,0x1e252090,0x540001ad,0x39465008,0xbd018c06,0x36000208,0x39400008,0xbd019005,0x36000248,0x14000026,0x2f00e406,0x1e202078,0x1e26cc66,0x1e252090,0x54fffeac,0x2f00e403};
 constexpr uint32_t call[]={0x1e204160,0x1e204141,0xaa1303e0,0x1e204182,0x1e204123,0x1e204104,0x94076a85};
 constexpr uint32_t tail[]={0xa941fbfd,0xf94017f3,0x6d40a3e9,0xfc4307ea,0x14000001};
 const auto addr=im.base+0xa1edf54;
 const bool proof=mesh_hooks.load()==3&&words_at(im,addr,entry)&&words_at(im,im.base+0xa013528,call)&&words_at(im,im.base+0xa1ee00c,tail)&&particle_edge(im,im.base+0xa013540,addr);
 const bool applied=proof&&attach(h,addr,terrain_writer,terrain_writer_orig);
 terrain_writer_ready.store(applied);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Terrain UV writer proof=%d address=%p applied=%d",int(proof),reinterpret_cast<void*>(addr),int(applied));
}
std::atomic<bool> pocket_enabled{false}; // opt-in verified terrain submission
__attribute__((noinline)) bool mesh_smooth(void* self,void* tess,const void* block,MeshPos pos,const void* tint,const void* mask,uint64_t include,int arg){
 if(!mesh_smooth_orig)return false;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 alignas(16) std::array<uintptr_t,2> replacement{};bool replaced=false;
 if(pc==occ_image.base+0xa010090&&tess&&mesh_leaves.load(std::memory_order_relaxed))try{if(mesh_leaves.load(std::memory_order_relaxed))include=mesh_filter(self,block,pos,mask,include,replacement,replaced);}catch(...){++mesh_rejects;replaced=false;}

 return mesh_smooth_orig(self,tess,block,pos,tint,replaced?replacement.data():mask,include,arg);
}
__attribute__((noinline)) bool mesh_flat(void* self,void* tess,const void* block,const MeshPos* pos,const void* tint,const void* mask,uint64_t include,int arg){
 if(!mesh_flat_orig)return false;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 MeshPos p{};alignas(16) std::array<uintptr_t,2> replacement{};bool replaced=false;
 if(pc==occ_image.base+0xa0100b4&&tess&&mesh_leaves.load(std::memory_order_relaxed)&&pos&&read(pos,0,p))try{if(mesh_leaves.load(std::memory_order_relaxed))include=mesh_filter(self,block,p,mask,include,replacement,replaced);}catch(...){++mesh_rejects;replaced=false;}

 return mesh_flat_orig(self,tess,block,pos,tint,replaced?replacement.data():mask,include,arg);
}
void install_mesh2671(Hook h,const Image& im){
 auto at=[&](uintptr_t x){return im.base+x;};
 constexpr uint32_t pa00fc14[]={0xd10343ff,0xa9077bfd,0xa9086ffc,0xa90967fa,0xa90a5ff8,0xa90b57f6,0xa90c4ff4,0x9101c3fd,0xd53bd053,0xaa0503f9,0xaa0403f4,0xf9401668,0xaa0303fb,0xaa0003f5,0xaa0203f6,0xaa0103f7,0xf81f83a8};
 constexpr uint32_t pa00fe44[]={0x3941f2a8,0xf9001ffb,0xa93d4fbf,0x37000e08,0x528007e8,0xf81d03a8,0xb4000919,0xf9401fed,0xb9400b2c};
 constexpr uint32_t pa010064[]={0xf9401fe8,0xa9411fe1,0xd10083a5,0xd100c3a6,0xaa1503e0,0xf9400103,0xb9400904,0xb9400fe8,0xaa1303e2,0xb90003e8,0x94000021,0x14000009};
 constexpr uint32_t pa010094[]={0xa9411be1,0xd10083a4,0xf9401fe3,0xb9400fe7,0xd100c3a5,0xaa1503e0,0xaa1303e2,0x94000830,0xf94013f3};
 constexpr uint32_t pa010110[]={0xfc180fea,0x6d0123e9,0xa9027bfd,0xa9036ffc,0xa90467fa,0xa9055ff8,0xa90657f6,0xa9074ff4,0x910083fd,0xd14007ff,0xd10843ff,0xf9001be1,0xd53bd048,0xaa0003f3,0xf90007e8,0xaa0703fb,0xaa0603fa,0xf9401508,0xaa0503f7,0xaa0203f4,0xf81c83a8};
 constexpr uint32_t pa0102b4[]={0x3600027b,0xb400007a,0x39400348,0x37000208,0xaa1403e0};
 constexpr uint32_t pa0107a0[]={0x94000ca3,0xf9401be1,0xaa0003e4,0x910113e3,0xaa1303e0,0xaa1403e2,0x94000a67,0x52800020,0x3608289b,0xb400007a};
 constexpr uint32_t pa012170[]={0x6db733ed,0x6d012beb,0x6d0223e9,0xa9037bfd,0xa9046ffc,0xa90567fa,0xa9065ff8,0xa90757f6,0xa9084ff4,0x9100c3fd,0xd10643ff,0xf9000fe6,0xd53bd048,0xaa0103f4,0xa90023e5,0xaa0003f3,0xaa0203f6,0xf9401508,0x2a0703f8,0xaa0403fc,0xaa0303f7};
 constexpr uint32_t pa0123cc[]={0x3607ff09,0xf94003f4,0xb4000074,0x39400288,0x370003e8,0xaa1b03e0};
 constexpr uint32_t p9ffbf7c[]={0xa9bb7bfd,0xf9000bf9,0xa9025ff8,0xa90357f6,0xa9044ff4,0x910003fd,0xaa0003f4,0xf9400000,0xaa0103f3,0xb4000160,0xb9400268,0xb9400a89,0x6b090108};
 constexpr uint32_t p9ffc02c[]={0x5280320c,0x1b0c7d08,0x5280028c,0x1b0c2128,0x5287d409,0x8b090297,0xb0b0108,0x4b0a0116,0xf876daf9,0xb4000199,0xf9403728};
 constexpr uint32_t p9ffc0d4[]={0xf9400e80,0xaa1303e1,0xf9400008,0xf9400908,0xd63f0100,0xf836dae0};
 constexpr uint32_t p11bb5218[]={0xa9bc7bfd,0xf9000bf7,0xa90257f6,0xa9034ff4,0x910003fd,0xaa0003f4,0xb9400016,0x2a0103e0,0x2a0203f3,0x2a0103f5,0x9457b5df,0x1b135816,0xb9400697,0x2a1503e0,0x9457b5e1,0x1b135c17,0xb9400a94,0x2a1503e0,0x9457b5e3,0x1b135001,0xaa1782c0,0xa9434ff4,0xf9400bf7,0xa94257f6,0xa8c47bfd,0xd65f03c0};
 constexpr uint32_t pa00da30[]={0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9df7,0xf9400668,0xf9000fe0,0xb90023e1,0x910063e1,0xaa0803e0,0x97ffb94a};
 bool ok=occlusion_proof.load()&&words_at(im,at(0xa00fc14),pa00fc14)&&words_at(im,at(0xa00fe44),pa00fe44)&&words_at(im,at(0xa010064),pa010064)&&words_at(im,at(0xa010094),pa010094)&&words_at(im,at(0xa010110),pa010110)&&words_at(im,at(0xa0102b4),pa0102b4)&&words_at(im,at(0xa0107a0),pa0107a0)&&words_at(im,at(0xa012170),pa012170)&&words_at(im,at(0xa0123cc),pa0123cc)&&words_at(im,at(0x9ffbf7c),p9ffbf7c)&&words_at(im,at(0x9ffc02c),p9ffc02c)&&words_at(im,at(0x9ffc0d4),p9ffc0d4)&&words_at(im,at(0x11bb5218),p11bb5218)&&words_at(im,at(0xa00da30),pa00da30);
 ok=ok&&particle_edge(im,at(0xa01008c),at(0xa010110))&&particle_edge(im,at(0xa0100b0),at(0xa012170))&&particle_edge(im,at(0xa00da3c),at(0x11bb5218))&&particle_edge(im,at(0xa00da54),at(0x9ffbf7c));
 for(const auto& n:leaf_names){bool found=false;for(auto r:im.ro)if(contains(r,at(n.literal),std::strlen(n.text)+1)&&!std::memcmp(reinterpret_cast<const void*>(at(n.literal)),n.text,std::strlen(n.text)+1))found=true;ok=ok&&found;}
 const auto support_proof=[&](const auto& names){
  for(const auto& n:names){bool found=false;for(auto r:im.ro)if(contains(r,at(n.literal),std::strlen(n.text)+1)&&!std::memcmp(reinterpret_cast<const void*>(at(n.literal)),n.text,std::strlen(n.text)+1))found=true;if(!found)return false;}return true;
 };
 ok=ok&&support_proof(support_ground_names)&&support_proof(support_log_names);
 if(ok){
  const auto neighbor_fn=reinterpret_cast<MeshNeighbor>(at(0x11bb5218));
  const MeshPos probes[]={{10,20,30},{-40,-64,17},{0,0,0},{31000000,4096,-31000000}};
  for(const auto& probe:probes)for(unsigned face=0;face<6;++face){
   const MeshPos q=neighbor_fn(&probe,face,1), r=mesh_adjacent(probe,face);
   if(q.x!=r.x||q.y!=r.y||q.z!=r.z)ok=false;
  }
  if(ok){mesh_get=reinterpret_cast<MeshGet>(at(0x9ffbf7c));}
 }
 const bool smooth=ok&&attach(h,at(0xa010110),mesh_smooth,mesh_smooth_orig);
 const bool flat=ok&&attach(h,at(0xa012170),mesh_flat,mesh_flat_orig);

 mesh_hooks.store((smooth?1:0)|(flat?2:0),std::memory_order_release);
 __android_log_print(smooth&&flat?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","Fast Leaves/Chunk Mesh proof=%d smooth=%p applied=%d flat=%p applied=%d cache=%p",int(ok),reinterpret_cast<void*>(at(0xa010110)),int(smooth),reinterpret_cast<void*>(at(0xa012170)),int(flat),reinterpret_cast<void*>(at(0x9ffbf7c)));
}

// Chunk Mesh v2: replace a pure geometry coordinate kernel at verified
// native terrain face callsites. No face, vertex, material or index is removed.
// Read the same 12-byte coordinate already consumed by the native routine;
// do not retain native pointers. All other callsites forward unchanged.
std::atomic<bool> mesh_native_quarantined{false};
std::atomic<unsigned> mesh_native_hook{0},mesh_payload_hook{0};
std::atomic<uint64_t> mesh_native_candidates{0},mesh_native_matches{0},mesh_native_mismatches{0},mesh_native_replaced{0},mesh_native_rejected{0},
 mesh_payload_calls{0},mesh_payload_valid{0},mesh_payload_invalid{0},mesh_payload_bytes{0},mesh_payload_records{0},mesh_payload_native_return{0},mesh_payload_16{0},mesh_payload_32{0},mesh_payload_span_reject{0},mesh_payload_range_reject{0},mesh_payload_read_reject{0},mesh_payload_ranges{0},mesh_payload_quad_samples{0},mesh_payload_quad_matches{0},mesh_payload_quad_read_reject{0},mesh_payload_empty{0};
MeshNeighbor mesh_native_orig=nullptr;
constexpr uintptr_t native_mesh_sites[]={0xa00da3c,0xa00db1c,0xa00dc0c,0xa00dc44,0xa00dd80,0xa00e1f0,0xa00e280,0xa00e2d4,0xa00e374};
__attribute__((noinline)) MeshPos mesh_native_neighbor(const MeshPos* p,unsigned face,int distance){
 if(!mesh_native_orig)return {};
 if(!mesh_native_requested.load(std::memory_order_relaxed)||mesh_native_quarantined.load(std::memory_order_acquire)||!client_world.load(std::memory_order_relaxed))
  return mesh_native_orig(p,face,distance);
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 bool scoped=false;for(auto site:native_mesh_sites)if(pc==client_base+site+4){scoped=true;break;}
 if(!scoped)return mesh_native_orig(p,face,distance);
 if(!p||face>=6||distance!=1){++mesh_native_rejected;return mesh_native_orig(p,face,distance);}
 // The original routine dereferences this same live position at entry;
 // memcpy reads only its three coordinate fields and tolerates alignment.
 MeshPos input{};std::memcpy(&input,p,sizeof(input));
 std::array<int,3> result{};
 if(!mp::native_adjacent({input.x,input.y,input.z},face,distance,result)){++mesh_native_rejected;return mesh_native_orig(p,face,distance);}
 const MeshPos local{result[0],result[1],result[2]};
 const auto seq=mesh_native_candidates.fetch_add(1,std::memory_order_relaxed);
 // Validate against native on-device before changing execution, then audit
 // periodically. Return native on any disagreement; quarantine for session.
 if(mesh_native_matches.load(std::memory_order_acquire)<64||(seq&1023)==0){
  const auto original=mesh_native_orig(p,face,distance);
  if(original.x!=local.x||original.y!=local.y||original.z!=local.z){
   ++mesh_native_mismatches;mesh_native_quarantined.store(true,std::memory_order_release);
  }else ++mesh_native_matches;
  return original;
 }
 if(mesh_native_quarantined.load(std::memory_order_acquire))return mesh_native_orig(p,face,distance);
 ++mesh_native_replaced;return local;
}
// Observe the verified native RenderChunk Index Buffer path without editing
// the vector or assuming its record format. Its caller stores the returned
// 64-bit value; preserve all six native parameters and the return value.
using MeshPayload=uint64_t(*)(void*,void*,void*,void*,void*,void*);
MeshPayload mesh_payload_orig=nullptr;
__attribute__((noinline)) uint64_t mesh_payload(void* a,void* b,void* c,void* d,void* e,void* f){
 if(!mesh_payload_orig)return 0;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(pc!=client_base+0x9f5d2d4||!mesh_native_requested.load(std::memory_order_relaxed)||!client_world.load(std::memory_order_relaxed))
  return mesh_payload_orig(a,b,c,d,e,f);
 if((mesh_payload_calls.fetch_add(1,std::memory_order_relaxed)&63)!=0)return mesh_payload_orig(a,b,c,d,e,f);
 // x2 is saved at sp+88; x3 is the separate output object. The
 // previous version accidentally read x3. Native reads the vector at x2+8,
 // index width at x2+408 and 22 start/count pairs at x2+32.
 std::array<uintptr_t,2> span{};unsigned stride=0;uint64_t bytes=0,records=0;
 std::array<mp::IndexRange,22> ranges{};
 bool valid=false;
 if(!read(c,8,span)||!read(c,408,stride)||!read(c,32,ranges))++mesh_payload_read_reject;
 else if((stride!=2&&stride!=4)||!((span[0]==0&&span[1]==0)||mp::payload_span(span[0],span[1],stride,bytes,records)))++mesh_payload_span_reject;
 else{
  valid=std::all_of(ranges.begin(),ranges.end(),[&](auto range){return mp::valid_index_range(range,records);});
  if(!valid)++mesh_payload_range_reject;
 }
 if(valid){
  ++mesh_payload_valid;mesh_payload_bytes+=bytes;mesh_payload_records+=records;
  (stride==2?mesh_payload_16:mesh_payload_32).fetch_add(1,std::memory_order_relaxed);
  if(!records)++mesh_payload_empty;
  bool sampled=false;unsigned count=0;  for(const auto range:ranges){
   if(range.count<=0)continue;
   ++count;
   if(sampled||range.count<6)continue;
   sampled=true;
   const auto offset=static_cast<size_t>(range.start)*stride;
   const auto base=reinterpret_cast<const void*>(span[0]);std::array<uint32_t,6> indices{};
   bool ok=false;
   if(stride==2){std::array<uint16_t,6> small{};ok=read(base,offset,small);if(ok)for(unsigned i=0;i<6;++i)indices[i]=small[i];}
   else ok=read(base,offset,indices);
   if(ok){++mesh_payload_quad_samples;if(mp::quad_index_pattern(indices))++mesh_payload_quad_matches;}else ++mesh_payload_quad_read_reject;
  }
  mesh_payload_ranges+=count;
 }else ++mesh_payload_invalid;
 const auto r=mesh_payload_orig(a,b,c,d,e,f);
 mesh_payload_native_return+=r;return r;
}
void install_mesh_native(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t neighbor[]={0xa9bc7bfd,0xf9000bf7,0xa90257f6,0xa9034ff4,0x910003fd,0xaa0003f4,0xb9400016,0x2a0103e0,0x2a0203f3,0x2a0103f5,0x9457b5df,0x1b135816,0xb9400697,0x2a1503e0,0x9457b5e1,0x1b135c17,0xb9400a94,0x2a1503e0,0x9457b5e3,0x1b135001,0xaa1782c0,0xa9434ff4,0xf9400bf7,0xa94257f6,0xa8c47bfd,0xd65f03c0};
 constexpr uint32_t axes[]={0x12001c08,0x7100151f,0x1a9f17e9,0x7100111f,0x5a9f1120,0xd65f03c0,0x72001c08,0x7100051f,0x1a9f17e8,0x72001c1f,0x5a9f1100,0xd65f03c0,0x12001c08,0x71000d1f,0x1a9f17e9,0x7100091f,0x5a9f1120,0xd65f03c0};
 constexpr uint32_t context[][6]={{0x54004fe1,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9df7,0xf9400668},{0xf9400677,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9dbf,0xf81e83a0},{0xf9400677,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9d83,0xf81e83a0},{0x1400018f,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9d75,0xf81e83a0},{0xf9400677,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9d26,0xf81e83a0},{0x17ffff5c,0xaa1403e0,0x2a1f03e1,0x52800022,0x95ee9c0a,0xf81e83a0},{0xaa1403e0,0x2a1503e1,0x52800022,0x52800037,0x95ee9be6,0xf81e83a0},{0xaa1403e0,0x2a1f03e1,0x52800022,0x52800035,0x95ee9bd1,0xf81e83a0},{0xf9400676,0xaa1403e0,0x2a1503e1,0x52800022,0x95ee9ba9,0xf81e83a0}};
 bool proof=words_at(im,at(0x11bb5218),neighbor)&&words_at(im,at(0x131a29bc),axes)&&
  particle_edge(im,at(0x11bb5240),at(0x131a29bc))&&particle_edge(im,at(0x11bb5250),at(0x131a29d4))&&particle_edge(im,at(0x11bb5260),at(0x131a29ec));
 for(unsigned i=0;i<sizeof(native_mesh_sites)/sizeof(native_mesh_sites[0]);++i)
  proof=proof&&words_at(im,at(native_mesh_sites[i]-16),context[i])&&particle_edge(im,at(native_mesh_sites[i]),at(0x11bb5218));
 if(proof){
  const auto fn=reinterpret_cast<MeshNeighbor>(at(0x11bb5218));
  for(const MeshPos p: {MeshPos{0,0,0},MeshPos{-17,-64,31},MeshPos{31000000,4096,-31000000}})
   for(unsigned face=0;face<6;++face){
    const auto q=fn(&p,face,1),r=mesh_adjacent(p,face);
    if(q.x!=r.x||q.y!=r.y||q.z!=r.z)proof=false;
   }
 }
 const bool applied=proof&&attach(h,at(0x11bb5218),mesh_native_neighbor,mesh_native_orig);
 mesh_native_hook.store(applied,std::memory_order_release);
 constexpr uint32_t payload_entry[]={0xd10743ff,0xa9177bfd,0xa9186ffc,0xa91967fa,0xa91a5ff8,0xa91b57f6,0xa91c4ff4,0x9105c3fd,0xd53bd048,0xf0051237,0x9114e2f7,0xa9050be8,0xaa0003f8,0xaa1703e0,0xf9401508,0xaa0503fa,0xaa0403f5,0xaa0303f3,0xaa0103f6,0xf81f03a8};
 constexpr uint32_t payload_fields[]={0xa940a263,0xb9419a62,0xcb030108,0x9ac20904,0xd0fc1ba5,0x912644a5,0x91006280,0xaa1603e1,0x52800306,0x95df5700,0xb9403701};
 constexpr uint32_t payload_call[]={0x9101e263,0xaa1703e0,0xaa1503e1,0xaa1403e2,0xaa1603e4,0x97fff337,0xf9002a60};
 constexpr uint32_t payload_ret[]={0xcb1602e8,0x9b157d00,0xa95c4ff4,0xa95b57f6,0xa95a5ff8,0xa95967fa,0xa9586ffc,0xa9577bfd,0x910743ff,0xd65f03c0};
 constexpr uint32_t input_recover[]={0xf9402ff3,0xa940a263,0xb9419a62,0xcb030108,0x9ac20904};
 constexpr uint32_t index_loop[]={0x12001d68,0x52800309,0xd10143aa,0x51004508,0x7100151f,0xf9401be8,0x8b0b0d0e,0x1a9f27e8,0x9ba9291b,0xb94005c8,0xa9405f69,0x7100051f};
 constexpr uint32_t index_reads[]={0xb98001c8,0x710009bf,0x8b0802a8,0x54000101,0x78687988,0xa951aec9,0x53027d0a,0xcb09016b,0xeb8b095f,0x54000103,0x1400000f,0xb8687988,0xa951aec9,0x53027d0a,0xcb09016b,0xeb8b095f,0x54000122,0xb86a7929,0x3100053f,0x540000c0,0x12000508,0xb08013c};
 const bool payload_proof=words_at(im,at(0x9f5a080),input_recover)&&words_at(im,at(0x9f5a32c),index_loop)&&words_at(im,at(0x9f5a38c),index_reads)&&words_at(im,at(0x9f59fac),payload_entry)&&words_at(im,at(0x9f5a084),payload_fields)&&
  words_at(im,at(0x9f5d2bc),payload_call)&&words_at(im,at(0x9f5a1a4),payload_ret)&&particle_edge(im,at(0x9f5d2d0),at(0x9f59fac));
 const bool observed=payload_proof&&attach(h,at(0x9f59fac),mesh_payload,mesh_payload_orig);
 mesh_payload_hook.store(observed,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Chunk Mesh v2 kernel proof=%d address=%p applied=%d payload proof=%d address=%p applied=%d",int(proof),reinterpret_cast<void*>(at(0x11bb5218)),int(applied),int(payload_proof),reinterpret_cast<void*>(at(0x9f59fac)),int(observed));
}

// Exact 26.71 native scheduling callsites: observation only, no task or
// visibility result changes. The compiler's observed ABI uses four GPRs
// for the build route, two for the visibility and sort routes.
using ChunkBuild=bool(*)(void*,void*,void*,void*);
using ChunkJob=void(*)(void*,void*);
ChunkBuild chunk_build_orig=nullptr;
ChunkJob chunk_vis_orig=nullptr,chunk_sort_orig=nullptr;
std::atomic<unsigned> chunk_job_hooks{0};
std::atomic<uint64_t> chunk_build_calls{0},chunk_build_ok{0},chunk_build_no{0},chunk_build_samples{0},chunk_build_ns{0},
 chunk_vis_calls{0},chunk_vis_samples{0},chunk_vis_ns{0},chunk_sort_calls{0},chunk_sort_samples{0},chunk_sort_ns{0},
 chunk_section_valid{0},chunk_section_invalid{0},chunk_section_below{0},chunk_section_camera_miss{0},
 chunk_build_section_valid{0},chunk_build_section_invalid{0},chunk_build_camera_valid{0},chunk_build_camera_invalid{0},
 chunk_build_camera_disagree{0},chunk_build_below_ok{0},chunk_build_below_no{0},chunk_camera_busy{0};
std::atomic<bool> chunk_spatial_proof{false};
struct ChunkCameraStamp {std::array<float,3> eye{};uint64_t epoch=0;std::chrono::steady_clock::time_point time{};};
std::mutex chunk_camera_mu;
ChunkCameraStamp chunk_camera,entity_chunk_camera;
std::atomic<uint64_t> chunk_entity_cam_published{0},chunk_entity_cam_used{0},chunk_cam_conflict{0},chunk_scheduler_cam_used{0};
void publish_entity_chunk_camera(const std::array<float,3>& eye,uint64_t epoch){
 if(!osmium::chunk::camera_matches_reference(eye,eye)||epoch!=world_epoch.load(std::memory_order_acquire)||!client_world.load(std::memory_order_acquire))return;
 const auto now=std::chrono::steady_clock::now();
 thread_local ChunkCameraStamp last{};
 if(last.epoch==epoch&&now-last.time<std::chrono::milliseconds(16)&&osmium::direct_world_eye_matches(last.eye,eye))return;
 std::unique_lock lock(chunk_camera_mu,std::try_to_lock);
 if(!lock.owns_lock()){++chunk_camera_busy;return;}
 entity_chunk_camera={eye,epoch,now};last=entity_chunk_camera;++chunk_entity_cam_published;
}
void publish_chunk_camera(const ChunkCameraStamp& stamp){
 std::unique_lock lock(chunk_camera_mu,std::try_to_lock);
 if(lock.owns_lock())chunk_camera=stamp;
 else chunk_camera_busy.fetch_add(1,std::memory_order_relaxed);
}
void observe_chunk_section(void* shared){
 void* object=nullptr;std::array<int,3> p{};
 if(!shared||!read(shared,0,object)||!object||!read(object,20,p)||!osmium::chunk::section_origin(p)){
  chunk_section_invalid.fetch_add(1,std::memory_order_relaxed);return;
 }
 chunk_section_valid.fetch_add(1,std::memory_order_relaxed);
 ChunkCameraStamp cam{},entity{};
 {std::unique_lock lock(chunk_camera_mu,std::try_to_lock);
  if(!lock.owns_lock()){chunk_camera_busy.fetch_add(1,std::memory_order_relaxed);chunk_section_camera_miss.fetch_add(1,std::memory_order_relaxed);return;}
  cam=chunk_camera;entity=entity_chunk_camera;}
 const auto now=std::chrono::steady_clock::now();
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 auto fresh=[&](const ChunkCameraStamp& x){return osmium::chunk::fresh_section_camera(epoch,x.epoch,std::chrono::duration_cast<std::chrono::milliseconds>(now-x.time).count());};
 const bool ef=fresh(entity),sf=fresh(cam);
 if(ef&&sf&&!osmium::chunk::camera_matches_reference(entity.eye,cam.eye)){++chunk_cam_conflict;++chunk_section_camera_miss;return;}
 if(ef){cam=entity;++chunk_entity_cam_used;}else if(sf)++chunk_scheduler_cam_used;
 else{++chunk_section_camera_miss;return;}
 if(osmium::chunk::section_below_eye(p,cam.eye))chunk_section_below.fetch_add(1,std::memory_order_relaxed);
}
bool observe_chunk_build(void* instanced,void* reference,void* camera){
 if(!chunk_spatial_proof.load(std::memory_order_acquire))return false;
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 void* shared=nullptr;std::array<int,3> p{};
 const bool section=instanced&&read(instanced,16,shared)&&shared&&read(shared,20,p)&&osmium::chunk::section_origin(p);
 (section?chunk_build_section_valid:chunk_build_section_invalid).fetch_add(1,std::memory_order_relaxed);
 std::array<float,3> eye{},ref{};
 // x2 is the native scheduling reference used in the section-center distance
 // arithmetic; x3 is the live renderer-camera argument. Compare value copies.
 if(!reference||!camera||!read(reference,0,ref)||!read(camera,1564,eye)){
  chunk_build_camera_invalid.fetch_add(1,std::memory_order_relaxed);publish_chunk_camera({});return false;
 }
 if(!osmium::chunk::camera_matches_reference(eye,ref)||epoch!=world_epoch.load(std::memory_order_acquire)||!client_world.load(std::memory_order_acquire)){
  chunk_build_camera_disagree.fetch_add(1,std::memory_order_relaxed);publish_chunk_camera({});return false;
 }
 chunk_build_camera_valid.fetch_add(1,std::memory_order_relaxed);
 publish_chunk_camera({eye,epoch,std::chrono::steady_clock::now()});
 return section&&osmium::chunk::section_below_eye(p,eye);
}
bool chunk_build(void* a,void* b,void* c,void* d){
 if(!chunk_build_orig)return false;
 if(!client_world.load(std::memory_order_relaxed))return chunk_build_orig(a,b,c,d);
 const bool sample=(chunk_build_calls.fetch_add(1,std::memory_order_relaxed)&31)==0;
 const bool below=sample&&observe_chunk_build(b,c,d);
 const auto start=sample?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
 const bool result=chunk_build_orig(a,b,c,d);
 (result?chunk_build_ok:chunk_build_no).fetch_add(1,std::memory_order_relaxed);
 if(sample){
  chunk_build_samples.fetch_add(1,std::memory_order_relaxed);
  chunk_build_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count(),std::memory_order_relaxed);
  if(below)(result?chunk_build_below_ok:chunk_build_below_no).fetch_add(1,std::memory_order_relaxed);
 }
 return result;
}
void chunk_job(ChunkJob orig,void* a,void* b,std::atomic<uint64_t>& calls,std::atomic<uint64_t>& samples,std::atomic<uint64_t>& ns,bool section){
 if(!orig)return;
 if(!client_world.load(std::memory_order_relaxed)){orig(a,b);return;}
 const bool sample=(calls.fetch_add(1,std::memory_order_relaxed)&31)==0;
 if(sample&&section)observe_chunk_section(b);
 const auto start=sample?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
 orig(a,b);
 if(sample){samples.fetch_add(1,std::memory_order_relaxed);ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count(),std::memory_order_relaxed);}
}
void chunk_visibility_job(void* a,void* b){chunk_job(chunk_vis_orig,a,b,chunk_vis_calls,chunk_vis_samples,chunk_vis_ns,true);}
void chunk_sort_job(void* a,void* b){chunk_job(chunk_sort_orig,a,b,chunk_sort_calls,chunk_sort_samples,chunk_sort_ns,false);}
// The visibility worker constructs a local 41 KiB flood-fill object, then
// invokes a function returning the six-byte connectivity value in x0.
// Only the two exact verified worker callsites are sampled; never alter its result.
using ChunkConnectivity=uint64_t(*)(void*);
ChunkConnectivity chunk_connectivity_orig=nullptr;
std::atomic<bool> chunk_connectivity_hook{false};
std::atomic<uint64_t> chunk_connectivity_calls{0},chunk_connectivity_samples{0},chunk_connectivity_ns{0},
 chunk_connectivity_invalid{0},chunk_connectivity_fallback{0},chunk_connectivity_no_crossings{0},chunk_connectivity_partial{0},
 chunk_connectivity_all_crossings{0},chunk_connectivity_section_valid{0},chunk_connectivity_section_invalid{0};
__attribute__((noinline)) uint64_t chunk_connectivity(void* calc){
 if(!chunk_connectivity_orig)return 0xffffffffffffULL;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if((pc!=client_base+0x9f66594&&pc!=client_base+0x9f663d8)||!client_world.load(std::memory_order_relaxed))return chunk_connectivity_orig(calc);
 const bool sample=(chunk_connectivity_calls.fetch_add(1,std::memory_order_relaxed)&15)==0;
 if(!sample)return chunk_connectivity_orig(calc);
 const auto epoch=world_epoch.load(std::memory_order_acquire);
 std::array<int,3> coords{},origin{};
 const bool section=calc&&read(calc,41008,coords)&&osmium::chunk::section_coordinate_origin(coords,origin);
 const auto start=std::chrono::steady_clock::now();
 const auto value=chunk_connectivity_orig(calc);
 const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
 if(epoch!=world_epoch.load(std::memory_order_acquire)||!client_world.load(std::memory_order_acquire))return value;
 chunk_connectivity_samples.fetch_add(1,std::memory_order_relaxed);
 chunk_connectivity_ns.fetch_add(elapsed,std::memory_order_relaxed);
 (section?chunk_connectivity_section_valid:chunk_connectivity_section_invalid).fetch_add(1,std::memory_order_relaxed);
 using K=osmium::chunk::NativeConnectivity;
 switch(osmium::chunk::native_connectivity(value)){
 case K::Invalid:++chunk_connectivity_invalid;break;
 case K::Fallback:++chunk_connectivity_fallback;break;
 case K::NoCrossings:++chunk_connectivity_no_crossings;break;
 case K::Partial:++chunk_connectivity_partial;break;
 case K::AllCrossings:++chunk_connectivity_all_crossings;break;
 }
 return value;
}
[[maybe_unused]] void install_chunk_connectivity(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t closure[]={0xf004e268,0x91270108,0xa90bffff,0xa9097fff,0xa9365fa8};
 constexpr uint32_t worker[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xd1402bff,0xd10bc3ff,0xd53bd059,0xaa0003f4,0xf9401728,0xf81f03a8,0xf9400800};
 constexpr uint32_t call_normal[]={0x9109c3e0,0x910403e1,0x910363e2,0x97fe83ea,0x9109c3e0,0x97fe840f,0xd360fc08,0xb900dbe0,0x910363e1};
 constexpr uint32_t call[]={0x9109c3e0,0x910403e1,0x910323e2,0x97fe837b,0x9109c3e0,0x97fe83a0,0xd360fc08,0xb900cbe0,0x79019be8};
 constexpr uint32_t constructor[]={0xa9bd7bfd,0xa90157f6,0xa9024ff4,0x910003fd,0xaa0003e8,0xaa0203f3,0xaa0103f4,0xaa0003f5,0x7900081f,0x91402816,0xb900001f,0x2a1f03e1};
 constexpr uint32_t coords[]={0xfd400261,0x6f00e400,0xf90016d4,0xfd001ac1,0xb9400a68,0x3da81aa0,0x3da816a0,0xb9003ac8,0x3da812a0};
 constexpr uint32_t compute[]={0xd10303ff,0xa9067bfd,0xa9076ffc,0xa90867fa,0xa9095ff8,0xa90a57f6,0xa90b4ff4,0x910183fd,0xd53bd048,0x52940509,0xaa0003f3,0xf90003e8};
 constexpr uint32_t cells[]={0xaa1403e0,0x2a1503e1,0x9596fbb5,0x95927480,0x8b150268,0x910006b5,0x12000009,0xf14006bf,0x39008109,0x54fffee1};
 constexpr uint32_t pair[]={0xf85d83aa,0x1ad62328,0x386a6a69,0x2a080128,0x382a6a68,0xb9402be9,0x38786a68,0x2a090108,0x38386a68};
 constexpr uint32_t result[]={0x79400a68,0xb9400269,0xaa088120};
 uintptr_t slot=0;
 const auto vtable=at(0x13ba59c0);
 const bool proof=words_at(im,at(0x9f56c00),closure)&&address_pair(at(0x9f56c00),closure[0],closure[1])==vtable&&
  contains(im.relro,vtable,24)&&read(reinterpret_cast<void*>(vtable),16,slot)&&slot==at(0x9f661a8)&&
  words_at(im,at(0x9f661a8),worker)&&words_at(im,at(0x9f6657c),call)&&words_at(im,at(0x9f663c0),call_normal)&&
  particle_edge(im,at(0x9f663cc),at(0x9f07374))&&particle_edge(im,at(0x9f663d4),at(0x9f07410))&&
  particle_edge(im,at(0x9f663bc),at(0x11bb6dc0))&&particle_edge(im,at(0x9f66578),at(0x11bb6dc0))&&
  particle_edge(im,at(0x9f66588),at(0x9f07374))&&particle_edge(im,at(0x9f66590),at(0x9f07410))&&
  words_at(im,at(0x9f07374),constructor)&&words_at(im,at(0x9f073dc),coords)&&words_at(im,at(0x9f07410),compute)&&
  words_at(im,at(0x9f074a0),cells)&&words_at(im,at(0x9f07d64),pair)&&words_at(im,at(0x9f07df8),result);
 const bool installed=proof&&attach(h,at(0x9f07410),chunk_connectivity,chunk_connectivity_orig);
 chunk_connectivity_hook.store(installed,std::memory_order_release);
 __android_log_print(installed?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","Chunk connectivity worker proof=%d address=%p applied=%d",int(proof),reinterpret_cast<void*>(at(0x9f07410)),int(installed));
}
// Mode-3 path used on-device: the worker calls its native alternate
// visibility rebuild. The result is stored as six bytes at shared+56.
// Keep the original rebuild, including all metadata/dirty-state updates.
using ChunkMode3=void(*)(void*,void*);
ChunkMode3 chunk_mode3_orig=nullptr;
using ChunkFlood=uint64_t(*)(void*);
ChunkFlood chunk_flood_orig=nullptr;
std::atomic<unsigned> chunk_mode3_hooks{0};
std::atomic<uint64_t> chunk_mode3_calls{0},chunk_mode3_samples{0},chunk_mode3_ns{0},chunk_mode3_valid{0},
 chunk_mode3_invalid{0},chunk_mode3_fallback{0},chunk_mode3_no_crossings{0},chunk_mode3_partial{0},chunk_mode3_all{0},
 chunk_flood_calls{0},chunk_closed_probes{0},chunk_closed_candidates{0},chunk_closed_matches{0},chunk_closed_mismatch{0},chunk_closed_fast{0},
 chunk_closed_probe_ns{0},chunk_closed_native_ns{0};
std::atomic<unsigned> chunk_closed_state{0}; // 0 validate, 1 enabled, 2 mismatch, 3 not profitable
__attribute__((noinline)) void chunk_mode3(void* shared,void* source){
 if(!chunk_mode3_orig)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if((pc!=client_base+0x9f663ac&&pc!=client_base+0x9f66488)||!client_world.load(std::memory_order_relaxed)){chunk_mode3_orig(shared,source);return;}
 const bool sample=(chunk_mode3_calls.fetch_add(1,std::memory_order_relaxed)&15)==0;
 const auto start=sample?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
 chunk_mode3_orig(shared,source);
 if(!sample)return;
 ++chunk_mode3_samples;chunk_mode3_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count(),std::memory_order_relaxed);
 std::array<int,3> p{};std::array<uint8_t,6> bytes{};
 if(!shared||!read(shared,20,p)||!osmium::chunk::section_origin(p)||!read(shared,56,bytes)){++chunk_mode3_invalid;return;}
 uint64_t value=0;for(unsigned j=0;j<6;++j)value|=uint64_t(bytes[j])<<(8*j);
 using K=osmium::chunk::NativeConnectivity;
 switch(osmium::chunk::native_connectivity(value)){
 case K::Invalid:++chunk_mode3_invalid;return;
 case K::Fallback:++chunk_mode3_fallback;break;
 case K::NoCrossings:++chunk_mode3_no_crossings;break;
 case K::Partial:++chunk_mode3_partial;break;
 case K::AllCrossings:++chunk_mode3_all;break;
 }
 ++chunk_mode3_valid;
}
struct FloodScratch {int32_t remaining;std::array<uint8_t,4096> cells;};
static_assert(sizeof(FloodScratch)==4100);
[[maybe_unused]] __attribute__((noinline)) uint64_t chunk_flood(void* calc){
 if(!chunk_flood_orig)return 0xffffffffffffULL;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(pc!=client_base+0x9f532ec||!client_world.load(std::memory_order_relaxed)||!calc)return chunk_flood_orig(calc);
 ++chunk_flood_calls;
 if(!mesh_opaque.load(std::memory_order_relaxed))return chunk_flood_orig(calc);
 const auto state=chunk_closed_state.load(std::memory_order_acquire);
 if(state>=2)return chunk_flood_orig(calc);
 const auto start=std::chrono::steady_clock::now();
 FloodScratch input{};
 const bool closed=read(calc,68,input)&&osmium::chunk::closed_native_boundary(input.remaining,input.cells);
 const auto probe=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
 const auto n=chunk_closed_probes.fetch_add(1,std::memory_order_relaxed)+1;
 chunk_closed_probe_ns.fetch_add(probe,std::memory_order_relaxed);
 if(!closed){
  if(state==0&&n>=2048){unsigned expected=0;chunk_closed_state.compare_exchange_strong(expected,3);}
  return chunk_flood_orig(calc);
 }
 // This branch has no native BFS seeds. All six opaque boundaries leave
 // the queue/count/cells unchanged, so return the exact zero mask only
 // after measured live equivalence; periodically audit the original.
 const auto candidate=chunk_closed_candidates.fetch_add(1,std::memory_order_relaxed)+1;
 if(state==1&&candidate%256!=0&&chunk_closed_state.load(std::memory_order_acquire)==1){++chunk_closed_fast;return 0;}
 const auto native_start=std::chrono::steady_clock::now();
 const auto actual=chunk_flood_orig(calc);
 chunk_closed_native_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-native_start).count(),std::memory_order_relaxed);
 FloodScratch after{};
 if(actual!=0||!read(calc,68,after)||after.remaining!=input.remaining||after.cells!=input.cells){
  ++chunk_closed_mismatch;chunk_closed_state.store(2,std::memory_order_release);return actual;
 }
 auto matched=chunk_closed_matches.fetch_add(1,std::memory_order_relaxed)+1;
 if(state==0&&matched>=32&&n>=64){
  unsigned expected=0;
  if(osmium::chunk::closed_shortcut_profitable(n,matched,chunk_closed_probe_ns.load(),chunk_closed_native_ns.load()))
   chunk_closed_state.compare_exchange_strong(expected,1);
  else if(n>=256)chunk_closed_state.compare_exchange_strong(expected,3);
 }
 return actual;
}
void install_chunk_mode3(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t entry[]={0xd10143ff,0xa9027bfd,0xf9001bf5,0xa9044ff4,0x910083fd,0xd53bd054,0xaa0003f3,0x910003e0,0xf9401688,0x910003f5,0xf81f83a8,0x94016353,0x910003e0,0xaa1303e1};
 constexpr uint32_t compare[]={0xaa1303e8,0x39400bea,0x38438d09,0x4a090149,0x721f113f,0xb27f02a9,0x54000321,0x3940e66a,0x39400feb,0x4a0a016a};
 constexpr uint32_t store_words[]={0xb940012b,0x79400929,0x3940fa6c,0xb900010b,0x394003eb,0x2a0a018a,0x79000909,0x394007e8};
 constexpr uint32_t a[]={0x910403e1,0xaa1503e0,0x97fe4f8f,0xaa1503e0},b[]={0x910403e1,0xaa1503e0,0x97fe4f58,0xb0051236};
 constexpr uint32_t flood_entry[]={0xd10203ff,0xa9027bfd,0xa9036ffc,0xa90467fa,0xa9055ff8,0xa90657f6,0xa9074ff4,0x910083fd,0xd53bd054,0xf9401688,0xf81f83a8,0xb9404408,0x713bfd1f,0x5400006d,0x92ffffe0,0x1400010a};
 constexpr uint32_t init[]={0xa9be7bfd,0xa9014ff4,0x910003fd,0xb9401c28,0xf8414029,0xaa0003f3,0x2a1f03e1,0x52820002,0x52820014,0xb9004008,0xf9001c09,0x91012000,0x94eb3413,0xb9004674,0xa9414ff4,0xa8c27bfd};
 constexpr uint32_t flood_call[]={0xaa1503e0,0x97fecdb2,0xd360fc09,0xf94003f5,0x12000368,0xb8002260,0x79000e69,0x39002268};
 constexpr uint32_t flood_return[]={0xf94003e8,0x91000508,0xf100411f,0xf90003e8,0x390033e8,0x54ffe0e1,0x79402be8,0xb94013e9,0xaa088120,0xf9401688};
 const bool mode=words_at(im,at(0x9efa1e4),entry)&&words_at(im,at(0x9efa220),compare)&&words_at(im,at(0x9efa2a0),store_words)&&
  words_at(im,at(0x9f663a0),a)&&words_at(im,at(0x9f6647c),b)&&particle_edge(im,at(0x9f663a8),at(0x9efa1e4))&&particle_edge(im,at(0x9f66484),at(0x9efa1e4))&&particle_edge(im,at(0x9efa21c),at(0x9f52f94));
 const bool flood=mode&&words_at(im,at(0x9f069b0),flood_entry)&&words_at(im,at(0x9f072a0),init)&&words_at(im,at(0x9f532e4),flood_call)&&
  words_at(im,at(0x9f06df0),flood_return)&&particle_edge(im,at(0x9f532e8),at(0x9f069b0))&&particle_edge(im,at(0x9f53050),at(0x9f072a0));
 unsigned mask=0;
 if(mode&&attach(h,at(0x9efa1e4),chunk_mode3,chunk_mode3_orig))mask|=1;
 // Alpha 25: closed-boundary trial failed measured cost; no flood hook.
 (void)flood;
 chunk_mode3_hooks.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Chunk active visibility mode=%d flood=%d hooks=%u",int(mode),int(flood),mask);
}
// BBE foundation: establish the native RenderChunkGeometryBuild scope.
// This is a pass-through hook; it does not alter the mesh or suppress actors.
// Native tessellateInWorld ingress used by ordinary chunk meshing.
using BbeTessellateInWorldFn = bool(*)(void*, void*, const void*, const void*, bool);
BbeTessellateInWorldFn bbe_tessellate_in_world_orig = nullptr;
std::atomic<bool> bbe_tessellate_in_world_ready{false};
std::atomic<uint64_t> bbe_tessellate_in_world_calls{0};
std::atomic<uint64_t> bbe_tessellate_in_world_in_chunk{0};
std::atomic<uint64_t> bbe_tessellate_in_world_outside_chunk{0};

// Resolved only after proving the ARM64 prologue and native callsites.
// This is the routine invoked by NativeEmitter for each procedural cuboid.
osmium::bbe::NativeTessellateBlockFn bbe_native_tessellate_block = nullptr;
std::atomic<bool> bbe_native_tessellate_block_ready{false};

bool bbe_tessellate_in_world(void* block_tessellator,void* tessellator,
                             const void* block,const void* position,bool use_calc_with_cache){
 if(!bbe_tessellate_in_world_orig)return false;
 bbe_tessellate_in_world_calls.fetch_add(1,std::memory_order_relaxed);
 if(osmium::bbe::current_chunk_build())
  bbe_tessellate_in_world_in_chunk.fetch_add(1,std::memory_order_relaxed);
 else
  bbe_tessellate_in_world_outside_chunk.fetch_add(1,std::memory_order_relaxed);
 // Observation/pass-through only for this milestone. The native implementation
 // remains responsible for every block until the emitter is fully integrated.
 return bbe_tessellate_in_world_orig(block_tessellator,tessellator,block,position,use_calc_with_cache);
}

void install_bbe_tessellation(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};

 // BlockTessellator::tessellateInWorld(this, Tessellator&, Block const&,
 // BlockPos const&, bool). The six direct call edges include chunk-build,
 // nested, and non-chunk call paths.
 constexpr uint32_t tessellate_entry[]={
  0xd10683ff,0xa9147bfd,0xa9156ffc,0xa91667fa,0xa9175ff8,
  0xa91857f6,0xa9194ff4,0x910503fd,0xd53bd05a,0x2a0403f7,
  0xaa0303f4,0xf9401748,0xaa0203f6,0xaa0003f3,0xaa0103f5
 };
 const bool tessellate_proof=
  words_at(im,at(0xa0169cc),tessellate_entry)
  &&particle_edge(im,at(0x9f50ff0),at(0xa0169cc))
  &&particle_edge(im,at(0xa0169b0),at(0xa0169cc))
  &&particle_edge(im,at(0xa0178a8),at(0xa0169cc))
  &&particle_edge(im,at(0xa059988),at(0xa0169cc))
  &&particle_edge(im,at(0xa0679f4),at(0xa0169cc))
  &&particle_edge(im,at(0xad90994),at(0xa0169cc));
 const bool tessellate_applied=tessellate_proof
  &&attach(h,at(0xa0169cc),bbe_tessellate_in_world,bbe_tessellate_in_world_orig);
 bbe_tessellate_in_world_ready.store(tessellate_applied,std::memory_order_release);

 // BlockTessellator::tessellateBlockInWorld(this, Tessellator&, Block const&,
 // BlockPos const&, faceMask, optional). Native callsites populate x0-x5;
 // x6/x7 are not consumed by this implementation.
 constexpr uint32_t emit_entry[]={
  0xd10343ff,0xa9077bfd,0xa9086ffc,0xa90967fa,0xa90a5ff8,
  0xa90b57f6,0xa90c4ff4,0x9101c3fd,0xd53bd053,0xaa0503f9,
  0xaa0403f4,0xf9401668,0xaa0303fb,0xaa0003f5,0xaa0203f6,0xaa0103f7
 };
 constexpr uint32_t emit_args[]={0xaa1303e0,0xaa1503e1,0xaa1603e2,0xaa1403e3,0x528007e4,0xaa1f03e5};
 const bool emit_proof=words_at(im,at(0xa00fc14),emit_entry)
  &&words_at(im,at(0xa016b58),emit_args)
  &&particle_edge(im,at(0xa016b70),at(0xa00fc14))
  &&particle_edge(im,at(0xa020058),at(0xa00fc14));
 if(emit_proof){
  bbe_native_tessellate_block=reinterpret_cast<osmium::bbe::NativeTessellateBlockFn>(at(0xa00fc14));
  bbe_native_tessellate_block_ready.store(true,std::memory_order_release);
 }else{
  bbe_native_tessellate_block=nullptr;
  bbe_native_tessellate_block_ready.store(false,std::memory_order_release);
 }
 __android_log_print((tessellate_applied&&emit_proof)?ANDROID_LOG_INFO:ANDROID_LOG_WARN,
  "Osmium","BBE tessellateInWorld proof=%d installed=%d native_block_emitter_proof=%d resolved=%d",
  int(tessellate_proof),int(tessellate_applied),int(emit_proof),
  int(bbe_native_tessellate_block_ready.load(std::memory_order_acquire)));
}

using BbeChunkGeometryBuildFn = void(*)(void*, void*, bool, int, bool, const void*);
BbeChunkGeometryBuildFn bbe_chunk_geometry_build_orig = nullptr;
std::atomic<bool> bbe_chunk_geometry_build_ready{false};

void bbe_chunk_geometry_build(void* geometry,void* builder,bool transparent_leaves,
                              int lighting_type,bool for_export,const void* capabilities){
 if(!bbe_chunk_geometry_build_orig)return;
 if(!geometry||!builder||for_export){
  bbe_chunk_geometry_build_orig(geometry,builder,transparent_leaves,lighting_type,for_export,capabilities);
  return;
 }
 osmium::bbe::ScopedChunkBuild scope(geometry,builder);
 bbe_chunk_geometry_build_orig(geometry,builder,transparent_leaves,lighting_type,for_export,capabilities);
}

void install_bbe_chunk_build_scope(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 // 26.71 ARM64 entry: geometry, builder, transparent-leaf flag,
 // lighting type, export flag, capabilities. The wrapper calls its
 // internal RenderChunkBuilder build routine at +0x48.
 constexpr uint32_t entry[]={
  0xa9bc7bfd,0xf9000bf7,0xa90257f6,0xa9034ff4,
  0x910003fd,0xaa0503f5,0x2a0403f6,0x2a0303f7,
  0xaa0103f4,0xaa0003f3
 };
 const bool proof=words_at(im,at(0x9f596b4),entry)
  &&particle_edge(im,at(0x9f596fc),at(0x9f4f120));
 const bool applied=proof&&attach(h,at(0x9f596b4),bbe_chunk_geometry_build,bbe_chunk_geometry_build_orig);
 bbe_chunk_geometry_build_ready.store(applied,std::memory_order_release);
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium",
  "BBE chunk-build scope proof=%d installed=%d address=%p",
  int(proof),int(applied),reinterpret_cast<void*>(at(0x9f596b4)));
}

void install_chunk_jobs(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t vis[]={0xa9ba7bfd,0xf9000bfc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xd106c3ff,0xd53bd058,0xaa0003f4,0xaa0103f5,0xf9401708,0xf81f83a8,0xf9402000};
 constexpr uint32_t build[]={0x6db923e9,0xa9017bfd,0xa9026ffc,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910043fd,0xd10fc3ff,0xd53bd05b,0xaa0003f5,0xaa0103e0,0xf9401768,0xaa0303f3,0xaa0203f6,0xaa0103f4,0xf81e03a8,0x97c5cb3f};
 constexpr uint32_t sort[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xd10803ff,0xd53bd058,0xf9401708,0xf81f03a8,0xf9400028,0xb4004648};
 constexpr uint32_t vp[]={0xf94002a0,0x97fe8fe7,0xaa0003f3,0xaa1603e0},pos[]={0x91005000,0xd65f03c0};
 constexpr uint32_t caller[]={0xf9400383,0xaa1303e0,0xaa1603e1,0x91004102,0x97ffe4ba,0x2a0003f6};
 auto named=[&](uintptr_t pc,uintptr_t literal,const char* name){
  const auto a=at(pc),l=at(literal);bool readable=false;
  for(auto r:im.ro)if(contains(r,l,std::strlen(name)+1))readable=true;
  return readable&&im.executable(a,8)&&address_pair(a,instruction(a),instruction(a+4))==l&&!std::memcmp(reinterpret_cast<const void*>(l),name,std::strlen(name)+1);
 };
 bool v=words_at(im,at(0x9f5696c),vis)&&words_at(im,at(0x9f569dc),vp)&&words_at(im,at(0x9efa97c),pos)&&
  particle_edge(im,at(0x9f569e0),at(0x9efa97c))&&particle_edge(im,at(0x9f56678),at(0x9f5696c))&&particle_edge(im,at(0x9f66a60),at(0x9f5696c))&&
  named(0x9f56d5c,0x205f1c0,"void RenderChunkCoordinator::_launchVisibilityRebuild(std::shared_ptr<RenderChunkShared> &)");
 bool b=words_at(im,at(0xade9da8),build)&&words_at(im,at(0xadf0ab0),caller)&&particle_edge(im,at(0xadf0ac0),at(0xade9da8))&&
  named(0xadeaaec,0x1ffa448,"bool LevelBuilder::scheduleChunkBuild(RenderChunkInstanced &, const std::shared_ptr<RenderChunkShared> &, bool, LevelRendererCamera &)");
 bool s=words_at(im,at(0xadebab0),sort)&&particle_edge(im,at(0xade7258),at(0xadebab0))&&particle_edge(im,at(0xade8080),at(0xadebab0))&&
  named(0xadec008,0x2176e89,"void LevelBuilder::scheduleChunkSort(const std::shared_ptr<RenderChunkInstanced> &)");
 // Additional exact ELF checks cover the instanced -> shared accessor,
 // shared section-center accessor, and native x2 reference-distance arithmetic.
 constexpr uint32_t shared_get[]={0xf9400800,0xd65f03c0};
 constexpr uint32_t center[]={0x2942a408,0xb9401c0a,0x11002108,0x11002129,0x11002141,0xaa098100,0xd65f03c0};
 constexpr uint32_t ref_distance[]={0xaa1703e0,0x97c44288,0xd360fc08,0x1e220000,0x2d400ec2,0x1e220101,0x52a88208,0x1e223800,0x1e220022,0x1e233821,0xbd400ac3,0x1e233842};
 constexpr uint32_t camera_get[]={0xf944b000,0xd65f03c0};
 const bool spatial=b&&words_at(im,at(0x9f5cae8),shared_get)&&particle_edge(im,at(0xade9dec),at(0x9f5cae8))&&
  words_at(im,at(0x9efa984),center)&&words_at(im,at(0xade9f60),ref_distance)&&particle_edge(im,at(0xade9f64),at(0x9efa984))&&
  words_at(im,at(0xad66d28),camera_get)&&particle_edge(im,at(0xade9e50),at(0xad66d28));
 chunk_spatial_proof.store(spatial,std::memory_order_release);
 unsigned mask=0;
 if(v&&attach(h,at(0x9f5696c),chunk_visibility_job,chunk_vis_orig))mask|=1;
 if(b&&attach(h,at(0xade9da8),chunk_build,chunk_build_orig))mask|=2;
 if(s&&attach(h,at(0xadebab0),chunk_sort_job,chunk_sort_orig))mask|=4;
 chunk_job_hooks=mask;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Chunk jobs proof vis=%d build=%d sort=%d spatial=%d applied=%u",int(v),int(b),int(s),int(spatial),mask);
}

// Alpha 33: prepare scope -> per-instanced-section frame submission.
// The section routine only prepares and appends 40-byte geometry records;
// it never builds or mutates a mesh. Preserve native calls for all unknowns.
using CavePrepare=void(*)(void*,void*,void*);
using CaveSubmit=void(*)(void*,void*,void*,void*,void*,float,float);
CavePrepare cave_prepare_orig=nullptr;
CaveSubmit cave_submit_orig=nullptr;
std::atomic<unsigned> cave_render_hooks{0};
std::atomic<uint64_t> cave_frames{0},cave_submit_calls{0},cave_scope_miss{0},cave_source_miss{0},
 cave_prepare_calls{0},cave_prepare_pc{0},cave_scope_missing_frame{0},cave_scope_pc{0},cave_scope_budget{0},
 cave_mode_camera{0},cave_mode_state{0},cave_source_actor{0},cave_source_region{0},cave_source_eye{0},
 cave_bounds_miss{0},cave_checks{0},cave_queries{0},cave_negative_hits{0},cave_skips{0},cave_native{0},cave_mode_keep{0};
struct CaveFrame{
 void* owner=nullptr;uint64_t epoch=0;unsigned left=512;
 void* source=nullptr;RegionHas has=nullptr;RegionBlock get=nullptr;
 std::array<float,3> eye{};bool tried=false,valid=false;
 occ::NegativeCellCache negatives{};
};
thread_local CaveFrame* cave_frame=nullptr;
__attribute__((noinline)) void cave_prepare(void* self,void* screen,void* args){
 if(!cave_prepare_orig)return;
 if(pocket_enabled.load(std::memory_order_relaxed))++cave_prepare_calls;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 CaveFrame frame{};auto* old=cave_frame;
 struct Restore{CaveFrame* p;~Restore(){cave_frame=p;}} restore{old};
 cave_frame=nullptr;
 if(pocket_enabled.load(std::memory_order_relaxed)&&pc!=client_base+0x92ab848)++cave_prepare_pc;
 if(pc==client_base+0x92ab848&&self&&screen&&args&&pocket_enabled.load(std::memory_order_acquire)&&client_world.load(std::memory_order_acquire)){
  frame.owner=self;frame.epoch=world_epoch.load(std::memory_order_acquire);cave_frame=&frame;++cave_frames;
 }
 cave_prepare_orig(self,screen,args);
}
bool cave_live_source(CaveFrame& frame,const std::array<float,3>& eye){
 if(frame.tried)return frame.valid&&osmium::direct_world_eye_matches(frame.eye,eye);
 frame.tried=true;frame.eye=eye;
 if(!region_getter||!actor_is_player||!occlusion_proof.load(std::memory_order_acquire))return false;
 void* client=nullptr;uintptr_t getter=0;
 if(!read(frame.owner,984,client)||!native_slot(client,184,getter))return false;
 using GetActor=void*(*)(void*);
 void* actor=reinterpret_cast<GetActor>(getter)(client);
 if(!actor||!actor_is_player(actor)){++cave_source_actor;return false;}
 std::array<void*,2> comp{};std::array<float,3> pos{};
 if(!read(actor,0x230,comp)||!comp[0]||!read(comp[0],0,pos))return false;
 const double d=osmium::native_actor_squared(pos,eye);
 if(d<0||d>64.){++cave_source_eye;return false;} // no detached/remote camera
 void* holder=nullptr;void* control=nullptr;intptr_t refs=0;uintptr_t fn=0;
 if(!read(actor,480,holder)||!read(actor,488,control)||!control||!read(control,8,refs)||refs<0||!native_slot(holder,112,fn))return false;
 frame.source=region_getter(actor);
 uintptr_t h=0,g=0;
 if(!native_slot(frame.source,56,h)||!native_slot(frame.source,16,g)){++cave_source_region;return false;}
 frame.has=reinterpret_cast<RegionHas>(h);frame.get=reinterpret_cast<RegionBlock>(g);
 if(eye[1]<-64||eye[1]>=320)return false;
 std::array<int,3> p{};for(unsigned j=0;j<3;++j)p[j]=static_cast<int>(std::floor(eye[j]));
 // Special cameras, inside-solid and unknown cells always retain native.
 if(!frame.has(frame.source,p)||!classify_mesh(frame.get(frame.source,p),false,false,false,true).air){++cave_source_eye;return false;}
 frame.valid=frame.epoch==world_epoch.load(std::memory_order_acquire)&&client_world.load(std::memory_order_acquire);
 return frame.valid;
}
__attribute__((noinline)) void cave_submit(void* camera,void* collector,void* instanced,void* a,void* b,float x,float y){
 if(!cave_submit_orig)return;
 if(!pocket_enabled.load(std::memory_order_relaxed)){cave_submit_orig(camera,collector,instanced,a,b,x,y);return;}
 ++cave_submit_calls;
 auto native=[&]{++cave_native;cave_submit_orig(camera,collector,instanced,a,b,x,y);};
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto* f=cave_frame;
 if(!f||!camera||!collector||!instanced||(!a&&!b)||!f->left||!client_world.load(std::memory_order_acquire)||
    f->epoch!=world_epoch.load(std::memory_order_acquire)||(pc!=client_base+0xade8904&&pc!=client_base+0xade8bf8)){
  ++cave_scope_miss;
  if(!f)++cave_scope_missing_frame;
  else if(!f->left)++cave_scope_budget;
  else if(pc!=client_base+0xade8904&&pc!=client_base+0xade8bf8)++cave_scope_pc;
  native();return;
 }
 void* main_camera=nullptr;void* native_collector=nullptr;uint8_t mode=255;uintptr_t table=0;
 if(!read(f->owner,1088,main_camera)||camera!=main_camera||!read(camera,2376,native_collector)||collector!=native_collector){++cave_mode_keep;++cave_mode_camera;native();return;}
 if(!culler_state(camera,mode,table)||mode!=3||table!=manhattanTable){++cave_mode_keep;++cave_mode_state;native();return;}
 void* shared=nullptr;std::array<int,3> origin{};std::array<float,3> eye{};occ::Bounds bounds{};
 if(!read(instanced,16,shared)||!shared||!read(shared,20,origin)||!read(camera,1564,eye)||
    !osmium::chunk::cave_render_bounds(origin,eye,bounds)){++cave_bounds_miss;native();return;}
 bool hidden=false;
 try{
  if(!cave_live_source(*f,eye)){++cave_source_miss;}
  else {
  ++cave_checks;unsigned used=0;
  const auto budget=std::min(f->left,96u);
  // No positive cached cells, no alternate visibility list. The same native
  // block source and complete separating plane used by Entity Culling.
  hidden=osmium::chunk::cave_render_occluded(origin,eye,[&](int i,int j,int k){
   if(f->negatives.contains(i,j,k)){++cave_negative_hits;return occ::Cell::Unknown;}
   ++used;++cave_queries;
   auto cell=native_cell(f->source,f->has,f->get,i,j,k);
   f->negatives.remember(i,j,k,cell);return cell;
  },budget);
  f->left-=std::min(f->left,used);
  }
 }catch(...){f->left=0;hidden=false;}
 if(hidden&&pocket_enabled.load(std::memory_order_acquire)&&f->epoch==world_epoch.load(std::memory_order_acquire)&&client_world.load()){
  ++cave_skips;return;
 }
 native();
}
void install_cave_render(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t prepare[]={0xfc190fe8,0xa9017bfd,0xa9026ffc,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910043fd,0xd10cc3ff,0xd53bd048,0xaa0203f9,0xaa0103f8,0xf9001be8,0xf9401508,0xf81e03a8,0xf9401c13};
 constexpr uint32_t prepare_call[]={0x910163e2,0xaa1503e0,0xaa1403e1,0x946af12e};
 constexpr uint32_t prepare_builder[]={0xf9402ff3,0xf9422268,0x39654102,0x911a8260,0xaa1903e1,0x9401f2e3};
 constexpr uint32_t builder_call[]={0x94000098};
 constexpr uint32_t dispatch_a[]={0xf9407268,0xf9400100,0x1e204120,0x1e204101,0xaa1403e1,0xaa1703e2,0xaa1803e3,0x97fe5934};
 constexpr uint32_t dispatch_b[]={0xf9407268,0xf9400100,0x1e204120,0x1e204101,0xaa1403e1,0xaa1703e2,0xaa1803e3,0x97fe5877};
 constexpr uint32_t thunk[]={0xf944a408,0xaa0303e4,0xaa0203e3,0xaa0103e2,0xaa0803e1,0x17fffef6};
 constexpr uint32_t submit[]={0xd10243ff,0x6d0223e9,0xa9037bfd,0xa9046ffc,0xa90567fa,0xa9065ff8,0xa90757f6,0xa9084ff4,0x9100c3fd,0xd53bd05a,0xaa0003f5,0xaa0203e0,0xf9401748,0xaa0403f6,0xaa0303f7,0x1e204029,0x1e204008,0xaa0203f3};
 constexpr uint32_t shared_origin[]={0x91005000,0xd65f03c0};
 constexpr uint32_t shared_accessor[]={0xf9400800,0xd65f03c0};
 constexpr uint32_t origin_call[]={0x97c5efc3};
 constexpr uint32_t shared_call[]={0x97c77836};
 constexpr uint32_t pass_call[]={0xaa1503e0,0xaa1403e1,0xaa1603e2,0x2a1f03e4,0xaa1303e5,0xaa1803e6,0xaa1703e7,0x97fffe5e};
 constexpr uint32_t pass_submit[]={0xd10283ff,0xa9047bfd,0xa9056ffc,0xa90667fa,0xa9075ff8,0xa90857f6,0xa9094ff4,0x910103fd,0xd53bd05c,0xaa0203f9,0xaa0103f3,0xf9401788,0xaa0003fb,0xaa0503e0,0xaa0303e1,0x2a0403e2};
 constexpr uint32_t append_call[]={0x910023e3,0xaa1303e0,0x2a1b03e1,0xaa1a03e2,0x95a7060c};
 constexpr uint32_t append_body[]={0xa9bc7bfd,0xa9015ff8,0xa90257f6,0xa9034ff4,0x910003fd,0x52803308,0x52800309,0x9b280028,0x9b092056,0xa943a6c8,0xeb09011f,0x54000182,0xad400061,0x9100a117,0xf9401069,0xf9001109,0xad000101,0xf80382d7,0xa9434ff4,0xa94257f6,0xa9415ff8,0xa8c47bfd};
 constexpr uint32_t source_getter[]={0xa9bd7bfd,0xf9000bf5,0xa9024ff4,0x910003fd,0xaa0003f3,0xf941ec00,0xf9400008,0xf9405d08,0xd63f0100,0xb4000180,0x95209423};
 const bool proof=occlusion_proof.load()&&cullerHookMask.load()==3&&
  words_at(im,at(0xad67cfc),prepare)&&
  words_at(im,at(0x92ab838),prepare_call)&&
  words_at(im,at(0xad68b24),prepare_builder)&&
  words_at(im,at(0xade60e8),builder_call)&&
  words_at(im,at(0xade88e4),dispatch_a)&&
  words_at(im,at(0xade8bd8),dispatch_b)&&
  words_at(im,at(0xad7edd0),thunk)&&
  words_at(im,at(0xad7e9bc),submit)&&
  words_at(im,at(0x9efa97c),shared_origin)&&
  words_at(im,at(0x9f5caf0),shared_accessor)&&
  words_at(im,at(0xad7ea70),origin_call)&&
  words_at(im,at(0xad7ea18),shared_call)&&
  words_at(im,at(0xad7ebac),pass_call)&&
  words_at(im,at(0xad7e540),pass_submit)&&
  words_at(im,at(0xad7e618),append_call)&&
  words_at(im,at(0x1173fe58),append_body)&&
  words_at(im,at(0xad60c48),source_getter)&&
  particle_edge(im,at(0x92ab844),at(0xad67cfc))&&particle_edge(im,at(0xad68b38),at(0xade56c4))&&
  particle_edge(im,at(0xade60e8),at(0xade6348))&&particle_edge(im,at(0xade8900),at(0xad7edd0))&&particle_edge(im,at(0xade8bf4),at(0xad7edd0))&&
  particle_edge(im,at(0xad7ea18),at(0x9f5caf0))&&particle_edge(im,at(0xad7ea70),at(0x9efa97c))&&
  particle_edge(im,at(0xad7ebc8),at(0xad7e540))&&particle_edge(im,at(0xad7e628),at(0x1173fe58))&&particle_edge(im,at(0xad60c70),at(0xf585cfc))&&
  instruction(at(0xad7ede4))==0x17fffef6;
 unsigned mask=0;
 if(proof&&attach(h,at(0xad67cfc),cave_prepare,cave_prepare_orig))mask|=1;
 if(mask==1&&attach(h,at(0xad7e9bc),cave_submit,cave_submit_orig))mask|=2;
 cave_render_hooks.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Cave render proof=%d prepare=%p submit=%p applied=%u",int(proof),proof?reinterpret_cast<void*>(at(0xad67cfc)):nullptr,proof?reinterpret_cast<void*>(at(0xad7e9bc)):nullptr,mask);
}

void install_chunk2671(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t selector[]={0xd101c3ff,0xa9037bfd,0xf90023f7,0xa90557f6,0xa9064ff4,0x9100c3fd,0xd53bd057,0xaa0003f3};
 constexpr uint32_t factory[]={0xd101c3ff,0xa9027bfd,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910083fd,0xd53bd05a,0x12001c28,0xaa0403f6,0xf9401749,0xaa0303f5,0xaa0203f8,0xaa0003f3,0x7100091f,0xf81f83a9,0x5400038c,0x34000688,0x7100051f,0x54000d00,0x7100091f,0x54000c01};
 const auto a=at(0xad7f17c),b=at(0xad9eafc),factory_at=at(0xad7f3f0);
 if(!words_at(im,a,selector)||!words_at(im,b,selector)||!words_at(im,factory_at,factory))return;
 if(!im.executable(a,0x1c0)||!im.executable(b,0x1c0)||!im.executable(factory_at,0x588))return;
 if(instruction(a+0x7c)!=0x39407114||instruction(b+0x7c)!=0x39407514||instruction(a+0x110)!=0xf944c268||instruction(b+0x110)!=0xf946e268)return;
 for(auto x:{a,b}){  if(instruction(x+0x134)!=0x91262268||instruction(x+0xd4)!=0x39666268||instruction(x+0xd8)!=0x6b34011f||instruction(x+0x118)!=0x911a8104||instruction(x+0x11c)!=0x2a1403e1||instruction(x+0x120)!=0xaa1603e2||instruction(x+0x124)!=0xaa1503e3||!particle_edge(im,x+0x128,factory_at)||instruction(x+0x13c)!=0x3d800100||instruction(x+0x1a8)!=0x39266274||instruction(x+0x1bc)!=0x39266668)return;
 }
 if(instruction(factory_at+0xb0)!=0x71000d1f||instruction(factory_at+0xb4)!=0x540006a0||instruction(factory_at+0x584)!=0xf90002e8)return;
 auto v1=address_pair(factory_at+0x57c,instruction(factory_at+0x57c),instruction(factory_at+0x580));
 auto v3=address_pair(factory_at+0x2cc,instruction(factory_at+0x2cc),instruction(factory_at+0x2d0));
 if(v1!=at(0x13c0cac0)||v3!=at(0x13c0cb68)||!contains(im.relro,v1,0x58)||!contains(im.relro,v3,0x58))return;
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
 OSMIUM_RELEASE_INFO("Osmium","resource audit mask=%u observation_only=1",mask);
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
 OSMIUM_RELEASE_INFO("Osmium","fbo audit installed mask=%u authoritative=0",mask);
}
#endif
void install_raster_lifecycle(Hook h){
 if(!h)return;
 raster_egl_library=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 if(!raster_egl_library)return;
 auto make=dlsym(raster_egl_library,"eglMakeCurrent"),release=dlsym(raster_egl_library,"eglReleaseThread"),terminate=dlsym(raster_egl_library,"eglTerminate");
 auto matches=[](const char* n,void* p){return p&&reinterpret_cast<void*>(eglGetProcAddress(n))==p;};
 bool proof=matches("eglMakeCurrent",make)&&matches("eglReleaseThread",release)&&matches("eglTerminate",terminate)&&make!=release&&make!=terminate&&release!=terminate;
 OSMIUM_RELEASE_INFO("Osmium","raster context lifecycle proof=%d make=%p release=%p terminate=%p",int(proof),make,release,terminate);
 if(!proof){dlclose(raster_egl_library);raster_egl_library=nullptr;return;}
 unsigned mask=0;
 if(attach(h,reinterpret_cast<uintptr_t>(make),raster_make,raster_make_original))mask|=1;
 if(attach(h,reinterpret_cast<uintptr_t>(release),raster_release,raster_release_original))mask|=2;
 if(attach(h,reinterpret_cast<uintptr_t>(terminate),raster_terminate,raster_terminate_original))mask|=4;
 raster_lifecycle_hooks.store(mask,std::memory_order_release);
}
bool install_raster2671(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 // Exact imported PLT entries and direct call sites from the uploaded ELF.
 constexpr uint32_t vp[]={0x900045f0,0xf9430a11,0x91184210,0xd61f0220};
 constexpr uint32_t sc[]={0x900045f0,0xf9436211,0x911b0210,0xd61f0220};
 constexpr uint32_t vp_full[]={0x2a1f03e0,0x2a1f03e1,0x2a1503e2,0x2a1603e3,0x94078703};
 constexpr uint32_t vp_pass[]={0x4b0a0121,0x12003d00,0x940798a8};
 constexpr uint32_t sc_a[]={0xb942b7e8,0x4b090108,0x4b030101,0x94079ffa};
 constexpr uint32_t sc_b[]={0x12003d00,0xf94147e8,0x12003d02,0x94079fe5};
 constexpr uint32_t sc_c[]={0xb942b7e9,0xb080068,0x4b080121,0x9407988e};
 bool proof=words_at(im,at(0x137da9b0),vp)&&words_at(im,at(0x137dab10),sc)&&words_at(im,at(0x135f8d94),vp_full)&&words_at(im,at(0x135f4708),vp_pass)&&words_at(im,at(0x135f2b1c),sc_a)&&words_at(im,at(0x135f2b70),sc_b)&&words_at(im,at(0x135f48cc),sc_c);
 for(auto site:{0x135f4710u,0x135f8da4u})proof=proof&&particle_edge(im,at(site),at(0x137da9b0));
 for(auto site:{0x135f2b28u,0x135f2b7cu,0x135f48d8u})proof=proof&&particle_edge(im,at(site),at(0x137dab10));
 __android_log_print(proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","surface raster caller proof=%d",int(proof));
 if(!proof||!h)return false;
 raster_library=dlopen("libGLESv2.so",RTLD_NOW|RTLD_LOCAL);
 auto v=raster_library?dlsym(raster_library,"glViewport"):nullptr;
 auto s=raster_library?dlsym(raster_library,"glScissor"):nullptr;
 OSMIUM_RELEASE_INFO("Osmium","glViewport resolved=%d target=%p glScissor resolved=%d target=%p",int(v!=nullptr),v,int(s!=nullptr),s);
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
using HudRender=void(*)(void*,void*,void*);
using HudIcon=void(*)(void*,void*,void*,void*,uintptr_t,void*,float);
HudRender hud_scene_orig=nullptr;
HudIcon hud_icon_orig=nullptr;
decltype(&glEnable) hud_enable_orig=nullptr;
decltype(&glDisable) hud_disable_orig=nullptr;
decltype(&glIsEnabled) hud_is_enabled=nullptr;
// Exact 26.71 calls: constant capability immediately precedes BL to the
// glEnable/glDisable PLT entry. No arbitrary return-address windows.
struct HudSite {uintptr_t pc;uint32_t mov,branch;bool enable;};
constexpr HudSite hud_sites[]={
 {0x135f2be8,0x529006e0,0x9407a036,false},
 {0x135f2bf4,0x529006e0,0x94079fa3,true},
 {0x135f2c28,0x52817200,0x94079f96,true},
 {0x135f2d10,0x52817200,0x94079fec,false},
 {0x135f2d94,0x52816880,0x94079fcb,false},
 {0x135f2da0,0x52816880,0x94079f38,true},
 {0x135f2db0,0x52816880,0x94079f34,true},
 {0x135f2ddc,0x52816e20,0x94079f29,true},
 {0x135f2df8,0x52816e20,0x94079fb2,false},
 {0x135f2e24,0x52816e20,0x94079f17,true},
 {0x135f2e9c,0x529013c0,0x94079f89,false},
 {0x135f2ea8,0x529013c0,0x94079ef6,true},
 {0x135f49c4,0x52817200,0x940798bf,false},
 {0x135f49cc,0x52816e20,0x9407982d,true},
 {0x135f49dc,0x52816880,0x94079829,true},
 {0x135f49ec,0x529006e0,0x940798b5,false},
 {0x135f8db4,0x52817200,0x940787c3,false},
 {0x135f8dbc,0x52816e20,0x940787c1,false},
 {0x135f8dcc,0x52816880,0x940787bd,false},
};

// Alpha 37: exact ordered heart-icon batches. No queued pointers survive the
// original renderer invocation. A merge only consumes the immediately following
// same-sprite contiguous range, while the native transform is still active.
using HudHeart=void(*)(void*,void*,void*,void*);
HudHeart hud_heart_orig=nullptr;
std::atomic<unsigned> hud37_hooks{0};
std::atomic<bool> hud37_heart_proof{false},hud37_geometry_proof{false},hud37_timer_proof{false};
std::atomic<uint64_t> hud37_heart_entries{0},hud37_geometry_lookup_entries{0},hud37_geometry_build_entries{0},
 hud37_gpu_begin_entries{0},hud37_gpu_begin_matches{0},hud37_gpu_poll_entries{0},hud37_gpu_poll_eligible{0},hud37_gpu_poll_ready{0},hud37_gpu_poll_tag_matches{0};
std::atomic<bool> hud_batch_quarantine{false};
std::atomic<uint64_t> hud_batch_scopes{0},hud_batch_candidates{0},hud_batch_merged{0},
 hud_batch_rejected{0},hud_geometry_lookups{0},hud_geometry_builds{0},hud_geometry_returns{0},
 hud_icon_calls_avoided{0},hud_geometry_positions_coalesced{0},hud_batch_group_unbounded{0};
std::atomic<uint64_t> hud_batch_scope_ready{0},hud_batch_scope_unready{0},
 hud_batch_read_groups_fail{0},hud_batch_base_invalid{0},hud_batch_range_invalid{0},
 hud_icon_scope_calls{0},hud_icon_scope_unready{0},hud_icon_scope_absent{0};
std::array<std::atomic<uint64_t>,7> hud_batch_site_scope{},hud_batch_site_ready{},hud_batch_site_no_scope{},
 hud_batch_site_group_match{},hud_batch_site_group_mismatch{},hud_batch_site_pair_no_merge{},hud_batch_site_next_read_fail{};
constexpr std::array<uintptr_t,7> hud_heart_return={0x8d679e0,0x8d67a24,0x8d67a68,0x8d67aac,0x8d67af0,0x8d67b34,0x8d67b78};
struct HudHeartScope {
 void* self=nullptr;
 std::array<osmium::HudIconGroup,7> groups{};
 uintptr_t begin=0;
 int consumed=-1;
 void* context=nullptr;
 uint32_t zbits=0;
 uint64_t coalesced_count=0;
 bool ready=false;
};
thread_local HudHeartScope* hud_heart_scope=nullptr;
struct HudHeartGuard {
 HudHeartScope* old;
 explicit HudHeartGuard(HudHeartScope& next):old(hud_heart_scope){hud_heart_scope=&next;}
 ~HudHeartGuard(){hud_heart_scope=old;}
};
void hud_heart(void* a,void* b,void* c,void* d){
 if(!hud_heart_orig)return;
 if(hud_running())hud37_heart_entries.fetch_add(1,std::memory_order_relaxed);
 if(!a||!b||!d||!hud_running()||hud_batch_quarantine.load(std::memory_order_relaxed)||
    (hud37_hooks.load(std::memory_order_acquire)&1)==0){hud_heart_orig(a,b,c,d);return;}
 HudHeartScope frame;frame.self=a;
 const bool groups_read=read(a,32,frame.groups);
 if(!groups_read)hud_batch_read_groups_fail.fetch_add(1,std::memory_order_relaxed);
 else {
  // The verified heart prologue preserves incoming x3 as x23; each icon
  // pointer is formed as x23 + first*12. Do not infer an unrelated field.
  frame.begin=reinterpret_cast<uintptr_t>(d);
  frame.ready=frame.begin!=0&&(frame.begin%alignof(float))==0;
  if(!frame.ready)hud_batch_range_invalid.fetch_add(1,std::memory_order_relaxed);
 }
 if(frame.ready)hud_batch_scope_ready.fetch_add(1,std::memory_order_relaxed);
 else hud_batch_scope_unready.fetch_add(1,std::memory_order_relaxed);
 HudHeartGuard guard(frame);
 hud_batch_scopes.fetch_add(1,std::memory_order_relaxed);
 hud_heart_orig(a,b,c,d);
 if(frame.consumed>=0){hud_batch_quarantine.store(true,std::memory_order_release);++hud_batch_rejected;}
}
// Native resource lookup and creation are observational only: the engine owns
// the cache, lifetimes and invalidation. A build call is not a GPU upload count.
using HudLookup=void*(*)(void*,void*,void*,void*);
using HudBuild=void(*)(void*,void*,void*,uint32_t,void*);
HudLookup hud_lookup_orig=nullptr;HudBuild hud_build_orig=nullptr;
thread_local bool hud_lookup_scope=false;
__attribute__((noinline)) void* hud_lookup(void* a,void* b,void* c,void* d){
 if(!hud_lookup_orig)return nullptr;
 if(hud_running())hud37_geometry_lookup_entries.fetch_add(1,std::memory_order_relaxed);
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const bool observe=a&&b&&c&&d&&pc==client_base+0x118b16ac&&hud_running()&&(hud37_hooks.load(std::memory_order_acquire)&6)==6;
 struct Restore {bool old;~Restore(){hud_lookup_scope=old;}} restore{hud_lookup_scope};hud_lookup_scope=observe;
 if(observe)++hud_geometry_lookups;
 auto r=hud_lookup_orig(a,b,c,d);
 if(observe&&r)++hud_geometry_returns;
 return r;
}
__attribute__((noinline)) void hud_build(void* a,void* b,void* c,uint32_t n,void* d){
 if(!hud_build_orig)return;
 if(hud_running())hud37_geometry_build_entries.fetch_add(1,std::memory_order_relaxed);
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 if(hud_lookup_scope&&pc==client_base+0x11874e84&&a&&b&&c)++hud_geometry_builds;
 hud_build_orig(a,b,c,n,d);
}
// Existing RenderDragon/bgfx timestamp ring. ID 256 is the whole-frame timer;
// other IDs represent views. No new GL queries; accept only native-valid results.
using HudGpuBegin=uint32_t(*)(void*,uint32_t,uint32_t,uint32_t);
using HudGpuPoll=bool(*)(void*);
HudGpuBegin hud_gpu_begin_orig=nullptr;HudGpuPoll hud_gpu_poll_orig=nullptr;
std::atomic<uint64_t> hud_gpu_mode_generation{1};
std::atomic<uint64_t> hud_gpu_on_samples{0},hud_gpu_on_ns{0},hud_gpu_off_samples{0},hud_gpu_off_ns{0},hud_gpu_rejected{0};
struct HudGpuTag {void* owner=nullptr;uint32_t seq=0;uint64_t epoch=0,generation=0,mode_generation=0;bool enabled=false;};
thread_local std::array<HudGpuTag,64> hud_gpu_tags{};
__attribute__((noinline)) uint32_t hud_gpu_begin(void* self,uint32_t slot,uint32_t seq,uint32_t flags){
 if(!hud_gpu_begin_orig)return UINT32_MAX;
 hud37_gpu_begin_entries.fetch_add(1,std::memory_order_relaxed);
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const bool eligible=self&&slot==256&&pc==client_base+0x135f1a74&&client_world.load(std::memory_order_relaxed)&&(hud37_hooks.load(std::memory_order_acquire)&24)==24;
 if(eligible){
  hud37_gpu_begin_matches.fetch_add(1,std::memory_order_relaxed);
  hud_gpu_tags[seq%hud_gpu_tags.size()]={self,seq,world_epoch.load(),raster_generation.load(),hud_gpu_mode_generation.load(),hud_perf_requested.load()};
 }
 return hud_gpu_begin_orig(self,slot,seq,flags);
}
__attribute__((noinline)) bool hud_gpu_poll(void* self){
 if(!hud_gpu_poll_orig)return false;
 hud37_gpu_poll_entries.fetch_add(1,std::memory_order_relaxed);
 struct Header {uint32_t capacity,write,unused,read;};
 struct Entry {uint32_t q0,q1,slot,seq;};
 Header h{};Entry e{};uint64_t previous=0;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const bool eligible=self&&pc==client_base+0x135f5ae0&&(hud37_hooks.load(std::memory_order_acquire)&24)==24&&
  client_world.load(std::memory_order_relaxed)&&read(self,0xb000+2072,h)&&h.capacity>0&&h.capacity<=4096&&
  h.read<h.capacity&&h.write<h.capacity&&h.read!=h.write&&read(self,6168+40ULL*h.read,e)&&e.slot==256&&
  read(self,0xb000+2112,previous);
 if(eligible)hud37_gpu_poll_eligible.fetch_add(1,std::memory_order_relaxed);
 const auto result=hud_gpu_poll_orig(self);
 if(eligible&&result){
  hud37_gpu_poll_ready.fetch_add(1,std::memory_order_relaxed);
  auto& tag=hud_gpu_tags[e.seq%hud_gpu_tags.size()];
  if(tag.owner==self&&tag.seq==e.seq&&tag.epoch==world_epoch.load()&&tag.generation==raster_generation.load()&&tag.mode_generation==hud_gpu_mode_generation.load()){
   hud37_gpu_poll_tag_matches.fetch_add(1,std::memory_order_relaxed);
   std::array<uint64_t,2> pair{};uint64_t valid=0,ns=0;
   if(read(self,24ULL*256,pair)&&read(self,0xb000+2112,valid)&&osmium::hud_gpu_duration(pair[0],pair[1],valid,previous,ns)){
    if(tag.enabled){++hud_gpu_on_samples;hud_gpu_on_ns.fetch_add(ns,std::memory_order_relaxed);}
    else{++hud_gpu_off_samples;hud_gpu_off_ns.fetch_add(ns,std::memory_order_relaxed);}
   }else ++hud_gpu_rejected;
   tag={};
  }
 }
 return result;
}
struct HudReturnSite { std::atomic<uintptr_t> offset{0}; std::atomic<uint64_t> samples{0}; };
constexpr unsigned hud_return_site_slots=16;
std::array<HudReturnSite,hud_return_site_slots> hud_scene_return_sites{},hud_icon_return_sites{};
std::atomic<uint64_t> hud_scene_site_samples{0},hud_icon_site_samples{0},hud_scene_site_drops{0},hud_icon_site_drops{0};
std::array<std::atomic<uint64_t>,7> hud_heart_callsite_samples{};
template<size_t N> void sample_hud_return_site(std::array<HudReturnSite,N>& sites,std::atomic<uint64_t>& sequence,std::atomic<uint64_t>& drops,uintptr_t pc){
 if(pc<=client_base)return;
 const auto sample=sequence.fetch_add(1,std::memory_order_relaxed);
 if((sample&127u)!=0)return;
 const uintptr_t offset=pc-client_base;
 const unsigned start=unsigned((offset>>2)%N);
 for(unsigned probe=0;probe<N;++probe){
  auto& slot=sites[(start+probe)%N];uintptr_t expected=0;
  if(slot.offset.compare_exchange_strong(expected,offset,std::memory_order_relaxed)||expected==offset){
   slot.samples.fetch_add(1,std::memory_order_relaxed);return;
  }
 }
 drops.fetch_add(1,std::memory_order_relaxed);
}
void hud_scene(void* a,void* b,void* c){
 if(!hud_scene_orig)return;
 if(hud_running()){
  hud_scene_calls.fetch_add(1,std::memory_order_relaxed);
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  sample_hud_return_site(hud_scene_return_sites,hud_scene_site_samples,hud_scene_site_drops,pc);
 }
 hud_scene_orig(a,b,c);
}
__attribute__((noinline)) void hud_icon(void* a,void* b,void* c,void* d,uintptr_t e,void* f,float z){
 if(!hud_icon_orig)return;
 if(hud_running())hud_icon_calls.fetch_add(1,std::memory_order_relaxed);
 auto* scope=hud_heart_scope;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 int heart_idx=-1;
 if(pc>client_base){
  const auto relative=pc-client_base;
  for(unsigned i=0;i<hud_heart_return.size();++i)if(relative==hud_heart_return[i]){heart_idx=int(i);break;}
 }
 if(hud_running()){
  sample_hud_return_site(hud_icon_return_sites,hud_icon_site_samples,hud_icon_site_drops,pc);
  if(heart_idx>=0)hud_heart_callsite_samples[unsigned(heart_idx)].fetch_add(1,std::memory_order_relaxed);
 }
 if(scope&&scope->ready&&heart_idx>=0){
  const unsigned idx=unsigned(heart_idx);
  const auto& g=scope->groups[idx];
  uint64_t count=0;uint32_t zbits=0;std::memcpy(&zbits,&z,sizeof(zbits));
  const auto base=reinterpret_cast<uintptr_t>(scope->self);
  uintptr_t expected_b=0,expected_c=0,expected_d=0;
  const bool finite=osmium::hud_group_count(g,count);
  const bool addresses=finite&&
   osmium::hud_checked_add(base,uintptr_t(840+608ULL*unsigned(g.sprite)),expected_b)&&
   osmium::hud_checked_add(base,uintptr_t(200+32ULL*unsigned(g.sprite)),expected_c)&&
   osmium::hud_vertex_address(scope->begin,g.first,expected_d);
  const bool match=addresses&&a&&b&&c&&d&&!f&&count==e&&
   reinterpret_cast<uintptr_t>(b)==expected_b&&
   reinterpret_cast<uintptr_t>(c)==expected_c&&
   reinterpret_cast<uintptr_t>(d)==expected_d;
  if(match)hud_batch_site_group_match[idx].fetch_add(1,std::memory_order_relaxed);
  else if(g.count==osmium::hud_icon_rest)hud_batch_group_unbounded.fetch_add(1,std::memory_order_relaxed);
  else hud_batch_site_group_mismatch[idx].fetch_add(1,std::memory_order_relaxed);

  if(scope->consumed>=0){
   if(int(idx)==scope->consumed&&match&&a==scope->context&&zbits==scope->zbits){
    scope->consumed=-1;
    ++hud_batch_merged;
    ++hud_icon_calls_avoided;
    hud_geometry_positions_coalesced.fetch_add(scope->coalesced_count,std::memory_order_relaxed);
    scope->coalesced_count=0;
    return;
   }
   scope->consumed=-1;scope->coalesced_count=0;scope->ready=false;
   hud_batch_quarantine.store(true,std::memory_order_release);++hud_batch_rejected;
  }else if(match&&idx<6&&hud_running()&&!hud_batch_quarantine.load(std::memory_order_relaxed)){
   const auto joined=osmium::hud_merge_pair(g,scope->groups[idx+1]);
   if(joined){
    // Re-read the next group before combining; it must still equal the
    // snapshot captured at the beginning of this native heart pass.
    osmium::HudIconGroup next{};
    uint64_t next_count=0;uintptr_t next_vertex=0,expected_next_vertex=0;
    const bool next_read=read(scope->self,32+24ULL*(idx+1),next);
    const bool next_valid=next_read&&
     next.sprite==scope->groups[idx+1].sprite&&
     next.first==scope->groups[idx+1].first&&
     next.count==scope->groups[idx+1].count&&
     osmium::hud_group_count(next,next_count)&&
     osmium::hud_vertex_address(scope->begin,next.first,next_vertex)&&
     osmium::hud_vertex_address(scope->begin,g.first+count,expected_next_vertex)&&
     next_vertex==expected_next_vertex&&joined==count+next_count;
    if(next_valid){
     ++hud_batch_candidates;
     scope->context=a;scope->zbits=zbits;scope->consumed=int(idx+1);
     scope->coalesced_count=next_count;
     hud_icon_orig(a,b,c,d,joined,f,z);return;
    }
    if(!next_read)hud_batch_site_next_read_fail[idx].fetch_add(1,std::memory_order_relaxed);
    else hud_batch_site_pair_no_merge[idx].fetch_add(1,std::memory_order_relaxed);
   }else hud_batch_site_pair_no_merge[idx].fetch_add(1,std::memory_order_relaxed);
  }else if(!match&&g.count!=osmium::hud_icon_rest){
   scope->ready=false;++hud_batch_rejected;
  }
 }
 hud_icon_orig(a,b,c,d,e,f,z);
}
void hud_cap(GLenum cap,bool enabled,uintptr_t pc){
 auto orig=enabled?hud_enable_orig:hud_disable_orig;
 if(!orig)return;
 const int idx=osmium::hud_cap_slot(cap);
 if(idx<0){orig(cap);return;}
 auto& cache=hud_backend.caps;
 if((hud_hooks.load(std::memory_order_acquire)&24)!=24||!hud_running()){cache.invalidate(unsigned(idx));orig(cap);return;}
 bool proven=false;
 if(pc>client_base)for(const auto& site:hud_sites){
  if(pc-client_base==site.pc+4&&site.enable==enabled&&cap==((site.mov>>5)&0xffffu)){proven=true;break;}
 }
 if(!proven||!hud_backend_ready()){cache.invalidate(unsigned(idx));orig(cap);return;}
 hud_state_calls.fetch_add(1,std::memory_order_relaxed);
 const auto action=cache.action(unsigned(idx),enabled);
 using A=osmium::HudStatePolicy::Action;
 if(action==A::Skip&&hud_backend_current()){hud_state_skips.fetch_add(1,std::memory_order_relaxed);return;}
 if(action==A::Confirm||action==A::Audit){
  hud_state_audits.fetch_add(1,std::memory_order_relaxed);
  const bool match=hud_is_enabled&&bool(hud_is_enabled(cap))==enabled;
  if(match&&hud_backend_current()){cache.confirm(unsigned(idx),true);hud_state_skips.fetch_add(1,std::memory_order_relaxed);return;}
  if(!match){hud_state_mismatches.fetch_add(1,std::memory_order_relaxed);if(!hud_quarantined.exchange(true,std::memory_order_acq_rel))__android_log_print(ANDROID_LOG_WARN,"Osmium","HUD backend quarantined: capability driver mismatch cap=%u",cap);}
  cache.clear();
 }
 orig(cap);
}
__attribute__((noinline)) void hud_enable(GLenum cap){hud_cap(cap,true,reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))));}
__attribute__((noinline)) void hud_disable(GLenum cap){hud_cap(cap,false,reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))));}
void install_hud36(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t scene[]={0xd10743ff,0xa9197bfd,0xf900d3fc,0xa91b57f6,0xa91c4ff4,0x910643fd,0xd53bd056,0xaa0103f3,0xaa0003f4};
 constexpr uint32_t icon[]={0xd10583ff,0xfd007be8,0xa9107bfd,0xa9116ffc,0xa91267fa,0xa9135ff8,0xa91457f6,0xa9154ff4,0x910403fd,0xf90013e5};
 constexpr uint32_t icon_site[]={0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa77};
 constexpr uint32_t en_plt[]={0x900045f0,0xf9433e11,0x9119e210,0xd61f0220};
 constexpr uint32_t dis_plt[]={0x900045f0,0xf943ce11,0x911e6210,0xd61f0220};
 uintptr_t scene_slot=0;
 const bool scene_ok=words_at(im,at(0x9279028),scene)&&read(reinterpret_cast<void*>(at(0x13acc9e8)),0,scene_slot)&&scene_slot==at(0x9279028);
 const bool icon_ok=words_at(im,at(0x8d123b8),icon)&&words_at(im,at(0x8d679bc),icon_site)&&particle_edge(im,at(0x8d679dc),at(0x8d123b8))&&particle_edge(im,at(0x8ded5b4),at(0x8d123b8))&&particle_edge(im,at(0x8d6acf4),at(0x8d123b8));
 unsigned mask=0;
 if(scene_ok&&attach(h,at(0x9279028),hud_scene,hud_scene_orig))mask|=1;
 if(icon_ok&&attach(h,at(0x8d123b8),hud_icon,hud_icon_orig))mask|=4;
 bool backend_ok=words_at(im,at(0x137daa80),en_plt)&&words_at(im,at(0x137dacc0),dis_plt);
 for(const auto& site:hud_sites){
  const uint32_t words[]={site.mov,site.branch};
  backend_ok=backend_ok&&words_at(im,at(site.pc-4),words)&&particle_edge(im,at(site.pc),at(site.enable?0x137daa80:0x137dacc0));
 }
 if(backend_ok&&raster_library&&raster_lifecycle_hooks.load()==7){
  auto en=dlsym(raster_library,"glEnable"),dis=dlsym(raster_library,"glDisable"),query=dlsym(raster_library,"glIsEnabled");
  auto same=[](const char* n,void* p){return p&&reinterpret_cast<void*>(eglGetProcAddress(n))==p;};
  if(en!=dis&&same("glEnable",en)&&same("glDisable",dis)&&same("glIsEnabled",query)){
   hud_is_enabled=reinterpret_cast<decltype(hud_is_enabled)>(query);
   if(attach(h,reinterpret_cast<uintptr_t>(en),hud_enable,hud_enable_orig))mask|=8;
   if(attach(h,reinterpret_cast<uintptr_t>(dis),hud_disable,hud_disable_orig))mask|=16;
  }
  auto sc=dlsym(raster_library,"glScissor");
  const bool sc_ok=raster_hooks.load()==3&&same("glScissor",sc);
  __android_log_print(sc_ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","HUD scissor address=%p existing_hook=%d canonical=%d",sc,int(raster_hooks.load()==3),int(sc_ok));
  if(sc_ok){hud_scissor_proof.store(true,std::memory_order_release);mask|=32;}
 }
 hud_hooks.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","HUD backend proof=%d sites=%zu scene=%p proof=%d icon=%p proof=%d scissor=%d applied=%u",int(backend_ok),sizeof(hud_sites)/sizeof(hud_sites[0]),reinterpret_cast<void*>(at(0x9279028)),int(scene_ok),reinterpret_cast<void*>(at(0x8d123b8)),int(icon_ok),int(hud_scissor_proof.load()),mask);
}
void install_hud37(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t heart[]={0xd10203ff,0xa9027bfd,0xa9036ffc,0xa90467fa,0xa9055ff8,0xa90657f6,0xa9074ff4,0x910083fd,0xd53bd05c,0xf9401788,0xf81f83a8,0x39403408,0x34001d48,0x91032014,0xaa0003f3,0xaa0303f7,0xaa1403e0,0xaa0103f5,0x95326fad,0xf940001b,0xb4001c5b,0x2a1f03f9,0xaa1f03fa,0x9103a276};
 constexpr uint32_t heartsetup[]={0xf9596677,0xf9596a68,0xcb170108,0x9342fd08,0x9b097d18};
 constexpr uint32_t heartcalls[]={0xf9401a68,0xb4000208,0xf9401669,0x5280018a,0xb980226b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa77,0xf9402668,0xb4000208,0xf9402269,0x5280018a,0xb9803a6b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa66,0xf9403268,0xb4000208,0xf9402e69,0x5280018a,0xb980526b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa55,0xf9403e68,0xb4000208,0xf9403a69,0x5280018a,0xb9806a6b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa44,0xf9404a68,0xb4000208,0xf9404669,0x5280018a,0xb980826b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa33,0xf9405668,0xb4000208,0xf9405269,0x5280018a,0xb9809a6b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa22,0xf9406268,0xb4000208,0xf9405e69,0x5280018a,0xb980b26b,0xb100051f,0xbd400a60,0xd503201f,0x9b0a5d23,0x52804c0a,0xcb090309,0x8b0b1682,0x9a880124,0x9b2a5961,0xaa1503e0,0xaa1f03e5,0x97feaa11};
 constexpr uint32_t heartend[]={0x910023e0,0x95326ec2};
 constexpr uint32_t lookup[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xd10a43ff,0xd53bd059,0xaa0003f4,0x92800009,0xf9401728};
 constexpr uint32_t build[]={0xa9be7bfd,0xa9014ff4,0x910003fd,0xaa0003f3,0xa9007c1f,0x94000009,0xa9414ff4,0xa8c27bfd,0xd65f03c0};
 constexpr uint32_t consumer[]={0xfc180fea,0x6d0123e9,0xa9027bfd,0xa9036ffc,0xa90467fa,0xa9055ff8,0xa90657f6,0xa9074ff4,0x910083fd,0xd11883ff,0xd53bd059,0xaa0203f4};
 constexpr uint32_t lookupedge[]={0x97ff0dba};
 constexpr uint32_t buildedge[]={0x97ff5224};
 constexpr uint32_t timerbegin[]={0xa9bc7bfd,0xa9015ff8,0xa90257f6,0xa9034ff4,0x910003fd,0x2a0303f6,0x2a0203f3,0x2a0103f4,0xaa0003f5,0x91402c17,0xb94822e8,0xb94826e9};
 constexpr uint32_t timerpoll[]={0xd10143ff,0xa9017bfd,0xf90013f7,0xa90357f6,0xa9044ff4,0x910043fd,0xd53bd054,0x91402c15,0xf9401688,0xf90007e8,0xb94826a8,0xb9481ea9,0xb9481aaa,0x4b080129,0x0a897d4a,0x2b09015f};
 constexpr uint32_t timerresult[]={0x94078417,0x900070f7,0xb94002c0,0x52910cc1,0xf94562e8,0xaa1303e2,0xd63f0100,0xf94562e8,0xb94006c0,0x91002262,0x52910cc1,0xd63f0100,0x910003e1,0x5291f760,0x94078409,0xb94003e8,0x34000248,0x52800020,0xf9401688,0xf94007e9,0xeb09011f,0x540000e0,0x9407b341,0x2a1f03e0,0xf9401688,0xf94007e9,0xeb09011f,0x54ffff61,0xa9444ff4,0xf94013f7,0xa94357f6,0xa9417bfd,0x910143ff,0xd65f03c0,0xf9400268,0xb4fffdc8,0xf8408269,0xb4fffd89,0xf90422a8,0xa941a2c9,0xf9041ea9,0xf90426a8};
 constexpr uint32_t framecall[]={0xb94012c2,0x52802001,0xb94036a8,0x53041103,0x91472a68,0x91290100,0x9400122f};
 constexpr uint32_t framepoll[]={0xf941abe0,0x94000f5f,0x3707ffc0};

 unsigned mask=0;
 bool heart_ok=(hud_hooks.load()&4)&&words_at(im,at(0x8d677a8),heart)&&words_at(im,at(0x8d67988),heartsetup)&&
  words_at(im,at(0x8d6799c),heartcalls)&&words_at(im,at(0x8d67b78),heartend);
 for(auto pc:hud_heart_return)heart_ok=heart_ok&&particle_edge(im,at(pc-4),at(0x8d123b8));
 hud37_heart_proof.store(heart_ok,std::memory_order_release);
 if(heart_ok&&attach(h,at(0x8d677a8),hud_heart,hud_heart_orig))mask|=1;
 const bool geom_ok=words_at(im,at(0x11874d90),lookup)&&words_at(im,at(0x11849710),build)&&
  words_at(im,at(0x118b007c),consumer)&&words_at(im,at(0x118b16a8),lookupedge)&&words_at(im,at(0x11874e80),buildedge)&&
  particle_edge(im,at(0x118b16a8),at(0x11874d90))&&particle_edge(im,at(0x11874e80),at(0x11849710));
 hud37_geometry_proof.store(geom_ok,std::memory_order_release);
 if(geom_ok){
  if(attach(h,at(0x11874d90),hud_lookup,hud_lookup_orig))mask|=2;
  if(attach(h,at(0x11849710),hud_build,hud_build_orig))mask|=4;
 }
 const bool timer_ok=words_at(im,at(0x135f632c),timerbegin)&&words_at(im,at(0x135f9858),timerpoll)&&
  words_at(im,at(0x135f9934),timerresult)&&words_at(im,at(0x135f1a58),framecall)&&words_at(im,at(0x135f5ad8),framepoll)&&
  particle_edge(im,at(0x135f1a70),at(0x135f632c))&&particle_edge(im,at(0x135f5adc),at(0x135f9858));
 hud37_timer_proof.store(timer_ok,std::memory_order_release);
 if(timer_ok){
  if(attach(h,at(0x135f632c),hud_gpu_begin,hud_gpu_begin_orig))mask|=8;
  if(attach(h,at(0x135f9858),hud_gpu_poll,hud_gpu_poll_orig))mask|=16;
 }
 hud37_hooks.store(mask,std::memory_order_release);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","HUD37 heart=%p proof=%d geometry=%p proof=%d native_gpu_timer=%p proof=%d applied=%u",
 reinterpret_cast<void*>(at(0x8d677a8)),int(heart_ok),reinterpret_cast<void*>(at(0x11874d90)),int(geom_ok),reinterpret_cast<void*>(at(0x135f9858)),int(timer_ok),mask);
}
void install_live_surface2671(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t create_call[]={0xf9401260,0xf9400a61,0xaa1503e2,0xaa1f03e3,0x9409792b,0xf9001660};
 constexpr uint32_t recreate_call[]={0xf9401260,0xf9400a61,0xaa1603e2,0xaa1f03e3,0x9409725d,0xf9001660};
 constexpr uint32_t create_plt[]={0xb00043f0,0xf940ae11,0x91056210,0xd61f0220};
 constexpr uint32_t destroy_plt[]={0xb00043f0,0xf940ba11,0x9105c210,0xd61f0220};
 bool proof=words_at(im,at(0x135f9b84),create_call)&&words_at(im,at(0x13858040),create_plt)&&words_at(im,at(0x13858070),destroy_plt)&&particle_edge(im,at(0x135f9b94),at(0x13858040))&&words_at(im,at(0x135fb6bc),recreate_call)&&particle_edge(im,at(0x135fb6cc),at(0x13858040))&&particle_edge(im,at(0x135fb6ac),at(0x13858070))&&particle_edge(im,at(0x135fb768),at(0x13858070));
 OSMIUM_RELEASE_INFO("Osmium","live surface lifecycle proof=%d",int(proof));
 if(!proof||!android_library||!h)return;
 window_acquire=reinterpret_cast<WindowRef>(dlsym(android_library,"ANativeWindow_acquire"));
 window_release=reinterpret_cast<WindowRef>(dlsym(android_library,"ANativeWindow_release"));
 auto egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 auto create=egl?dlsym(egl,"eglCreateWindowSurface"):nullptr;
 auto destroy=egl?dlsym(egl,"eglDestroySurface"):nullptr;
 OSMIUM_RELEASE_INFO("Osmium","window acquire=%p release=%p create=%p destroy=%p",reinterpret_cast<void*>(window_acquire),reinterpret_cast<void*>(window_release),create,destroy);
 if(!window_acquire||!window_release||!create||!destroy||create==destroy)return;
 bool a=attach(h,reinterpret_cast<uintptr_t>(destroy),destroy_surface,destroy_surface_orig);
 bool b=a&&attach(h,reinterpret_cast<uintptr_t>(create),create_surface,create_surface_orig);
 live_surface_hooks.store(a&&b,std::memory_order_release);
}
void install_geometry2671(Hook h,const Image& im){ client_base=im.base;
 auto at=[&](uintptr_t r){return im.base+r;};
 // Both exact caller sequences and the named ELF PLT entry were checked
 // from the supplied 26.71 libminecraftpe.so. No guessed game symbol.
 constexpr uint32_t call_a[]={0xb9401fe3,0xb94017e2,0xaa1703e0,0x2a1603e1,0x9409d90c,0xf9401a68};
 constexpr uint32_t call_b[]={0xf9401a60,0xb94007e3,0x2a1503e1,0x2a1403e2,0x9409d21d,0xf94016e8};
 constexpr uint32_t plt[]={0xd0004390,0xf9408611,0x91042210,0xd61f0220};
 bool proven=words_at(im,at(0x135f9b60),call_a)&&words_at(im,at(0x135fb71c),call_b)&&words_at(im,at(0x1386ffa0),plt)&&particle_edge(im,at(0x135f9b70),at(0x1386ffa0))&&particle_edge(im,at(0x135fb72c),at(0x1386ffa0));
 __android_log_print(proven?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","surface geometry ELF caller proof=%d",int(proven));
 if(!proven||!h||!install_raster2671(h,im))return;
 android_library=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
 auto addr=android_library?dlsym(android_library,"ANativeWindow_setBuffersGeometry"):nullptr;
 OSMIUM_RELEASE_INFO("Osmium","ANativeWindow_setBuffersGeometry resolved=%d target=%p",int(addr!=nullptr),addr);
 if(addr&&attach(h,reinterpret_cast<uintptr_t>(addr),geometry_detour,geometry_original)){geometry_hook=true;install_live_surface2671(h,im);}
}
using BeaconRender=void(*)(void*,void*,void*);
using BeaconSegment=void(*)(void*,const void*,const void*,float,float,float,float);
BeaconRender beacon_render_orig=nullptr;BeaconSegment beacon_segment_orig=nullptr;
Image beacon_image;
std::atomic<unsigned> beacon_hooks{0};
std::atomic<int> beacon_radius{0};
std::atomic<uint64_t> beacon_calls{0},beacon_verified{0},beacon_rejected{0},beacon_far{0},beacon_segments_skipped{0};
struct BeaconScope{void* ctx=nullptr;void* data=nullptr;bool checked=false,far=false;};
thread_local BeaconScope* beacon_scope=nullptr;
std::atomic<uint64_t> beacon_segment_candidates{0},beacon_handle_reject{0},beacon_actor_reject{0},beacon_camera_reject{0};
void beacon_render(void* self,void* ctx,void* data){
 if(!beacon_render_orig)return;
 if(!beacon_radius.load(std::memory_order_relaxed)||beacon_hooks.load()!=3||!client_world.load(std::memory_order_relaxed)||!self||!ctx||!data){beacon_render_orig(self,ctx,data);return;}
 ++beacon_calls;BeaconScope scope{ctx,data};auto* previous=beacon_scope;beacon_scope=&scope;
 struct Restore { BeaconScope* old; ~Restore(){beacon_scope=old;} } restore{previous};
 beacon_render_orig(self,ctx,data);
}
bool beacon_far_verified(BeaconScope& scope){
 void* handle=nullptr;void* actor=nullptr;void* camera=nullptr;uintptr_t table=0,fn=0;
 std::array<int,3> pos{};std::array<float,3> eye{};unsigned char type=0;
 if(!read(scope.data,8,handle)||!handle||!read(handle,0,table)||!contains(beacon_image.relro,table,8)||!read(reinterpret_cast<void*>(table),0,fn)||!beacon_image.executable(fn,4)){++beacon_handle_reject;++beacon_rejected;return false;}
 // The original renderer already invoked this exact handle getter and
 // accepted the beacon type before reaching the verified segment caller.
 using Getter=void*(*)(void*);
 actor=reinterpret_cast<Getter>(fn)(handle);
 if(!actor||!read(actor,0x14,type)||type!=21||!read(actor,8,pos)){++beacon_actor_reject;++beacon_rejected;return false;}
 if(!read(scope.ctx,0xa8,camera)||!camera||!read(camera,0x2c,eye)||osmium::native_actor_squared(eye,eye)<0){++beacon_camera_reject;++beacon_rejected;return false;}
 ++beacon_verified;
 const bool far=osmium::beacon_outside(pos,eye,beacon_radius.load(std::memory_order_relaxed));
 if(far)++beacon_far;
 return far;
}
__attribute__((noinline)) void beacon_segment(void* tess,const void* pos,const void* color,float h,float v,float t,float scale){
 if(!beacon_segment_orig)return;
 auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 auto* scope=beacon_scope;
 if(scope&&beacon_radius.load(std::memory_order_relaxed)&&pc==client_base+0x9fa0e4c&&tess&&pos&&color){
  ++beacon_segment_candidates;
  if(!scope->checked){scope->checked=true;scope->far=beacon_far_verified(*scope);}
  if(scope->far){++beacon_segments_skipped;return;}
 }
 beacon_segment_orig(tess,pos,color,h,v,t,scale);
}
std::atomic<int> block_radius{0};
std::atomic<unsigned> block_mask{0};
std::atomic<uint64_t> block_calls{0},block_skips{0},block_rejects{0};
std::array<BeaconRender,7> block_original{};
std::array<uintptr_t,7> block_tables{};
std::array<std::atomic<uint64_t>,7> block_kind_skips{};
std::array<std::atomic<bool>,7> block_first_seen{};
std::atomic<uint64_t> block_render_calls{0},block_forwarded{0},block_occ_admitted{0},block_occ_deferred{0};
thread_local osmium::ebe::OcclusionBudget block_occ_budget;

// The two verified Block Entity callbacks share this native helper in the
// exact 26.71 ELF. Observation is restricted to their direct BL return PCs.
// BBE investigation: observe RenderChunkGeometryDescription insertion.
// Its payload stays opaque until its native layout and lifetime are proven.
using FrameBuilderChunkGeometryInsert = void(*)(void*,const void*);
FrameBuilderChunkGeometryInsert framebuilder_chunk_geometry_insert_original=nullptr;
std::atomic<bool> framebuilder_chunk_geometry_insert_hook{false};
std::atomic<uintptr_t> framebuilder_chunk_geometry_insert_base{0};
std::atomic<uint64_t> framebuilder_chunk_geometry_insert_calls{0};
std::atomic<uint64_t> framebuilder_chunk_geometry_known_callsite{0};
std::atomic<uint64_t> framebuilder_chunk_geometry_other_callsite{0};
std::atomic<uintptr_t> framebuilder_chunk_geometry_last_return_pc{0};
using BlockSharedNativeRender = void(*)(void*,void*,void*,void*,void*,void*);
BlockSharedNativeRender block_shared_native_original=nullptr;
std::atomic<bool> block_shared_native_hook{false};
std::atomic<uintptr_t> block_shared_native_base{0};
std::array<std::atomic<uint64_t>,2> block_shared_native_samples{};
using BlockVirtualRender=void(*)(void*,void*);
BlockVirtualRender block_chest_virtual_original=nullptr,block_shulker_virtual_original=nullptr;
std::atomic<unsigned> block_virtual_hook_mask{0};
std::array<std::atomic<uint64_t>,2> block_virtual_calls{};

using BlockGeometryEmit=void(*)(void*,void*,void*,uint32_t,uint32_t,const void*,float);
BlockGeometryEmit block_geometry_emit_original=nullptr;
std::atomic<bool> block_geometry_emit_hook{false};
std::atomic<uintptr_t> block_geometry_emit_base{0};
std::array<std::atomic<uint64_t>,2> block_geometry_callbacks{},block_geometry_emit_calls{};
std::array<std::atomic<uint32_t>,2> block_geometry_payload_logged_masks{};
using BlockGeometryCapture=osmium::block_entity_geometry::Capture<15>;
struct BlockGeometryCallbackCapture{
 unsigned kind=0;
 uint64_t callback_id=0,world_epoch=0;
 uint32_t instance_writer_calls=0,instance_writer_resolved=0,instance_writer_rejected=0;
 BlockGeometryCapture capture{};
};
thread_local BlockGeometryCallbackCapture* block_geometry_capture=nullptr;
using BlockInstanceWriter=void(*)(void*,int32_t,int32_t,uint32_t,const void*,uint32_t,const void*,uint64_t);
BlockInstanceWriter block_instance_writer_original=nullptr;
std::atomic<bool> block_instance_writer_hook{false};
std::atomic<uintptr_t> block_instance_writer_base{0};
std::atomic<uint64_t> block_instance_callback_sequence{0};
#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
struct BlockInstanceWriteScope{unsigned kind=0;uint64_t world_epoch=0;};
thread_local const BlockInstanceWriteScope* block_instance_write_scope=nullptr;
std::atomic<uint64_t> block_instance_dedup_attempts{0},block_instance_dedup_applied{0};
std::atomic<uint64_t> block_instance_dedup_transform_skips{0},block_instance_dedup_auxiliary_skips{0};
std::atomic<uint64_t> block_instance_dedup_transform_writes{0},block_instance_dedup_auxiliary_writes{0};
std::atomic<uint64_t> block_instance_dedup_flags_only{0},block_instance_dedup_bytes_saved{0};
std::array<std::atomic<uint64_t>,2> block_instance_dedup_mode_calls{};
std::atomic<uint64_t> block_instance_dedup_fallbacks{0};
class BlockInstanceWriteScopeGuard{
public:
 explicit BlockInstanceWriteScopeGuard(unsigned kind){
  previous_=block_instance_write_scope;
  const uint64_t epoch=world_epoch.load(std::memory_order_acquire);
  // This guard is created only inside call_block_renderer_native(), reached
  // from the exact, proof-checked Chest/Shulker BlockEntity vtable callbacks.
  // The separate global world-render hook is not installed on the 26.71 path,
  // so requiring its scope made this optimization unreachable. Keep the
  // client-world gate and exact writer return-PC checks; do not broaden kinds.
  // The current experiment is intentionally Chest-only. Shulkers always
  // retain the original native writer until their data path is validated
  // independently.
  const bool eligible=block_instance_writer_hook.load(std::memory_order_acquire)&&
   kind==2&&epoch!=0&&client_world.load(std::memory_order_acquire);
  scope_.kind=0u;scope_.world_epoch=epoch;
  block_instance_write_scope=eligible?&scope_:nullptr;
 }
 ~BlockInstanceWriteScopeGuard(){block_instance_write_scope=previous_;}
private:
 BlockInstanceWriteScope scope_{};
 const BlockInstanceWriteScope* previous_=nullptr;
};
#endif
std::atomic<uint64_t> block_instance_writer_calls{0},block_instance_writer_resolved{0},block_instance_writer_rejected{0};
osmium::block_entity_instance::CaptureTable<32> block_instance_groups{};

using EbeGlDrawElements = decltype(&glDrawElements);
using EbeGlDrawArrays = decltype(&glDrawArrays);
using EbeGlDrawRangeElements = decltype(&glDrawRangeElements);
using EbeGlDrawElementsInstanced = decltype(&glDrawElementsInstanced);
using EbeGlDrawArraysInstanced = decltype(&glDrawArraysInstanced);

EbeGlDrawElements block_gl_draw_elements_orig = nullptr;
EbeGlDrawArrays block_gl_draw_arrays_orig = nullptr;
EbeGlDrawRangeElements block_gl_draw_range_elements_orig = nullptr;
EbeGlDrawElementsInstanced block_gl_draw_elements_instanced_orig = nullptr;
EbeGlDrawArraysInstanced block_gl_draw_arrays_instanced_orig = nullptr;
std::atomic<unsigned> block_gl_audit_mask{0};
using BlockDrawCapture = osmium::block_entity_capture::Capture<8>;
thread_local BlockDrawCapture* block_draw_capture = nullptr;

struct BlockDrawSiteCounter {
 std::atomic<unsigned> state{0}; // 0=empty, 1=writer owns slot, 2=published
 uintptr_t return_pc=0;
 uint8_t api=0;
 uint32_t mode=0,index_type=0;
 std::atomic<uint64_t> calls{0},elements{0},instances{0};
};
std::array<std::array<BlockDrawSiteCounter,8>,7> block_draw_sites{};
std::array<std::atomic<uint64_t>,7> block_native_samples{},block_native_cpu_ns{};
std::array<std::atomic<uint64_t>,7> block_gl_draw_calls{},block_gl_indexed_calls{},block_gl_array_calls{};
std::array<std::atomic<uint64_t>,7> block_gl_indices{},block_gl_vertices{},block_gl_instances{},block_gl_site_overflow{};

void publish_block_draw_site(unsigned kind,const osmium::block_entity_capture::Site& site){
 if(kind>=block_draw_sites.size()||!site.return_pc)return;
 auto& slots=block_draw_sites[kind];
 for(auto& slot:slots){
  if(slot.state.load(std::memory_order_acquire)!=2)continue;
  if(slot.return_pc==site.return_pc&&slot.api==static_cast<uint8_t>(site.api)&&
     slot.mode==site.mode&&slot.index_type==site.index_type){
   slot.calls.fetch_add(site.calls,std::memory_order_relaxed);
   slot.elements.fetch_add(site.elements,std::memory_order_relaxed);
   slot.instances.fetch_add(site.instances,std::memory_order_relaxed);
   return;
  }
 }
 for(auto& slot:slots){
  unsigned expected=0;
  if(!slot.state.compare_exchange_strong(expected,1,std::memory_order_acq_rel))continue;
  slot.return_pc=site.return_pc;
  slot.api=static_cast<uint8_t>(site.api);
  slot.mode=site.mode;
  slot.index_type=site.index_type;
  slot.calls.store(site.calls,std::memory_order_relaxed);
  slot.elements.store(site.elements,std::memory_order_relaxed);
  slot.instances.store(site.instances,std::memory_order_relaxed);
  slot.state.store(2,std::memory_order_release);
  return;
 }
 block_gl_site_overflow[kind].fetch_add(1,std::memory_order_relaxed);
}

void publish_block_draw_capture(unsigned kind,const BlockDrawCapture& capture,uint64_t cpu_ns){
 if(kind>=7)return;
 block_native_cpu_ns[kind].fetch_add(cpu_ns,std::memory_order_relaxed);
 const uint64_t samples=block_native_samples[kind].fetch_add(1,std::memory_order_relaxed)+1;
 block_gl_draw_calls[kind].fetch_add(capture.draw_calls(),std::memory_order_relaxed);
 block_gl_indexed_calls[kind].fetch_add(capture.indexed_calls(),std::memory_order_relaxed);
 block_gl_array_calls[kind].fetch_add(capture.array_calls(),std::memory_order_relaxed);
 block_gl_indices[kind].fetch_add(capture.index_count(),std::memory_order_relaxed);
 block_gl_vertices[kind].fetch_add(capture.vertex_count(),std::memory_order_relaxed);
 block_gl_instances[kind].fetch_add(capture.instances(),std::memory_order_relaxed);
 block_gl_site_overflow[kind].fetch_add(capture.site_overflow(),std::memory_order_relaxed);
 for(std::size_t i=0;i<capture.site_count();++i){
  const auto* site=capture.site(i);
  if(site)publish_block_draw_site(kind,*site);
 }
 if(samples==1||samples==64||samples==256||samples==1024){
  const auto* first=capture.site(0);
  char line[512]{};
  std::snprintf(line,sizeof(line),
   "Block submission capture type=%s samples=%llu native_cpu_ns=%llu draw_calls=%llu indexed=%llu arrays=%llu indices=%llu vertices=%llu sites=%zu site_overflow=%llu first_pc=%p first_api=%u first_mode=%u first_index_type=%u",
   vita::block_proofs[kind].name,
   static_cast<unsigned long long>(samples),
   static_cast<unsigned long long>(cpu_ns),
   static_cast<unsigned long long>(capture.draw_calls()),
   static_cast<unsigned long long>(capture.indexed_calls()),
   static_cast<unsigned long long>(capture.array_calls()),
   static_cast<unsigned long long>(capture.index_count()),
   static_cast<unsigned long long>(capture.vertex_count()),
   capture.site_count(),
   static_cast<unsigned long long>(capture.site_overflow()),
   first?reinterpret_cast<void*>(first->return_pc):nullptr,
   first?static_cast<unsigned>(first->api):0u,
   first?first->mode:0u,
   first?first->index_type:0u);
  __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
  osmium::android::log_info(line);
 }
}

class BlockDrawCaptureScope {
public:
 explicit BlockDrawCaptureScope(unsigned kind)
  :kind_(kind),previous_(block_draw_capture),start_(std::chrono::steady_clock::now()){
  block_draw_capture=&capture_;
 }
 ~BlockDrawCaptureScope(){
  block_draw_capture=previous_;
  const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(
   std::chrono::steady_clock::now()-start_).count();
  publish_block_draw_capture(kind_,capture_,elapsed>0?static_cast<uint64_t>(elapsed):0);
 }
private:
 unsigned kind_;
 BlockDrawCapture capture_{};
 BlockDrawCapture* previous_;
 std::chrono::steady_clock::time_point start_;
};

int block_geometry_site_index(unsigned kind,uintptr_t return_pc,uintptr_t base){
 if(kind==0){
  for(unsigned i=0;i<sizeof(vita::block_geometry_chest_calls)/sizeof(vita::block_geometry_chest_calls[0]);++i)
   if(return_pc==base+vita::block_geometry_chest_calls[i]+4)return int(i);
 }else if(kind==1){
  for(unsigned i=0;i<sizeof(vita::block_geometry_shulker_calls)/sizeof(vita::block_geometry_shulker_calls[0]);++i)
   if(return_pc==base+vita::block_geometry_shulker_calls[i]+4)return int(10+i);
 }
 return -1;
}

__attribute__((noinline)) void block_geometry_emit_audit(
 void* a0,void* a1,void* a2,uint32_t a3,uint32_t a4,const void* payload,float scale){
 auto original=block_geometry_emit_original;
 if(!original)return;
 auto* capture=block_geometry_capture;
 if(capture){
  const auto return_pc=reinterpret_cast<uintptr_t>(
   __builtin_extract_return_addr(__builtin_return_address(0)));
  const auto base=block_geometry_emit_base.load(std::memory_order_acquire);
  const int site=block_geometry_site_index(capture->kind,return_pc,base);
  if(site>=0){
   capture->capture.note_call(static_cast<unsigned>(site));
   if(payload&&!capture->capture.payload(static_cast<unsigned>(site))){
    osmium::block_entity_geometry::Payload64 snapshot{};
    if(read(payload,0,snapshot))
     capture->capture.save_first_payload(static_cast<unsigned>(site),snapshot);
   }
  }
 }
 // Preserve the six GPR arguments and the scalar FP argument unchanged.
 original(a0,a1,a2,a3,a4,payload,scale);
}

#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
bool try_block_instance_write_dedup(
 void* owner,int32_t mesh_index,int32_t instance_slot,uint32_t flags,
 const void* transform,uint32_t value,const void* auxiliary,uint64_t mode,
 uintptr_t return_pc,uintptr_t base,
 osmium::block_entity_write_dedup::Result& result){
 using namespace osmium::block_entity_write_dedup;
 const auto* scope=block_instance_write_scope;
 if(!scope||!base||scope->kind!=0u||
    scope->world_epoch!=world_epoch.load(std::memory_order_acquire)||
    !client_world.load(std::memory_order_acquire))return false;
 const bool primary_site=return_pc==base+0x989c248&&flags==1u&&!auxiliary&&mode==0u;
 const bool auxiliary_site=return_pc==base+0x989c914&&(flags&~1u)==0u&&auxiliary&&mode==1u;
 if(!primary_site&&!auxiliary_site)return false;
 if(!owner||mesh_index<0||instance_slot<0)return false;

 uintptr_t owner_range_address=0;
 if(!checked_add(reinterpret_cast<uintptr_t>(owner),0x30u,owner_range_address))return false;
 std::array<uintptr_t,2> range{};
 std::memcpy(range.data(),reinterpret_cast<const void*>(owner_range_address),sizeof(range));
 uintptr_t entry_address=0;
 if(!descriptor_entry(range[0],range[1],mesh_index,entry_address))return false;
 uintptr_t descriptor=0;
 std::memcpy(&descriptor,reinterpret_cast<const void*>(entry_address),sizeof(descriptor));
 if(!descriptor)return false;

 uintptr_t owner_flag_address=0,descriptor_value_address=0;
 if(!checked_add(reinterpret_cast<uintptr_t>(owner),0x28u,owner_flag_address)||
    !checked_add(descriptor,0x528u,descriptor_value_address))return false;

 uintptr_t primary_destination=0,secondary_destination=0;
 if(flags&1u){
  uintptr_t transform_field=0,auxiliary_field=0;
  if(!transform||!checked_add(descriptor,0x4e0u,transform_field)||
     !checked_add(descriptor,0x4f8u,auxiliary_field))return false;
  uintptr_t transform_buffer=0,auxiliary_buffer=0;
  std::memcpy(&transform_buffer,reinterpret_cast<const void*>(transform_field),sizeof(transform_buffer));
  std::memcpy(&auxiliary_buffer,reinterpret_cast<const void*>(auxiliary_field),sizeof(auxiliary_buffer));
  if(!slot_address(transform_buffer,instance_slot,primary_destination)||
     !slot_address(auxiliary_buffer,instance_slot,secondary_destination))return false;
  if(mode==1u&&!auxiliary)return false;
 }
 Request request{};
 request.owner_flag=reinterpret_cast<volatile std::uint8_t*>(owner_flag_address);
 request.descriptor_flag=reinterpret_cast<volatile std::uint8_t*>(descriptor);
 request.flags=flags;
 request.transform_source=transform;
 request.transform_destination=reinterpret_cast<void*>(primary_destination);
 request.auxiliary_source=auxiliary;
 request.auxiliary_destination=reinterpret_cast<void*>(secondary_destination);
 request.value=value;
 request.descriptor_value=reinterpret_cast<void*>(descriptor_value_address);
 request.mode=static_cast<std::uint8_t>(mode&0xffu);
 return apply(request,result);
}
#endif

__attribute__((noinline)) void block_instance_writer_audit(
 void* owner,int32_t mesh_index,int32_t instance_slot,uint32_t flags,
 const void* transform,uint32_t value,const void* auxiliary,uint64_t mode){
 auto original=block_instance_writer_original;
 if(!original)return;
 auto* scope=block_geometry_capture;
 const auto return_pc=reinterpret_cast<uintptr_t>(
  __builtin_extract_return_addr(__builtin_return_address(0)));
 const auto base=block_instance_writer_base.load(std::memory_order_acquire);
 const bool primary_site=return_pc==base+0x989c248&&flags==1u&&!auxiliary&&mode==0u;
 const bool auxiliary_site=return_pc==base+0x989c914&&(flags&~1u)==0u&&auxiliary&&mode==1u;
 if(scope&&base&&(primary_site||auxiliary_site)){
  ++scope->instance_writer_calls;
  block_instance_writer_calls.fetch_add(1,std::memory_order_relaxed);
  std::array<uintptr_t,2> range{};
  std::array<uint32_t,16> matrix{};
  uintptr_t descriptor=0,transform_buffer=0,auxiliary_buffer=0;
  bool valid=owner&&transform&&read(owner,0x30,range)&&read(transform,0,matrix);
  if(valid){
   const uintptr_t begin=range[0],end=range[1];
   const uint64_t bytes=end>=begin?static_cast<uint64_t>(end-begin):0;
   valid=begin&&end>=begin&&(bytes&0x0full)==0&&mesh_index>=0&&
         static_cast<uint64_t>(mesh_index)<(bytes>>4)&&
         static_cast<uint64_t>(mesh_index)<=((UINTPTR_MAX-begin)>>4);
   if(valid){
    const uintptr_t entry=begin+(static_cast<uintptr_t>(mesh_index)<<4);
    valid=read(reinterpret_cast<const void*>(entry),0,descriptor)&&descriptor&&
          read(reinterpret_cast<const void*>(descriptor),0x4e0,transform_buffer)&&transform_buffer&&
          read(reinterpret_cast<const void*>(descriptor),0x4f8,auxiliary_buffer);
   }
  }
  if(valid){
   osmium::block_entity_instance::Sample sample{};
   sample.world_epoch=scope->world_epoch;
   sample.callback_id=scope->callback_id;
   sample.owner=reinterpret_cast<uintptr_t>(owner);
   sample.range_begin=range[0];sample.range_end=range[1];
   sample.descriptor=descriptor;
   sample.transform_buffer=transform_buffer;
   sample.auxiliary_buffer=auxiliary_buffer;
   sample.mesh_index=mesh_index;
   sample.instance_slot=instance_slot;
   sample.flags=flags;sample.value=value;
   sample.kind=static_cast<uint8_t>(scope->kind);
   sample.transform_hash=osmium::block_entity_instance::hash_transform(matrix);
   std::size_t group_index=0;
   const auto result=block_instance_groups.record(sample,&group_index);
   if(result==osmium::block_entity_instance::RecordResult::Created||
      result==osmium::block_entity_instance::RecordResult::Existing){
    ++scope->instance_writer_resolved;
    block_instance_writer_resolved.fetch_add(1,std::memory_order_relaxed);
    osmium::block_entity_instance::GroupSnapshot snapshot{};
    if(block_instance_groups.snapshot(group_index,snapshot)&&
       (result==osmium::block_entity_instance::RecordResult::Created||
        snapshot.calls==64||snapshot.calls==256||snapshot.calls==1024)){
     char line[512]{};
     std::snprintf(line,sizeof(line),
      "Block Entity instance group epoch=%llu descriptor=%p transform_buffer=%p auxiliary_buffer=%p calls=%llu callback_transitions=%llu owner_transitions=%llu transform_transitions=%llu kind_mask=0x%x mesh_index=%d..%d slot=%d..%d",
      static_cast<unsigned long long>(snapshot.world_epoch),
      reinterpret_cast<void*>(snapshot.descriptor),
      reinterpret_cast<void*>(snapshot.transform_buffer),
      reinterpret_cast<void*>(snapshot.auxiliary_buffer),
      static_cast<unsigned long long>(snapshot.calls),
      static_cast<unsigned long long>(snapshot.callback_transitions),
      static_cast<unsigned long long>(snapshot.owner_transitions),
      static_cast<unsigned long long>(snapshot.transform_transitions),
      snapshot.kind_mask,snapshot.mesh_index_min,snapshot.mesh_index_max,
      snapshot.instance_slot_min,snapshot.instance_slot_max);
     __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
     osmium::android::log_info(line);
    }
   }else{
    ++scope->instance_writer_rejected;
    block_instance_writer_rejected.fetch_add(1,std::memory_order_relaxed);
   }
  }else{
   ++scope->instance_writer_rejected;
   block_instance_writer_rejected.fetch_add(1,std::memory_order_relaxed);
  }
 }
 // Replace only the exact native writer operation when the complete request
 // is inside the verified world render and all semantics can be preserved.
#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
 if(block_instance_write_scope&&base&&(primary_site||auxiliary_site)){
  osmium::block_entity_write_dedup::Result result{};
  const uint64_t attempt=block_instance_dedup_attempts.fetch_add(1,std::memory_order_relaxed)+1;
  if(try_block_instance_write_dedup(owner,mesh_index,instance_slot,flags,transform,value,
                                    auxiliary,mode,return_pc,base,result)){
   block_instance_dedup_applied.fetch_add(1,std::memory_order_relaxed);
   block_instance_dedup_mode_calls[static_cast<unsigned>(mode)].fetch_add(1,std::memory_order_relaxed);
   if(result.transform_skipped)block_instance_dedup_transform_skips.fetch_add(1,std::memory_order_relaxed);
   if(result.auxiliary_skipped)block_instance_dedup_auxiliary_skips.fetch_add(1,std::memory_order_relaxed);
   if(result.transform_written)block_instance_dedup_transform_writes.fetch_add(1,std::memory_order_relaxed);
   if(result.auxiliary_written)block_instance_dedup_auxiliary_writes.fetch_add(1,std::memory_order_relaxed);
   if((flags&1u)==0u)block_instance_dedup_flags_only.fetch_add(1,std::memory_order_relaxed);
   const uint64_t skipped_payloads=uint64_t(result.transform_skipped)+uint64_t(result.auxiliary_skipped);
   if(skipped_payloads)block_instance_dedup_bytes_saved.fetch_add(
      skipped_payloads*osmium::block_entity_write_dedup::payload_bytes,std::memory_order_relaxed);
   if(attempt==1||(attempt&1023u)==0u){
    char line[448]{};
    std::snprintf(line,sizeof(line),
     "Block Entity chest-only writer calls=%llu applied=%llu mode0=%llu mode1=%llu primary_skips=%llu secondary_skips=%llu primary_writes=%llu secondary_writes=%llu flags_only=%llu bytes_avoided=%llu fallback=%llu",
     static_cast<unsigned long long>(attempt),
     static_cast<unsigned long long>(block_instance_dedup_applied.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_mode_calls[0].load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_mode_calls[1].load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_transform_skips.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_auxiliary_skips.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_transform_writes.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_auxiliary_writes.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_flags_only.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_bytes_saved.load(std::memory_order_relaxed)),
     static_cast<unsigned long long>(block_instance_dedup_fallbacks.load(std::memory_order_relaxed)));
    __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
    osmium::android::log_info(line);
   }
   return;
  }
  block_instance_dedup_fallbacks.fetch_add(1,std::memory_order_relaxed);
 }
#endif
 // Unsupported, stale or unverified calls remain on the original native path.
 original(owner,mesh_index,instance_slot,flags,transform,value,auxiliary,mode);
}

class BlockGeometryCaptureScope{
public:
 explicit BlockGeometryCaptureScope(unsigned kind)
  :previous_(block_geometry_capture),
   active_(block_geometry_emit_hook.load(std::memory_order_acquire)&&(kind==2||kind==5)){
  if(active_){
   sample_.kind=kind==2?0u:1u;
   sample_.callback_id=block_instance_callback_sequence.fetch_add(1,std::memory_order_relaxed)+1;
   sample_.world_epoch=world_epoch.load(std::memory_order_acquire);
   block_geometry_capture=&sample_;
  }
 }
 ~BlockGeometryCaptureScope(){
  if(!active_)return;
  block_geometry_capture=previous_;
  const unsigned kind=sample_.kind;
  const uint64_t callbacks=block_geometry_callbacks[kind].fetch_add(1,std::memory_order_relaxed)+1;
  const uint64_t emits=sample_.capture.total_calls();
  block_geometry_emit_calls[kind].fetch_add(emits,std::memory_order_relaxed);
  uint32_t fresh_mask=0;
  for(unsigned site=0;site<15;++site){
   const auto* data=sample_.capture.payload(site);
   if(!data)continue;
   const uint32_t bit=uint32_t{1}<<site;
   const uint32_t old=block_geometry_payload_logged_masks[kind].fetch_or(bit,std::memory_order_acq_rel);
   if(old&bit)continue;
   fresh_mask|=bit;
   const uintptr_t call_rva=kind==0?vita::block_geometry_chest_calls[site]:vita::block_geometry_shulker_calls[site-10];
   const auto& w=data->words;
   char payload_line[512]{};
   std::snprintf(payload_line,sizeof(payload_line),
    "Block Entity geometry payload type=%s site=%u call_rva=0x%llx calls=%u words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
    kind==0?"chest":"shulker_box",site,static_cast<unsigned long long>(call_rva),
    sample_.capture.calls(site),w[0],w[1],w[2],w[3],w[4],w[5],w[6],w[7],
    w[8],w[9],w[10],w[11],w[12],w[13],w[14],w[15]);
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",payload_line);
   osmium::android::log_info(payload_line);
  }
  if(fresh_mask){
   char line[256]{};
   std::snprintf(line,sizeof(line),
    "Block Entity geometry ingress type=%s callback=%llu emits=%llu new_payload_mask=0x%04x native_passthrough=1",
    kind==0?"chest":"shulker_box",static_cast<unsigned long long>(callbacks),
    static_cast<unsigned long long>(emits),fresh_mask);
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
   osmium::android::log_info(line);
  }
  if(sample_.instance_writer_calls&&
     (callbacks==1||callbacks==64||callbacks==256||callbacks==1024)){
   char line[256]{};
   std::snprintf(line,sizeof(line),
    "Block Entity instance callback type=%s callback=%llu id=%llu writer_calls=%u resolved=%u rejected=%u native_passthrough=1",
    kind==0?"chest":"shulker_box",static_cast<unsigned long long>(callbacks),
    static_cast<unsigned long long>(sample_.callback_id),
    sample_.instance_writer_calls,sample_.instance_writer_resolved,
    sample_.instance_writer_rejected);
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
   osmium::android::log_info(line);
  }
 }
private:
 BlockGeometryCallbackCapture sample_{};
 BlockGeometryCallbackCapture* previous_=nullptr;
 bool active_=false;
};

void call_block_renderer_native(unsigned kind,BeaconRender original,void* self,void* ctx,void* data){
 if(!original)return;
#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
 BlockInstanceWriteScopeGuard writer_scope(kind);
#endif
 const bool geometry=block_geometry_emit_hook.load(std::memory_order_acquire)&&(kind==2||kind==5);
 if(block_gl_audit_mask.load(std::memory_order_acquire)){
  BlockDrawCaptureScope capture_scope(kind);
  if(geometry){BlockGeometryCaptureScope geometry_scope(kind);original(self,ctx,data);}
  else original(self,ctx,data);
  return;
 }
 if(geometry){BlockGeometryCaptureScope geometry_scope(kind);original(self,ctx,data);}
 else original(self,ctx,data);
}

__attribute__((noinline)) void block_gl_draw_elements_audit(GLenum mode,GLsizei count,GLenum type,const void* indices){
 if(auto* capture=block_draw_capture){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  capture->record(pc,osmium::block_entity_capture::DrawApi::Elements,mode,type,count);
 }
 auto original=block_gl_draw_elements_orig;
 if(original)original(mode,count,type,indices);
}
__attribute__((noinline)) void block_gl_draw_arrays_audit(GLenum mode,GLint first,GLsizei count){
 if(auto* capture=block_draw_capture){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  capture->record(pc,osmium::block_entity_capture::DrawApi::Arrays,mode,0,count);
 }
 auto original=block_gl_draw_arrays_orig;
 if(original)original(mode,first,count);
}
__attribute__((noinline)) void block_gl_draw_range_elements_audit(GLenum mode,GLuint start,GLuint end,GLsizei count,GLenum type,const void* indices){
 if(auto* capture=block_draw_capture){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  capture->record(pc,osmium::block_entity_capture::DrawApi::RangeElements,mode,type,count);
 }
 auto original=block_gl_draw_range_elements_orig;
 if(original)original(mode,start,end,count,type,indices);
}
__attribute__((noinline)) void block_gl_draw_elements_instanced_audit(GLenum mode,GLsizei count,GLenum type,const void* indices,GLsizei instances){
 if(auto* capture=block_draw_capture){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  capture->record(pc,osmium::block_entity_capture::DrawApi::ElementsInstanced,mode,type,count,instances);
 }
 auto original=block_gl_draw_elements_instanced_orig;
 if(original)original(mode,count,type,indices,instances);
}
__attribute__((noinline)) void block_gl_draw_arrays_instanced_audit(GLenum mode,GLint first,GLsizei count,GLsizei instances){
 if(auto* capture=block_draw_capture){
  const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
  capture->record(pc,osmium::block_entity_capture::DrawApi::ArraysInstanced,mode,0,count,instances);
 }
 auto original=block_gl_draw_arrays_instanced_orig;
 if(original)original(mode,first,count,instances);
}

template<class F> bool install_block_draw_api(Hook h,const char* name,F detour,F& original){
 if(!h||!name||!raster_library)return false;
 void* target=dlsym(raster_library,name);
 void* proc=reinterpret_cast<void*>(eglGetProcAddress(name));
 const bool resolved=target&&proc&&target==proc;
 char line[256]{};
 std::snprintf(line,sizeof(line),
  "Block draw API resolve name=%s dlsym=%p egl=%p resolved=%d",name,target,proc,int(resolved));
 __android_log_print(resolved?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(resolved)osmium::android::log_info(line);else osmium::android::log_warn(line);
 if(!resolved)return false;
 const bool applied=attach(h,reinterpret_cast<uintptr_t>(target),detour,original)&&original;
 std::snprintf(line,sizeof(line),
  "Block draw API hook name=%s address=%p applied=%d original=%p",
  name,target,int(applied),reinterpret_cast<void*>(original));
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
 return applied;
}

void install_block_draw_audit(Hook h){
#ifdef OSMIUM_EBE_SUBMISSION_AUDIT
 const bool enabled=true;
#else
 const bool enabled=false;
#endif
 if(!enabled){
  (void)h;
  const char* line="Block draw API audit disabled by build; no global GLES draw hooks installed";
  __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
  osmium::android::log_info(line);
  return;
 }
 if(!h||!raster_library||raster_hooks.load(std::memory_order_acquire)!=3){
  char line[224]{};
  std::snprintf(line,sizeof(line),
   "Block draw API audit unavailable hook=%p raster_library=%p raster_hooks=%u",
   reinterpret_cast<void*>(h),raster_library,raster_hooks.load());
  __android_log_print(ANDROID_LOG_WARN,"Osmium","%s",line);
  osmium::android::log_warn(line);
  return;
 }
 unsigned mask=0;
 if(install_block_draw_api(h,"glDrawElements",block_gl_draw_elements_audit,block_gl_draw_elements_orig))mask|=1u;
 if(install_block_draw_api(h,"glDrawArrays",block_gl_draw_arrays_audit,block_gl_draw_arrays_orig))mask|=2u;
 if(install_block_draw_api(h,"glDrawRangeElements",block_gl_draw_range_elements_audit,block_gl_draw_range_elements_orig))mask|=4u; if(install_block_draw_api(h,"glDrawElementsInstanced",block_gl_draw_elements_instanced_audit,block_gl_draw_elements_instanced_orig))mask|=8u;
 if(install_block_draw_api(h,"glDrawArraysInstanced",block_gl_draw_arrays_instanced_audit,block_gl_draw_arrays_instanced_orig))mask|=16u;
 block_gl_audit_mask.store(mask,std::memory_order_release);
 char line[160]{};
 std::snprintf(line,sizeof(line),
  "Block draw API audit installed mask=0x%x observation_only=1 renderdragon_override=0",mask);
 __android_log_print(mask?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(mask)osmium::android::log_info(line);else osmium::android::log_warn(line);
}

template<unsigned K> void block_render(void* self,void* ctx,void* data){
 auto original=block_original[K];if(!original)return;
 ++block_render_calls;
 if(!block_first_seen[K].exchange(true,std::memory_order_relaxed)){
  char line[192]{};
  std::snprintf(line,sizeof(line),"Block renderer callback active type=%s original=%p",vita::block_proofs[K].name,reinterpret_cast<void*>(original));
  osmium::android::log_info(line);
 }
 int radius=block_radius.load(std::memory_order_relaxed);
 const bool occlude=(K==2||K==5)&&occlusion_enabled.load()&&occlusion_proof.load();
 if((radius||occlude)&&client_world.load(std::memory_order_acquire)&&self&&ctx&&data){
  ++block_calls;
  const auto epoch=world_epoch.load(std::memory_order_acquire);
  uintptr_t table=0;void* storage=nullptr;void* render_pos=nullptr;void* source=nullptr;
  std::array<int,3> pos{};std::array<float,3> eye{},origin{},relative{};
  if(read(self,0,table)&&table==block_tables[K]&&read(data,0,source)&&source&&
    read(data,24,render_pos)&&render_pos&&read(data,32,pos)&&read(render_pos,0,relative)&&
    read(ctx,0xa8,storage)&&storage&&read(storage,0x20,origin)&&read(storage,0x2c,eye)&&
    osmium::native_actor_squared(eye,eye)>=0&&osmium::native_actor_squared(origin,origin)>=0){
   // Match block position against the same render-origin transform, rejecting
   // inventory previews, missing packet fields and other coordinate spaces.
   bool verified=true;double squared=0;
   for(unsigned j=0;j<3;++j){
    double absolute=pos[j], delta=absolute-origin[j]-relative[j];
    if(std::abs(absolute)>31000000||!std::isfinite(delta)||std::abs(delta)>2)verified=false;
    // nearest point of a conservatively expanded block-entity box
    double d=std::max(0.0,std::abs(absolute+0.5-eye[j])-1.5);squared+=d*d;
   }
   if(verified&&radius&&squared>double(radius)*radius&&epoch==world_epoch.load(std::memory_order_acquire)&&radius==block_radius.load()){
    ++block_skips;++block_kind_skips[K];return;
   }
   if(verified&&occlude&&squared<=24*24){
    const auto tick=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    if(block_occ_budget.admit(tick)){
     ++block_occ_admitted;
     occ::Bounds b{};for(unsigned j=0;j<3;++j){b.lo[j]=pos[j]-1.0;b.hi[j]=pos[j]+2.0;}
     occ::CellCache cells{16};
     if(region_occluded(source,eye,b,cells,OccRoute::Block,osmium::ebe::OcclusionBudget::cell_queries_per_check)&&epoch==world_epoch.load()&&occlusion_enabled.load()&&client_world.load()){++occ_blocks;return;}
    }else ++block_occ_deferred;
   }
   if(!verified)++block_rejects;
  }else ++block_rejects;
 }
 ++block_forwarded;
 call_block_renderer_native(K,original,self,ctx,data);
}
__attribute__((noinline)) void block_shared_native_render_audit(
 void* a0,void* a1,void* a2,void* a3,void* a4,void* a5){
 auto original=block_shared_native_original;
 if(!original)return;
 const auto pc=reinterpret_cast<uintptr_t>(
  __builtin_extract_return_addr(__builtin_return_address(0)));
 const auto base=block_shared_native_base.load(std::memory_order_acquire);
 unsigned kind=2;
 if(block_shared_native_hook.load(std::memory_order_acquire)&&base&&pc==base+0x9fb10c4)kind=0; // chest
 else if(block_shared_native_hook.load(std::memory_order_acquire)&&base&&pc==base+0x9fbfa98)kind=1; // shulker
 if(kind<2){
  const uint64_t samples=block_shared_native_samples[kind].fetch_add(1,std::memory_order_relaxed)+1;
  if(samples==1||samples==64||samples==256||samples==1024){
   uintptr_t vtable=0,virtual_c8=0;
   uint64_t arg0_word0=0,arg0_word1=0;
   const bool object_read=read(a2,0,vtable);
   const bool virtual_read=object_read&&vtable&&read(reinterpret_cast<void*>(vtable),0xc8,virtual_c8);
   const bool arg0_read0=read(a0,0,arg0_word0);
   const bool arg0_read1=read(a0,8,arg0_word1);
   char line[512]{};
   std::snprintf(line,sizeof(line),
    "Block native route type=%s samples=%llu return_pc=%p context=%p vtable=%p vcall_c8=%p vcall_read=%d arg0=%p arg0_words_read=%d%d arg0_words=%016llx,%016llx",
    kind==0?"chest":"shulker_box",
    static_cast<unsigned long long>(samples),
    reinterpret_cast<void*>(pc),a2,
    reinterpret_cast<void*>(vtable),reinterpret_cast<void*>(virtual_c8),
    int(virtual_read),a0,int(arg0_read0),int(arg0_read1),
    static_cast<unsigned long long>(arg0_word0),
    static_cast<unsigned long long>(arg0_word1));
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
   osmium::android::log_info(line);
  }
 }
 original(a0,a1,a2,a3,a4,a5);
}

bool direct_bl_targets(uintptr_t pc,uintptr_t expected){
 uint32_t word=0;
 if(!read(reinterpret_cast<void*>(pc),0,word)||(word&0xfc000000u)!=0x94000000u)return false;
 int64_t immediate=static_cast<int64_t>(word&0x03ffffffu);
 if(immediate&0x02000000ll)immediate-=0x04000000ll;
 const auto target=static_cast<uintptr_t>(static_cast<intptr_t>(pc)+immediate*4);
 return target==expected;
}

__attribute__((noinline)) void framebuilder_chunk_geometry_insert_audit(void* builder,const void* description){
 auto original=framebuilder_chunk_geometry_insert_original;
 if(!original)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const auto base=framebuilder_chunk_geometry_insert_base.load(std::memory_order_acquire);
 const auto calls=framebuilder_chunk_geometry_insert_calls.fetch_add(1,std::memory_order_relaxed)+1;
 framebuilder_chunk_geometry_last_return_pc.store(pc,std::memory_order_relaxed);
 if(base&&pc==base+vita::framebuilder_chunk_geometry_return_rva){
  const auto exact=framebuilder_chunk_geometry_known_callsite.fetch_add(1,std::memory_order_relaxed)+1;
  if(exact==1||exact==64||exact==256||exact==1024){
   char line[320]{};
   std::snprintf(line,sizeof(line),
    "BBE FrameBuilder chunk geometry insert calls=%llu known_callsite=%llu builder=%p description=%p return_pc=%p opaque=1 passthrough=1",
    static_cast<unsigned long long>(calls),static_cast<unsigned long long>(exact),builder,description,reinterpret_cast<void*>(pc));
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
   osmium::android::log_info(line);
  }
 }else framebuilder_chunk_geometry_other_callsite.fetch_add(1,std::memory_order_relaxed);
 // The description is intentionally opaque; forward both ABI arguments unchanged.
 original(builder,description);
}

void install_framebuilder_chunk_geometry_audit(Hook h,const Image& im){
#ifdef OSMIUM_BBE_FRAMEBUILDER_AUDIT
 const auto at=[&](uintptr_t r){return im.base+r;};
 const uintptr_t target=at(vita::framebuilder_chunk_geometry_insert_rva);
 const uintptr_t caller=at(vita::framebuilder_chunk_geometry_caller_rva);
 const auto exact_ro_string=[&](uintptr_t rva,const char* value){
  const uintptr_t address=at(rva);const size_t length=std::strlen(value)+1;
  for(const auto range:im.ro)if(contains(range,address,length)&&
   std::memcmp(reinterpret_cast<const void*>(address),value,length)==0)return true;
  return false;
 };
 constexpr const char* header="D:/a/_work/1/s/handheld/src-deps/MinecraftRenderer/include/MinecraftRenderer/framebuilder/FrameBuilder.h";
 constexpr const char* method="void mce::framebuilder::FrameBuilder::insert(const TDescription &) [TDescription = mce::framebuilder::RenderChunkGeometryDescription]";
 constexpr const char* label="FrameBuilder - Insert";
 const bool strings=exact_ro_string(vita::framebuilder_header_string_rva,header)&&
  exact_ro_string(vita::framebuilder_chunk_insert_name_rva,method)&&
  exact_ro_string(vita::framebuilder_insert_log_label_rva,label);
 const bool proof=h&&strings&&
  im.executable(target,sizeof(vita::framebuilder_chunk_geometry_insert_words))&&
  words_at(im,target,vita::framebuilder_chunk_geometry_insert_words)&&
  im.executable(caller-8,16)&&
  instruction(caller-8)==vita::framebuilder_chunk_geometry_description_arg_word&&
  instruction(caller-4)==vita::framebuilder_chunk_geometry_builder_arg_word&&
  instruction(caller)==vita::framebuilder_chunk_geometry_call_word&&
  direct_bl_targets(caller,target)&&
  instruction(caller+4)==vita::framebuilder_chunk_geometry_after_call_word&&
  im.executable(target+vita::framebuilder_chunk_geometry_return_instruction_offset,4)&&
  instruction(target+vita::framebuilder_chunk_geometry_return_instruction_offset)==vita::framebuilder_chunk_geometry_return_word;
 framebuilder_chunk_geometry_insert_base.store(proof?im.base:0,std::memory_order_release);
 const bool applied=proof&&attach(h,target,framebuilder_chunk_geometry_insert_audit,framebuilder_chunk_geometry_insert_original)&&framebuilder_chunk_geometry_insert_original;
 framebuilder_chunk_geometry_insert_hook.store(applied,std::memory_order_release);
 char line[320]{};
 std::snprintf(line,sizeof(line),"BBE FrameBuilder chunk geometry audit target=%p caller=%p strings=%d proof=%d hook=%d observation_only=1 description_opaque=1",
  reinterpret_cast<void*>(target),reinterpret_cast<void*>(caller),int(strings),int(proof),int(applied));
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
#else
 (void)h;(void)im;
 const char* line="BBE FrameBuilder chunk geometry audit disabled by build";
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);osmium::android::log_info(line);
#endif
}

void install_block_instance_writer_audit(Hook h,const Image& im){
#if defined(OSMIUM_EBE_INSTANCE_AUDIT) || defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
 const auto at=[&](uintptr_t r){return im.base+r;};
 const uintptr_t target=at(vita::block_instance_writer_rva);
 const bool geometry_ready=block_geometry_emit_hook.load(std::memory_order_acquire);
 bool feature_ready=false;
#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
 feature_ready=true;
 constexpr bool dedup_compiled=true;
#else
 constexpr bool dedup_compiled=false;
#endif
#if defined(OSMIUM_EBE_INSTANCE_AUDIT)
 feature_ready=feature_ready||geometry_ready;
#endif
 const bool proof=h&&feature_ready&&
  im.executable(target,sizeof(vita::block_instance_writer_words))&&
  words_at(im,target,vita::block_instance_writer_words)&&
  im.executable(at(vita::block_instance_writer_calls[0]),4)&&
  direct_bl_targets(at(vita::block_instance_writer_calls[0]),target)&&
  im.executable(at(vita::block_instance_writer_calls[1]),4)&&
  direct_bl_targets(at(vita::block_instance_writer_calls[1]),target);
 block_instance_writer_base.store(proof?im.base:0,std::memory_order_release);
 const bool applied=proof&&attach(h,target,block_instance_writer_audit,
                                  block_instance_writer_original)&&
                    block_instance_writer_original;
 block_instance_writer_hook.store(applied,std::memory_order_release);
 char line[384]{};
 std::snprintf(line,sizeof(line),
  "Block Entity instance writer target=%p callsites=%p,%p geometry_ready=%d proof=%d hook=%d dedup_compiled=%d chest_only=1",
  reinterpret_cast<void*>(target),reinterpret_cast<void*>(at(vita::block_instance_writer_calls[0])),
  reinterpret_cast<void*>(at(vita::block_instance_writer_calls[1])),
  int(geometry_ready),int(proof),int(applied),int(dedup_compiled));
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
#else
 (void)h;(void)im;
 const char* line="Block Entity instance writer optimization disabled by build";
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
 osmium::android::log_info(line);
#endif
}

void install_block_geometry_emit_audit(Hook h,const Image& im){
#ifdef OSMIUM_EBE_GEOMETRY_AUDIT
 const auto at=[&](uintptr_t r){return im.base+r;};
 const uintptr_t target=at(vita::block_geometry_emit_rva);
 bool chest_sites=h&&im.executable(target,sizeof(vita::block_geometry_emit_words))&&
  words_at(im,target,vita::block_geometry_emit_words);
 bool shulker_sites=chest_sites;
 for(auto call:vita::block_geometry_chest_calls)
  chest_sites=chest_sites&&im.executable(at(call),4)&&direct_bl_targets(at(call),target);
 for(auto call:vita::block_geometry_shulker_calls)
  shulker_sites=shulker_sites&&im.executable(at(call),4)&&direct_bl_targets(at(call),target);
 const bool proof=chest_sites&&shulker_sites;
 block_geometry_emit_base.store(proof?im.base:0,std::memory_order_release);
 const bool applied=proof&&attach(h,target,block_geometry_emit_audit,block_geometry_emit_original)&&block_geometry_emit_original;
 block_geometry_emit_hook.store(applied,std::memory_order_release);
 char line[256]{};
 std::snprintf(line,sizeof(line),
  "Block Entity geometry ingress target=%p proof=%d chest_sites=10/10 shulker_sites=5/5 hook=%d",
  reinterpret_cast<void*>(target),int(proof),int(applied));
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
#else
 (void)h;(void)im;
 const char* line="Block Entity geometry ingress audit disabled by build";
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
 osmium::android::log_info(line);
#endif
}


__attribute__((noinline)) void block_chest_virtual_render_audit(void* self,void* context){
 auto original=block_chest_virtual_original;if(!original)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const auto base=block_shared_native_base.load(std::memory_order_acquire);
 if(base&&pc==base+0x9fa1fc4){
  const auto n=block_virtual_calls[0].fetch_add(1,std::memory_order_relaxed)+1;
  if(n==1||n==64||n==256||n==1024){
   char line[192]{};std::snprintf(line,sizeof(line),
    "Block virtual render type=chest samples=%llu caller=shared_helper self=%p context=%p",
    static_cast<unsigned long long>(n),self,context);
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);osmium::android::log_info(line);
  }
 }
 original(self,context);
}
__attribute__((noinline)) void block_shulker_virtual_render_audit(void* self,void* context){
 auto original=block_shulker_virtual_original;if(!original)return;
 const auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
 const auto base=block_shared_native_base.load(std::memory_order_acquire);
 if(base&&pc==base+0x9fa1fc4){
  const auto n=block_virtual_calls[1].fetch_add(1,std::memory_order_relaxed)+1;
  if(n==1||n==64||n==256||n==1024){
   char line[192]{};std::snprintf(line,sizeof(line),
    "Block virtual render type=shulker_box samples=%llu caller=shared_helper self=%p context=%p",
    static_cast<unsigned long long>(n),self,context);
   __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);osmium::android::log_info(line);
  }
 }
 original(self,context);
}

void install_block_virtual_render_audit(Hook h,const Image& im){
#ifdef OSMIUM_EBE_VIRTUAL_RENDER_AUDIT
 constexpr uint32_t chest_entry[]={0xd10483ff,0xfd006be8,0xa90e7bfd,0xa90f5ffc,0xa91057f6,0xa9114ff4,0x910383fd,0xd53bd055,0x52800037,0x1e261008,0xf94016a8,0xaa0003f3};
 constexpr uint32_t shulker_entry[]={0xd10343ff,0xa90a7bfd,0xa90b57f6,0xa90c4ff4,0x910283fd,0xd53bd055,0x52800109,0xaa0103f4,0xf94016a8,0xaa0003f3,0x910023e1,0xf81f83a8};
 const auto at=[&](uintptr_t r){return im.base+r;};
 const bool target_proof=im.executable(at(0x9fc26e8),sizeof(chest_entry))&&
  im.executable(at(0x9fc2ffc),sizeof(shulker_entry))&&
  words_at(im,at(0x9fc26e8),chest_entry)&&words_at(im,at(0x9fc2ffc),shulker_entry);
 // Do not hook these virtual targets yet: the shared helper ignores x0 after
 // the indirect call, so the complete return contract for other callers is
 // not established. The shared-route observer records the live vtable+0xc8
 // target without changing the virtual function's return ABI.
 block_virtual_hook_mask.store(0,std::memory_order_release);
 char line[320]{};std::snprintf(line,sizeof(line),
  "Block virtual targets chest=%p shulker=%p prologues_verified=%d hooks=withheld reason=return_abi_unproven shared_route=%d",
  reinterpret_cast<void*>(at(0x9fc26e8)),reinterpret_cast<void*>(at(0x9fc2ffc)),
  int(target_proof),int(block_shared_native_hook.load(std::memory_order_acquire)));
 __android_log_print(target_proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(target_proof)osmium::android::log_info(line);else osmium::android::log_warn(line);
#else
 (void)h;(void)im;
 const char* line="Block virtual render audit disabled by build";
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);osmium::android::log_info(line);
#endif
}

void install_block_shared_native_route_audit(Hook h,const Image& im){
#ifdef OSMIUM_EBE_NATIVE_ROUTE_AUDIT
 const auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t helper_entry[]={
  0xd10303ff,0xa9067bfd,0xf9003bfb,0xa90867fa,
  0xa9095ff8,0xa90a57f6,0xa90b4ff4,0x910183fd,
  0xd53bd05b,0xaa0003f4,0xaa0203e0,0xf9401768
 };
 // Exact indirect dispatch: load vtable from x21, pass x21 as x0 and
 // helper's original x20 as x1, load slot +0xc8, then BLR. This proves
 // the two incoming argument registers but not the callee's return contract.
 constexpr uint32_t virtual_dispatch[]={
  0xf94002a8,0xaa1503e0,0xaa1403e1,0xf9406508,0xd63f0100
 };
 const uintptr_t target=at(0x9fa1f64);
 const bool proof=h&&im.executable(target,sizeof(helper_entry))&&
  words_at(im,target,helper_entry)&&
  words_at(im,at(0x9fa1fb0),virtual_dispatch)&&
  im.executable(at(0x9fb10c0))&&im.executable(at(0x9fbfa94))&&
  direct_bl_targets(at(0x9fb10c0),target)&&
  direct_bl_targets(at(0x9fbfa94),target);
 block_shared_native_base.store(proof?im.base:0,std::memory_order_release);
 const bool applied=proof&&attach(h,target,block_shared_native_render_audit,
                                  block_shared_native_original)&&
                    block_shared_native_original;
 block_shared_native_hook.store(applied,std::memory_order_release);
 char line[320]{};
 std::snprintf(line,sizeof(line),
  "Block native route hook address=%p proof=%d applied=%d original=%p chest_call=%p shulker_call=%p",
  reinterpret_cast<void*>(target),int(proof),int(applied),
  reinterpret_cast<void*>(block_shared_native_original),
  reinterpret_cast<void*>(at(0x9fb10c0)),reinterpret_cast<void*>(at(0x9fbfa94)));
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
 if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
#else
 (void)h;(void)im;
 const char* line="Block native route audit disabled by build";
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
 osmium::android::log_info(line);
#endif
}

void install_block2671(Hook h,const Image& im){
 block_mask.store(0,std::memory_order_release);
 char start_line[192]{};
 std::snprintf(start_line,sizeof(start_line),"Block renderer installation started image_base=%p",reinterpret_cast<void*>(im.base));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",start_line);
 osmium::android::log_info(start_line);
 constexpr auto& proofs=vita::block_proofs;
 const BeaconRender replacements[]={block_render<0>,block_render<1>,block_render<2>,block_render<3>,block_render<4>,block_render<5>,block_render<6>};
 for(unsigned k=0;k<7;++k){
  const auto& p=proofs[k];uintptr_t table=im.base+p.table,entry=im.base+p.entry,slot=0;
  bool proof=words_at(im,entry,p.entry_words)&&words_at(im,im.base+p.ctor,p.ctor_words)&&words_at(im,im.base+p.asset,p.asset_words)&&
   contains(im.relro,table,32)&&read(reinterpret_cast<void*>(table),24,slot)&&slot==entry;
  block_tables[k]=table;
  bool applied=proof&&attach(h,entry,replacements[k],block_original[k]);
  if(applied)block_mask.fetch_or(1u<<k);
  char line[224]{};
  std::snprintf(line,sizeof(line),"Block renderer hook type=%s address=%p verified=%d applied=%d original=%p",p.name,reinterpret_cast<void*>(entry),int(proof),int(applied),reinterpret_cast<void*>(block_original[k]));
  __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s",line);
  if(applied)osmium::android::log_info(line);else osmium::android::log_warn(line);
 }
 char end_line[128]{};
 std::snprintf(end_line,sizeof(end_line),"Block renderer installation complete hook_mask=0x%02x static_batch_backend=disabled",block_mask.load());
 __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",end_line);
 osmium::android::log_info(end_line);
}
void install_beacon2671(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t ctor[]={0x9004e028,0x91060108,0xaa1303f5,0x910062c9,0xf10002df,0xf907d7f4,0xf80b86a8};
 constexpr uint32_t opaque[]={0x90fbfc29,0x910a6129};
 constexpr uint32_t transparent[]={0x90fc07e9,0x911c5529};
 constexpr uint32_t render[]={0xd10303ff,0x6d042beb,0x6d0523e9,0xa9067bfd,0xf9003bfb,0xa90867fa,0xa9095ff8,0xa90a57f6,0xa90b4ff4,0x910183fd};
 constexpr uint32_t segment[]={0xd10203ff,0x6d013bef,0x6d0233ed,0x6d032beb,0x6d0423e9,0xa9057bfd,0xf90033f5,0xa9074ff4,0x910143fd};
 constexpr uint32_t camera[]={0xf9405408,0x9100b100,0xd65f03c0};
 constexpr uint32_t position[]={0x91002000,0xd65f03c0};
 constexpr uint32_t actor_get[]={0xf94002e8,0xaa1703e0,0x1e204008,0xf9400108,0xd63f0100,0xf9400008,0xaa0003f7,0xf9404508,0x528002a1,0xd63f0100};
 uintptr_t slot=0;
 bool proof=words_at(im,at(0x9fa3138),ctor)&&words_at(im,at(0x9fa324c),opaque)&&words_at(im,at(0x9fa32c8),transparent)&&words_at(im,at(0x9fa0c48),render)&&words_at(im,at(0x9fa0fe0),segment)&&words_at(im,at(0xa29e9f0),camera)&&words_at(im,at(0x1089077c),position)&&words_at(im,at(0x9fa0ce0),actor_get)&&contains(im.relro,at(0x13ba7180),32)&&read(reinterpret_cast<void*>(at(0x13ba7180)),24,slot)&&slot==at(0x9fa0c48)&&particle_edge(im,at(0x9fa0d30),at(0xa29e9f0))&&particle_edge(im,at(0x9fa0d3c),at(0x1089077c))&&particle_edge(im,at(0x9fa0e48),at(0x9fa0fe0));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Beacon render proof=%d slot=%p",int(proof),reinterpret_cast<void*>(slot));
 if(!proof||!im.executable(at(0x9fa0cc8))||instruction(at(0x9fa0cc8))!=0xf94006d7)return;
 beacon_image=im;unsigned mask=0;
 if(attach(h,at(0x9fa0fe0),beacon_segment,beacon_segment_orig))mask|=2;
 if(mask&&attach(h,at(0x9fa0c48),beacon_render,beacon_render_orig))mask|=1;
 beacon_hooks=mask;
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
 // The exact supplied 26.71 binary has one matching routine. Its own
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
   // tail-dispatch argument contract verified in the supplied 26.71 ELF.
   constexpr uint32_t alt[]={0xd101c3ff,0xa9017bfd,0xa9026ffc,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910043fd,0x39462008,0x34001088,0xf9400868,0xaa0303f4,0xb4001028,0xb9400048,0xaa0203f5,0x7100191f,0x54000fa8,0xaa0003f6,0xaa0403e0,0xaa0403f3,0xaa0103f7,0x95749fe1};
   constexpr uint32_t args[]={0xaa1503e2,0xaa1403e3,0xaa1303e4,0x52800026};
   bool alt_proof=words_at(im,at(0x983d79c),alt)&&words_at(im,at(0x983d98c),args)&&particle_edge(im,at(0x983d7f0),at(0xf565774));
   constexpr uintptr_t alt_sites[]={0x983c790,0x983c7bc,0x983c7e8,0x983c814,0x983c840};for(unsigned k=0;k<5;++k){auto site=alt_sites[k];alt_proof=alt_proof&&particle_edge(im,at(site),at(0x983d79c))&&instruction(at(site-4))==(k?0xb81103b3u:0xb81103bfu)&&(!k||instruction(at(site-0x20))==(0x52800013u+(k<<5)));}
   OSMIUM_RELEASE_INFO("Osmium","actor normal pass proof=%d alternate pass proof=%d",int(pass_proof),int(alt_proof));
   unsigned mask=0;
   if(pass_proof&&attach(h,at(0x983da84),actor_submit,actor_submit_orig))mask|=1;
   if(alt_proof&&attach(h,at(0x983d79c),actor_submit_alt,actor_submit_alt_orig))mask|=2;
   actor_submit_hook=mask;actor_distance_ready=false; // 26.70 route retired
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
 OSMIUM_RELEASE_INFO("Osmium","entity distance test ready=%d; opaque world/AABB bridge unresolved",int(actor_distance_ready.load()));
 OSMIUM_RELEASE_INFO("Osmium","modern particle hook mask=%u signature/edge proof=%d",modern2670_hooks.load(),int(edges&&straight));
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
 constexpr unsigned char expected[]={0xfe,0x42,0xaf,0x5,0x77,0x97,0x17,0x40,0xc9,0x2f,0xf1,0x8c,0xd3,0x29,0x78,0xef,0x42,0x87,0xd8,0x24};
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
void install_actor2671(Hook h,const Image& im){
 auto at=[&](uintptr_t r){return im.base+r;};
 constexpr uint32_t world[]={0xd10783ff,0xfd00abee,0x6d15b3ed,0x6d16abeb,0x6d17a3e9,0xa918fbfd,0xf900cffc,0xa91a67fa,0xa91b5ff8,0xa91c57f6,0xa91d4ff4,0x910623fd,0xd53bd057,0xaa0003f3,0xaa0203f4,0xf94016e8,0xaa0103f5};
 constexpr uint32_t world_eye[]={0xf9422268,0x2f00e40c,0x2f00e40d,0x2f00e40e,0xbd461d09,0xbd46210a,0xbd462900,0xbd462d01,0xbd46250b,0xbd463102};
 constexpr uint32_t world_a[]={0xaa1603e0,0xaa1303e1,0xaa1803e2,0x946af22a};
 constexpr uint32_t world_b[]={0xaa1603e0,0xaa1303e1,0xaa1803e2,0x946af206};
 constexpr uint32_t setter[]={0xf9405408,0xb9400829,0xf940002a,0xb9003509,0xf802c10a,0xd65f03c0};
 constexpr uint32_t setter_a[]={0x911872a1,0xaa1303e0,0x97d40e65,0x9118a2a1,0xaa1303e0,0x97d40e5c};
 constexpr uint32_t setter_b[]={0x91187361,0xaa1303e0,0x97d3a35c,0x9118a361,0xaa1303e0,0xf9000be1,0x97d3a352};
 constexpr uint32_t outer[]={0xd10543ff,0xfd0063ec,0x6d0d2beb,0x6d0e23e9,0xa90f7bfd,0xa9106ffc,0xa91167fa,0xa9125ff8,0xa91357f6,0xa9144ff4,0x9103c3fd,0xd53bd048,0xaa0203f3,0xaa0103f4,0xf90003e8,0xaa0003f5};
 constexpr uint32_t translation[]={0x2d420660,0x2d401003,0xbd401a62};
 constexpr uint32_t outer_call[]={0x9405c93f,0xaa0003e4,0x9101c3e1,0x910143e3,0xaa1903e0,0xaa1303e2,0x97dd1e9d};
 constexpr uint32_t eye[]={0xf9405408,0x9100b100,0xd65f03c0};
 constexpr uint32_t pos[]={0xf9411800,0xd65f03c0};
 constexpr uint32_t dist[]={0x2d400f00,0x2d400801,0x1e203820,0x1e233841,0xbd400802,0xbd400b03,0xaa1303e0,0x1e233842,0x1e200800,0x1e210821,0x1e212800,0x1e220841,0x1e212800};
 constexpr uint32_t bounds[]={0xf9411c00,0xd65f03c0};
 constexpr uint32_t bounds_use[]={0x2d400801,0xd10053a1,0x2d411003,0x910083e2,0x2d421805};
 constexpr uint32_t player[]={0xf9400809,0x5284b1ea,0x72bf2baa,0xa943a12b,0xcb0b0108,0xd343fd08,0x51000508,0x8a0a010c,0xb9401808,0x8b0c0d6b,0xf940292c,0xf940016b,0xb100057f,0x54000340,0x8b0b158b,0xb940096d,0x6b0a01bf,0x54ffff41,0xf9402d29,0xeb09017f,0x54000260,0xf9400969,0xb4000229,0xa940ad29,0xd34b450a,0xcb09016b,0xeb8b0d5f,0x54000182,0xf86a7929,0xb4000149,0x9240450a,0x120e3508,0x9240294a,0xb86a7929,0x4a080128,0x12bfff89,0x6b09011f,0x1a9f27e0,0xd65f03c0,0x2a1f03e0};
 constexpr uint32_t category[]={0xb9422808,0x6a28003f,0x1a9f17e0,0xd65f03c0};
 constexpr uint32_t normal[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xaa0003f7,0xaa0403e0,0xaa0403f3,0xaa0303f4,0xaa0203f5,0xaa0103f6,0x9574a243};
 constexpr uint32_t alt[]={0xd101c3ff,0xa9017bfd,0xa9026ffc,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910043fd,0x39462008,0x34001088,0xf9400868,0xaa0303f4,0xb4001028,0xb9400048,0xaa0203f5,0x7100191f,0x54000fa8,0xaa0003f6,0xaa0403e0,0xaa0403f3,0xaa0103f7,0x9574a2f5};
 constexpr uint32_t packet_accessor[]={0xf9400000,0xd65f03c0};
 constexpr uint32_t packet_owner[]={0xf9400276};
 bool proof=words_at(im,at(0xa102574),packet_accessor)&&words_at(im,at(0xa119180),packet_owner)&&
  particle_edge(im,at(0x9861b20),at(0xa102574));
 proof=proof&&words_at(im,at(0xad69980),world);
 proof=proof&&words_at(im,at(0xad699f0),world_eye);
 proof=proof&&words_at(im,at(0x92ad0cc),world_a);
 proof=proof&&words_at(im,at(0x92ad15c),world_b);
 proof=proof&&words_at(im,at(0xa29e9d8),setter);
 proof=proof&&words_at(im,at(0xad9b03c),setter_a);
 proof=proof&&words_at(im,at(0xadb5c60),setter_b);
 proof=proof&&words_at(im,at(0xa1190f0),outer);
 proof=proof&&words_at(im,at(0xa11948c),translation);
 proof=proof&&words_at(im,at(0xa119ec0),outer_call);
 proof=proof&&words_at(im,at(0xa29e9f0),eye);
 proof=proof&&words_at(im,at(0xf589db8),pos);
 proof=proof&&words_at(im,at(0xa094cf0),dist);
 proof=proof&&words_at(im,at(0xf58ded4),bounds);
 proof=proof&&words_at(im,at(0x80dfb00),bounds_use);
 proof=proof&&words_at(im,at(0xf5909e0),player);
 proof=proof&&words_at(im,at(0xf585e40),category);
 proof=proof&&words_at(im,at(0x9863088),normal);
 proof=proof&&words_at(im,at(0x9862da0),alt);
 constexpr uintptr_t normal_sites[]={0x98626c0,0x98626ec,0x9862718,0x9862744,0x9862770};
 constexpr uintptr_t alt_sites[]={0x9861d94,0x9861dc0,0x9861dec,0x9861e18,0x9861e44};
 constexpr uint32_t normal_site_0[]={0xb81103bf,0x94000272};
 proof=proof&&words_at(im,at(0x98626bc),normal_site_0);
 constexpr uint32_t normal_site_1[]={0x52800035,0x9574ef1a,0xaa0003e1,0xd103c3a2,0xaa1703e0,0xaa1403e3,0xaa1903e4,0xb81103b5,0x94000267};
 proof=proof&&words_at(im,at(0x98626cc),normal_site_1);
 constexpr uint32_t normal_site_2[]={0x52800055,0x9574ef0f,0xaa0003e1,0xd103c3a2,0xaa1703e0,0xaa1403e3,0xaa1903e4,0xb81103b5,0x9400025c};
 proof=proof&&words_at(im,at(0x98626f8),normal_site_2);
 constexpr uint32_t normal_site_3[]={0x52800075,0x9574ef04,0xaa0003e1,0xd103c3a2,0xaa1703e0,0xaa1403e3,0xaa1903e4,0xb81103b5,0x94000251};
 proof=proof&&words_at(im,at(0x9862724),normal_site_3);
 constexpr uint32_t normal_site_4[]={0x52800095,0x9574eef9,0xaa0003e1,0xd103c3a2,0xaa1703e0,0xaa1403e3,0xaa1903e4,0xb81103b5,0x94000246};
 proof=proof&&words_at(im,at(0x9862750),normal_site_4);
 constexpr uint32_t alt_site_0[]={0xb81103bf,0x94000403};
 proof=proof&&words_at(im,at(0x9861d90),alt_site_0);
 constexpr uint32_t alt_site_1[]={0x52800033,0x9574f165,0xaa0003e1,0xd103c3a2,0xaa1503e0,0xaa1403e3,0xaa1903e4,0xb81103b3,0x940003f8};
 proof=proof&&words_at(im,at(0x9861da0),alt_site_1);
 constexpr uint32_t alt_site_2[]={0x52800053,0x9574f15a,0xaa0003e1,0xd103c3a2,0xaa1503e0,0xaa1403e3,0xaa1903e4,0xb81103b3,0x940003ed};
 proof=proof&&words_at(im,at(0x9861dcc),alt_site_2);
 constexpr uint32_t alt_site_3[]={0x52800073,0x9574f14f,0xaa0003e1,0xd103c3a2,0xaa1503e0,0xaa1403e3,0xaa1903e4,0xb81103b3,0x940003e2};
 proof=proof&&words_at(im,at(0x9861df8),alt_site_3);
 constexpr uint32_t alt_site_4[]={0x52800093,0x9574f144,0xaa0003e1,0xd103c3a2,0xaa1503e0,0xaa1403e3,0xaa1903e4,0xb81103b3,0x940003d7};
 proof=proof&&words_at(im,at(0x9861e24),alt_site_4);
 constexpr uint32_t normal_tail[]={0xaa1703e0,0xaa1603e1,0xaa1503e2,0xaa1403e3,0xaa1303e4,0xa9454ff4,0xa94457f6,0xa9435ff8,0xa94267fa,0xa9416ffc,0xa8c67bfd,0x140009e6};
 constexpr uint32_t alt_tail[]={0xb85fc3a5,0xaa1603e0,0xaa1703e1,0xaa1503e2,0xaa1403e3,0xaa1303e4,0x52800026,0xa9464ff4,0xa94557f6,0xa9445ff8,0xa94367fa,0xa9426ffc,0xa9417bfd,0x9101c3ff,0x140000b9};
 constexpr uint32_t normal_draw[]={0xd104c3ff,0xfd0063e8,0xa90d7bfd,0xa90e6ffc,0xa90f67fa,0xa9105ff8,0xa91157f6,0xa9124ff4,0x910343fd,0xd53bd05b,0xaa0103f4,0xaa0303f5,0xf9401768,0xaa0203fc,0xaa0003e1,0xd10103a0,0xaa0303e2,0xaa1403e3,0xaa0403f8,0xf81e03a8};
 constexpr uint32_t alt_draw[]={0xa9ba7bfd,0xa9016ffc,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xd10e43ff,0xd53bd05b,0xaa0103f9,0xaa0303fc,0xf9401768,0xaa0203fa,0xaa0003e1,0xd10283a0,0xaa0303e2,0xaa1903e3,0x2a0603f7,0x2a0503f3,0xaa0403f8,0xf81e83a8,0x94000715};
 proof=proof&&words_at(im,at(0x9863210),normal_tail);
 proof=proof&&words_at(im,at(0x9862f84),alt_tail);
 proof=proof&&words_at(im,at(0x98659d4),normal_draw);
 proof=proof&&words_at(im,at(0x98632a0),alt_draw);
 for(auto pc:normal_sites)proof=proof&&particle_edge(im,at(pc),at(0x9863088));
 for(auto pc:alt_sites)proof=proof&&particle_edge(im,at(pc),at(0x9862da0));
 proof=proof&&particle_edge(im,at(0xa119ed8),at(0x986194c))&&
   particle_edge(im,at(0xa094ce0),at(0xa29e9f0))&&particle_edge(im,at(0xa094cec),at(0xf589db8))&&   particle_edge(im,at(0x80dfafc),at(0xf58ded4))&&
   particle_edge(im,at(0x9863504),at(0xf5909e0))&&
   instruction(at(0xa119630))==0x52800041&&particle_edge(im,at(0xa119634),at(0xf585e40))&&
   particle_edge(im,at(0x92ad0d8),at(0xad69980))&&particle_edge(im,at(0x92ad168),at(0xad69980))&&
   particle_edge(im,at(0xad9b044),at(0xa29e9d8))&&particle_edge(im,at(0xadb5c68),at(0xa29e9d8));
 __android_log_print(proof?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","Entity distance 26.71 proof=%d outer=%p normal=%p alternate=%p",int(proof),reinterpret_cast<void*>(at(0xa1190f0)),reinterpret_cast<void*>(at(0x9863088)),reinterpret_cast<void*>(at(0x9862da0)));
 if(!proof)return;
 actor_is_player=reinterpret_cast<PlayerPredicate>(at(0xf5909e0));
 actor_bounds_proof=true;
 constexpr uint32_t routeadb632c[]={0xf9402fe0,0xf9400282,0xaa1303e1,0x2a1f03e3,0x97cd2a5e,0x35fffc15,0xf9400280,0x951fe1bd,0x17ffffdc};
 proof=proof&&words_at(im,at(0xadb632c),routeadb632c);
 constexpr uint32_t routea100cb4[]={0xd10243ff,0x6d032beb,0x6d0423e9,0xa9057bfd,0xf90033f7,0xa90757f6,0xa9084ff4,0x910143fd,0xd53bd057,0xaa0103f5,0xaa0003f6,0xf94016e8,0xaa0103e0,0xaa0203e1,0x2a0303f3,0xaa0203f4,0xf90017e8,0x94062daf};
 proof=proof&&words_at(im,at(0xa100cb4),routea100cb4);
 constexpr uint32_t routea100d78[]={0xaa1603e0,0xaa1503e1,0xaa1403e2,0x1e203920,0x1e213941,0x1e223962,0x2a1303e6,0x2d0107e0,0xbd0013e2,0x97fff925};
 proof=proof&&words_at(im,at(0xa100d78),routea100d78);
 constexpr uint32_t routea0ff230[]={0xd10343ff,0xfd0033e8,0xa9077bfd,0xa9086ffc,0xa90967fa,0xa90a5ff8,0xa90b57f6,0xa90c4ff4,0x9101c3fd,0xd53bd05b,0xaa0003f8,0xaa0203e0,0xf9401768,0x2a0603f9,0xaa0503f5,0xaa0403f6,0xaa0303f7,0xaa0203f3,0xaa0103f4,0xf81e83a8};
 proof=proof&&words_at(im,at(0xa0ff230),routea0ff230);
 constexpr uint32_t routea0ff3c8[]={0xf9400308,0xf9400d08,0x910003e2,0xaa1803e0,0xaa1403e1,0xd63f0100,0xf85d83a0,0xf9400008,0xf9401908,0x910003e2,0xaa1403e1,0xd63f0100,0x910003e1,0xaa1403e0,0x94000087};
 proof=proof&&words_at(im,at(0xa0ff3c8),routea0ff3c8);
 proof=proof&&particle_edge(im,at(0xadb633c),at(0xa100cb4))&&particle_edge(im,at(0xa100d9c),at(0xa0ff230));
 constexpr uint32_t native_type_words[]={0xa9bf7bfd,0x910003fd,0xf9400809,0x5294832a,0x72a9ed6a,0xa943a12b,0xcb0b0108,0xd343fd08,0x51000508,0x8a0a010c,0xb9401808,0x8b0c0d6b,0xf940292c,0xf940016b,0xb100057f,0x54000460,0x8b0b158b,0xb940096d,0x6b0a01bf,0x54ffff41,0xf9402d29,0xeb09017f,0x54000380,0xf9400969,0xb4000349,0xa940b12a,0xd34b450b,0xcb0a018c,0xeb8c0d7f,0x540002a2,0xf86b794a,0xb400026a,0x9240450b,0x120e3508,0x9240296b,0xb86b794a,0x321f43eb,0x4a080148,0x6b0b011f,0x54000168,0xd344fd48,0xf9402929,0x927d2908,0xf8686928,0xb40000c8,0x92404549,0x92401929,0xb8697900,0xa8c17bfd,0xd65f03c0,0x9618f29f};
 const bool type_ok=proof&&particle_edge(im,at(0xa0ff280),at(0xf58b9c8))&&words_at(im,at(0xf58b9c8),native_type_words);
 if(type_ok)dispatch_type=reinterpret_cast<NativeType>(at(0xf58b9c8));
 __android_log_print(type_ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","World actor type address=%p verified=%d",reinterpret_cast<void*>(at(0xf58b9c8)),int(type_ok));
 constexpr uint32_t batchadb5bdc[]={0xd107c3ff,0xfd00bbea,0x6d1823e9,0xa9197bfd,0xa91a6ffc,0xa91b67fa,0xa91c5ff8,0xa91d57f6,0xa91e4ff4,0x910643fd,0xd53bd05a,0x528000e1,0xf9401748,0xf81d03a8,0xa9404c1b,0x9101a3e0};
 constexpr uint32_t batchadb5c60[]={0x91187361,0xaa1303e0,0x97d3a35c};
 constexpr uint32_t batchadb6404[]={0xb4000219,0xf85f8281,0xf9410768,0x385ff2c3,0x91006100,0x910263e2,0x97cc029d,0xf94053f8,0x2a0003f7,0xb40000b8};
 constexpr uint32_t batchadb6490[]={0x3707f757,0xf9410775,0xa940a6a8,0xeb09011f};
 constexpr uint32_t batcha0b6e90[]={0xa9ba7bfd,0xf9000bfb,0xa90267fa,0xa9035ff8,0xa90457f6,0xa9054ff4,0x910003fd,0xf9400408,0xb4001388,0xf9400049,0xb4001349,0x531d712a,0xd285ad2c,0xd360fd2b,0xf2bd670c,0x9100214a};
 constexpr uint32_t batcha0b7118[]={0xaa1703e8,0x36000120,0x2a1f03e0,0xa9454ff4,0xf9400bfb,0xa94457f6,0xa9435ff8,0xa94267fa,0xa8c67bfd,0xd65f03c0};
 constexpr uint32_t batcha0b7228[]={0xaa1703e8,0x52800020,0xf9001116,0x17ffffbc};
 constexpr uint32_t batchadb6820[]={0xf9410768,0x91006100,0xd10303a1,0x97cc028a,0x2a0003f4};
 const bool batch_proof=type_ok&&words_at(im,at(0xadb5bdc),batchadb5bdc)&&words_at(im,at(0xadb5c60),batchadb5c60)&&words_at(im,at(0xadb6404),batchadb6404)&&words_at(im,at(0xadb6490),batchadb6490)&&words_at(im,at(0xa0b6e90),batcha0b6e90)&&words_at(im,at(0xa0b7118),batcha0b7118)&&words_at(im,at(0xa0b7228),batcha0b7228)&&words_at(im,at(0xadb6820),batchadb6820)&&particle_edge(im,at(0xadb641c),at(0xa0b6e90))&&particle_edge(im,at(0xadb682c),at(0xa0b7254));
 if(batch_proof&&attach(h,at(0xadb5bdc),batch_task,batch_task_original)){
  batch_mask=1;
  if(attach(h,at(0xa0b6e90),batch_add,batch_add_original))batch_mask=3;
 }
 __android_log_print(batch_mask.load()==3?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","world batch task=%p enqueue=%p verified=%d mask=%u",reinterpret_cast<void*>(at(0xadb5bdc)),reinterpret_cast<void*>(at(0xa0b6e90)),int(batch_proof),batch_mask.load());
 #if defined(__aarch64__)
 constexpr uint32_t shadow_entry[]={0x6db63bef,0x6d0133ed,0x6d022beb,0x6d0323e9,0xa9047bfd,0xa9056ffc,0xa90667fa,0xa9075ff8,0xa90857f6,0xa9094ff4,0x910103fd,0xd1400fff,0xd10103ff,0xd53bd049,0xaa0103f5,0xaa0003fb};
 constexpr uint32_t shadow_predicate[]={0xd10183ff,0xa9027bfd,0xf9001bf7,0xa90457f6,0xa9054ff4,0x910083fd,0xd53bd057,0xaa0003f4,0xf94016e8,0xf81f83a8,0xf940f400,0xb4000520};
 constexpr uint32_t shadow_call[]={0xaa1903e0,0x52800321,0x95200faa,0x37001b00};
 constexpr uint32_t shadow_camera[]={0x90fbad29,0x9118737a,0xfd01bbe2,0x1e220103};
 constexpr uint32_t shadow_record[]={0x39000115,0x2d00a90b,0x2d01a10c,0x1400004b};
 const bool shadow_proof=type_ok&&words_at(im,at(0xad8acbc),shadow_entry)&&words_at(im,at(0xf58fee0),shadow_predicate)&&words_at(im,at(0xad8c030),shadow_call)&&words_at(im,at(0xad8b024),shadow_camera)&&words_at(im,at(0xad8c250),shadow_record)&&particle_edge(im,at(0xad8c038),at(0xf58fee0));
 if(shadow_proof&&attach(h,at(0xad8acbc),shadow_collect,shadow_collect_original)){
  shadow_mask=1;
  if(attach(h,at(0xf58fee0),shadow_pred,shadow_pred_original))shadow_mask=3;
 }
 __android_log_print(shadow_mask.load()==3?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","actor shadow collection=%p predicate=%p verified=%d mask=%u",reinterpret_cast<void*>(at(0xad8acbc)),reinterpret_cast<void*>(at(0xf58fee0)),int(shadow_proof),shadow_mask.load());
 #endif
 const bool applied=proof&&attach(h,at(0xa100cb4),dispatch_world,dispatch_original);
 actor_hook=applied?1:0;
 actor_distance_ready.store(applied||batch_mask.load()==3,std::memory_order_release);
 __android_log_print(applied?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","World entity dispatch address=%p verified=%d applied=%d",reinterpret_cast<void*>(at(0xa100cb4)),int(proof),int(applied));
}

void install_culler(Hook h){
 if(!h||attempted.load())return;
 // Single lifecycle/render-thread caller, bounded retry only if no usable note.
 if(native_probe_attempts.fetch_add(1)>=8){attempted=true;return;}
 build_match=exact_build();
 if(!build_match){__android_log_print(ANDROID_LOG_WARN,"Osmium","native build validation failed state=%u",native_probe_state.load());if(native_probe_state.load()==2)attempted=true;return;}
 if(attempted.exchange(true))return;
 Image im;dl_iterate_phdr(inspect,&im);if(!im.base){__android_log_print(ANDROID_LOG_WARN,"Osmium","26.71 image base not found");return;}
 OSMIUM_RELEASE_INFO("Osmium","26.71 exact build resolved base=%p",reinterpret_cast<void*>(im.base));
 // 26.71 only. Each feature also verifies its own call sites.
 install_geometry2671(h,im);h=resolve_backend(h);install_chunk2671(h,im);install_bbe_chunk_build_scope(h,im);install_bbe_tessellation(h,im);install_chunk_jobs(h,im);install_framebuilder_chunk_geometry_audit(h,im);install_chunk_mode3(h,im);install_beacon2671(h,im);install_block2671(h,im);install_block_shared_native_route_audit(h,im);install_block_virtual_render_audit(h,im);install_block_geometry_emit_audit(h,im);install_block_instance_writer_audit(h,im);install_block_draw_audit(h);install_occlusion2671(im);install_mesh2671(h,im);install_actor2671(h,im);install_cave_render(h,im);
 __android_log_print(ANDROID_LOG_INFO,"Osmium","26.71 render scale=%d chunk=%d beacon=%d",int(scale_available()),int(caveHook.load()),int(beacon_hooks.load()==3));
 __android_log_print(ANDROID_LOG_INFO,"Osmium","Cave render submission availability=%d",int(culler_available()));
 OSMIUM_RELEASE_INFO("Osmium","native installed chunk=%u legacy=%d modern=%u surface=%d entity=%d",cullerHookMask.load(),int(distance_hook.load()),modern2670_hooks.load(),int(geometry_hook.load()),int(actor_distance_ready.load()));
}
bool hud_available(){const auto m=hud_hooks.load(std::memory_order_acquire);return (m&24)==24||(m&32)!=0;}
void set_hud_performance(bool enabled){if(hud_perf_requested.exchange(enabled,std::memory_order_acq_rel)!=enabled){++hud_backend_epoch;++hud_gpu_mode_generation;}}
void hud_backend_boundary(){if(hud_perf_requested.load(std::memory_order_relaxed)){++hud_backend_epoch;hud_backend.clear();}}
void enable_culler(bool enabled){caveRequest=false;nativeOptionActive=false;pocket_enabled=enabled&&culler_available();}
void set_particle_level(int){particle_level=0;}
bool particles_available(){return false;}
void set_scale(int n){n=osmium::render_scale_setting(n);if(scale_request.exchange(n)!=n)++scale_generation;}
void release_surface(){std::lock_guard lock(surface_mu);release_binding_locked();}
void apply_live_scale(EGLDisplay d,EGLSurface s){
 if(!scale_available()||!geometry_original||d==EGL_NO_DISPLAY||s==EGL_NO_SURFACE)return;
 // Only run on the selected render thread AFTER a successful swap.
 auto gen=scale_generation.load(std::memory_order_acquire);
 if(!live_waiting.load(std::memory_order_acquire)&&gen==scale_seen_generation.load(std::memory_order_acquire)){
  if(applied_w.load()>0&&!geometry_matches.load()){
   EGLint w=0,h=0;
   if(eglQuerySurface(d,s,EGL_WIDTH,&w)&&eglQuerySurface(d,s,EGL_HEIGHT,&h))observe_surface(w,h);
  }
  return;
 }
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
  OSMIUM_RELEASE_INFO("Osmium","live scale EGL confirmed %dx%d",w,h);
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
 OSMIUM_RELEASE_INFO("Osmium","live scale accepted %dx%d -> %dx%d, awaiting EGL",w,h,out.width,out.height);
}
void set_entity_radius(int n){n=(n==24||n==48)?n:0;if(entity_radius.exchange(n)!=n)++world_epoch;}
void set_block_radius(int n){block_radius=(n==24||n==48)?n:0;}
bool block_available(){return block_mask.load()!=0;}
bool mesh_available(){return mesh_hooks.load(std::memory_order_acquire)==3;}
bool mesh_native_available(){return mesh_native_hook.load(std::memory_order_acquire)!=0;}
void set_mesh_options(bool leaves,bool mesh){mesh_leaves=leaves;if(mesh_native_requested.exchange(mesh)!=mesh)++mesh_config_serial;mesh_opaque=false;}
bool occlusion_available(){return occlusion_proof.load()&&batch_mask.load()==3&&shadow_mask.load()==3;}
void set_occlusion(bool b){if(occlusion_enabled.exchange(b)!=b)++world_epoch;}
void set_entity_shadows(bool b){entity_shadows=b;}
bool shadows_available(){return shadow_mask.load()==3;}
bool entity_available(){return actor_distance_ready.load(std::memory_order_acquire);}
void set_beacon_radius(int radius){beacon_radius=(radius==16||radius==32||radius==48)?radius:0;}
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
 OSMIUM_RELEASE_INFO("Osmium","experimental FBO cache requested=%d enabled=%d",int(enabled),int(allowed));
#else
 (void)enabled;
#endif
}
void set_client_world(bool v){if(client_world.exchange(v,std::memory_order_acq_rel)!=v)++world_epoch;}
void configure_backend(unsigned n){backend_requested=n<=2?n:0;}
int scale_effective_value(){return scale_effective.load();}
bool scale_pending(){return live_waiting.load()||scale_generation.load()!=scale_seen_generation.load()||(osmium::render_scale_reduced(scale_effective.load())&&!geometry_matches.load());}
bool scale_available(){return geometry_hook.load()&&raster_hooks.load()==3&&live_surface_hooks.load();}
void logical_ui_size(int physical_w,int physical_h,int& logical_w,int& logical_h){logical_w=physical_w;logical_h=physical_h;auto pair=raster_size_pair.load(std::memory_order_acquire);auto actual=osmium::physical_size(pair);if(pair&&actual.width==physical_w&&actual.height==physical_h){auto native=osmium::native_size(pair);logical_w=native.width;logical_h=native.height;}}
void observe_surface(int w,int h){if(w<=0||h<=0)return;egl_w=w;egl_h=h;bool match=applied_w.load()>0&&applied_h.load()>0&&w==applied_w.load()&&h==applied_h.load();if(match&&!geometry_matches.exchange(true)){++geometry_verified;OSMIUM_RELEASE_INFO("Osmium","EGL surface dimensions verified %dx%d",w,h);}else if(!match)geometry_matches=false;}
std::string surface_summary(){std::ostringstream o;o<<"EGL "<<egl_w.load()<<"x"<<egl_h.load()<<" | Native request "<<requested_w.load()<<"x"<<requested_h.load()<<" | Accepted "<<applied_w.load()<<"x"<<applied_h.load()<<" | "<<(geometry_matches.load()?"Dimensions match":"Not verified")<<" | Rect fixes "<<viewport_fixes.load()<<"/"<<scissor_fixes.load();return o.str();}
bool culler_available(){return cave_render_hooks.load(std::memory_order_acquire)==3&&occlusion_proof.load(std::memory_order_acquire)&&actor_is_player;}
std::string culler_metrics(){std::ostringstream o;
 o<<" bbe_chunk_build_hook="<<bbe_chunk_geometry_build_ready.load(std::memory_order_relaxed)
  <<" bbe_tessellate_hook="<<bbe_tessellate_in_world_ready.load(std::memory_order_relaxed)
  <<" bbe_tessellate_calls="<<bbe_tessellate_in_world_calls.load(std::memory_order_relaxed)
  <<" bbe_tessellate_in_chunk="<<bbe_tessellate_in_world_in_chunk.load(std::memory_order_relaxed)
  <<" bbe_tessellate_outside_chunk="<<bbe_tessellate_in_world_outside_chunk.load(std::memory_order_relaxed)
  <<" bbe_native_emitter_resolved="<<bbe_native_tessellate_block_ready.load(std::memory_order_relaxed);
 o<<" hud_perf_requested="<<hud_perf_requested.load()<<" hud_perf_hooks="<<hud_hooks.load()<<" hud_scene_calls="<<hud_scene_calls.load()<<" hud_stage_calls="<<hud_stage_calls.load()
 <<" hud_icon_calls="<<hud_icon_calls.load()<<" hud_scene_ns="<<hud_scene_ns.load()<<" hud_stage_ns="<<hud_stage_ns.load()
 <<" hud_state_calls="<<hud_state_calls.load()<<" hud_state_skips="<<hud_state_skips.load()<<" hud_state_audits="<<hud_state_audits.load()
 <<" hud_state_mismatches="<<hud_state_mismatches.load()<<" hud_state_quarantine="<<hud_quarantined.load()<<" hud_no_context="<<hud_no_context.load()
 <<" hud_backend_frames="<<hud_backend_frames.load()<<" hud_scissor_calls="<<hud_scissor_calls.load()<<" hud_scissor_skips="<<hud_scissor_skips.load()<<" hud_scissor_audits="<<hud_scissor_audits.load()<<" hud_scissor_unsupported="<<hud_scissor_unsupported.load()
 <<" hud_scissor_capability_reason="<<hud_scissor_capability_reason.load()<<" hud_scissor_version_code="<<hud_scissor_version_code.load();
 o<<" hud_37_hooks="<<hud37_hooks.load()<<" hud_37_heart_proof="<<hud37_heart_proof.load()<<" hud_37_geometry_proof="<<hud37_geometry_proof.load()<<" hud_37_timer_proof="<<hud37_timer_proof.load()
 <<" hud_37_heart_entries="<<hud37_heart_entries.load()<<" hud_37_geometry_lookup_entries="<<hud37_geometry_lookup_entries.load()<<" hud_37_geometry_build_entries="<<hud37_geometry_build_entries.load()
 <<" hud_37_gpu_begin_entries="<<hud37_gpu_begin_entries.load()<<" hud_37_gpu_begin_matches="<<hud37_gpu_begin_matches.load()<<" hud_37_gpu_poll_entries="<<hud37_gpu_poll_entries.load()
 <<" hud_37_gpu_poll_eligible="<<hud37_gpu_poll_eligible.load()<<" hud_37_gpu_poll_ready="<<hud37_gpu_poll_ready.load()<<" hud_37_gpu_poll_tag_matches="<<hud37_gpu_poll_tag_matches.load()
 <<" hud_batch_scopes="<<hud_batch_scopes.load()<<" hud_batch_scope_ready="<<hud_batch_scope_ready.load()<<" hud_batch_scope_unready="<<hud_batch_scope_unready.load()
 <<" hud_batch_read_groups_fail="<<hud_batch_read_groups_fail.load()<<" hud_batch_base_invalid="<<hud_batch_base_invalid.load()<<" hud_batch_range_invalid="<<hud_batch_range_invalid.load()
 <<" hud_icon_scope_calls="<<hud_icon_scope_calls.load()<<" hud_icon_scope_unready="<<hud_icon_scope_unready.load()<<" hud_icon_scope_absent="<<hud_icon_scope_absent.load()
 <<" hud_batch_candidates="<<hud_batch_candidates.load()<<" hud_batch_merged="<<hud_batch_merged.load()<<" hud_batch_rejected="<<hud_batch_rejected.load()<<" hud_batch_quarantine="<<hud_batch_quarantine.load()
 <<" hud_icon_calls_avoided="<<hud_icon_calls_avoided.load()<<" hud_geometry_positions_coalesced="<<hud_geometry_positions_coalesced.load()<<" hud_batch_group_unbounded="<<hud_batch_group_unbounded.load()
 <<" hud_geometry_lookups="<<hud_geometry_lookups.load()<<" hud_geometry_builds="<<hud_geometry_builds.load()<<" hud_geometry_returns="<<hud_geometry_returns.load()
 <<" hud_gpu_on_samples="<<hud_gpu_on_samples.load()<<" hud_gpu_on_ns="<<hud_gpu_on_ns.load()<<" hud_gpu_off_samples="<<hud_gpu_off_samples.load()<<" hud_gpu_off_ns="<<hud_gpu_off_ns.load()<<" hud_gpu_rejected="<<hud_gpu_rejected.load()
  <<" hud_scene_site_samples="<<hud_scene_site_samples.load()<<" hud_scene_site_drops="<<hud_scene_site_drops.load()
  <<" hud_icon_site_samples="<<hud_icon_site_samples.load()<<" hud_icon_site_drops="<<hud_icon_site_drops.load();
 for(unsigned i=0;i<hud_return_site_slots;++i){
  const auto scene=hud_scene_return_sites[i].offset.load(std::memory_order_relaxed),icon=hud_icon_return_sites[i].offset.load(std::memory_order_relaxed);
  if(scene)o<<" hud_scene_site"<<i<<"=0x"<<std::hex<<scene<<std::dec<<":"<<hud_scene_return_sites[i].samples.load(std::memory_order_relaxed);
  if(icon)o<<" hud_icon_site"<<i<<"=0x"<<std::hex<<icon<<std::dec<<":"<<hud_icon_return_sites[i].samples.load(std::memory_order_relaxed);
 }
 for(unsigned i=0;i<hud_heart_callsite_samples.size();++i){
  o<<" hud_heart_callsite"<<i<<"_samples="<<hud_heart_callsite_samples[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_scope="<<hud_batch_site_scope[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_ready="<<hud_batch_site_ready[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_no_scope="<<hud_batch_site_no_scope[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_group_match="<<hud_batch_site_group_match[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_group_mismatch="<<hud_batch_site_group_mismatch[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_pair_no_merge="<<hud_batch_site_pair_no_merge[i].load(std::memory_order_relaxed)
   <<" hud_batch_site"<<i<<"_next_read_fail="<<hud_batch_site_next_read_fail[i].load(std::memory_order_relaxed);
 }
 o<<" chunk_job_hooks="<<chunk_job_hooks.load()<<" chunk_build_calls="<<chunk_build_calls.load()<<" chunk_build_ok="<<chunk_build_ok.load()<<" chunk_build_no="<<chunk_build_no.load()<<" chunk_build_samples="<<chunk_build_samples.load()<<" chunk_build_ns="<<chunk_build_ns.load()
 <<" chunk_vis_calls="<<chunk_vis_calls.load()<<" chunk_vis_samples="<<chunk_vis_samples.load()<<" chunk_vis_ns="<<chunk_vis_ns.load()<<" chunk_sort_calls="<<chunk_sort_calls.load()<<" chunk_sort_samples="<<chunk_sort_samples.load()<<" chunk_sort_ns="<<chunk_sort_ns.load()
 <<" chunk_spatial_proof="<<chunk_spatial_proof.load()<<" chunk_build_section_valid="<<chunk_build_section_valid.load()<<" chunk_build_section_invalid="<<chunk_build_section_invalid.load()
 <<" chunk_build_camera_valid="<<chunk_build_camera_valid.load()<<" chunk_build_camera_invalid="<<chunk_build_camera_invalid.load()<<" chunk_build_camera_disagree="<<chunk_build_camera_disagree.load()
 <<" chunk_build_below_ok="<<chunk_build_below_ok.load()<<" chunk_build_below_no="<<chunk_build_below_no.load()<<" chunk_camera_busy="<<chunk_camera_busy.load()
 <<" chunk_connectivity_hook="<<chunk_connectivity_hook.load()<<" chunk_connectivity_calls="<<chunk_connectivity_calls.load()<<" chunk_connectivity_samples="<<chunk_connectivity_samples.load()<<" chunk_connectivity_ns="<<chunk_connectivity_ns.load()
 <<" chunk_connectivity_invalid="<<chunk_connectivity_invalid.load()<<" chunk_connectivity_fallback="<<chunk_connectivity_fallback.load()<<" chunk_connectivity_no_crossings="<<chunk_connectivity_no_crossings.load()
 <<" chunk_connectivity_partial="<<chunk_connectivity_partial.load()<<" chunk_connectivity_all_crossings="<<chunk_connectivity_all_crossings.load()
 <<" chunk_connectivity_section_valid="<<chunk_connectivity_section_valid.load()<<" chunk_connectivity_section_invalid="<<chunk_connectivity_section_invalid.load()
 <<" chunk_entity_cam_published="<<chunk_entity_cam_published.load()<<" chunk_entity_cam_used="<<chunk_entity_cam_used.load()<<" chunk_cam_conflict="<<chunk_cam_conflict.load()<<" chunk_scheduler_cam_used="<<chunk_scheduler_cam_used.load()
 <<" chunk_mode3_hooks="<<chunk_mode3_hooks.load()<<" chunk_mode3_calls="<<chunk_mode3_calls.load()<<" chunk_mode3_samples="<<chunk_mode3_samples.load()<<" chunk_mode3_ns="<<chunk_mode3_ns.load()<<" chunk_mode3_valid="<<chunk_mode3_valid.load()
 <<" chunk_mode3_invalid="<<chunk_mode3_invalid.load()<<" chunk_mode3_fallback="<<chunk_mode3_fallback.load()<<" chunk_mode3_no_crossings="<<chunk_mode3_no_crossings.load()<<" chunk_mode3_partial="<<chunk_mode3_partial.load()<<" chunk_mode3_all="<<chunk_mode3_all.load()
 <<" chunk_flood_calls="<<chunk_flood_calls.load()<<" chunk_closed_probes="<<chunk_closed_probes.load()<<" chunk_closed_candidates="<<chunk_closed_candidates.load()<<" chunk_closed_matches="<<chunk_closed_matches.load()<<" chunk_closed_mismatch="<<chunk_closed_mismatch.load()<<" chunk_closed_fast="<<chunk_closed_fast.load()
 <<" chunk_closed_state="<<chunk_closed_state.load()<<" chunk_closed_probe_ns="<<chunk_closed_probe_ns.load()<<" chunk_closed_native_ns="<<chunk_closed_native_ns.load()
 <<" chunk_section_valid="<<chunk_section_valid.load()<<" chunk_section_invalid="<<chunk_section_invalid.load()<<" chunk_section_below="<<chunk_section_below.load()<<" chunk_section_camera_miss="<<chunk_section_camera_miss.load();

 o<<" chunk_cave_enabled="<<pocket_enabled.load()<<" chunk_cave_list_hook=0 chunk_cave_list_removed=0 chunk_cave_pockets_retired=1 cave_render_hooks="<<cave_render_hooks.load()<<" cave_prepare_calls="<<cave_prepare_calls.load()<<" cave_prepare_pc="<<cave_prepare_pc.load()<<" cave_scope_missing_frame="<<cave_scope_missing_frame.load()<<" cave_scope_pc="<<cave_scope_pc.load()<<" cave_scope_budget="<<cave_scope_budget.load()<<" cave_mode_camera="<<cave_mode_camera.load()<<" cave_mode_state="<<cave_mode_state.load()<<" cave_source_actor="<<cave_source_actor.load()<<" cave_source_region="<<cave_source_region.load()<<" cave_source_eye="<<cave_source_eye.load()<<" cave_frames="<<cave_frames.load()<<" cave_submit_calls="<<cave_submit_calls.load()<<" cave_scope_miss="<<cave_scope_miss.load()<<" cave_mode_keep="<<cave_mode_keep.load()<<" cave_source_miss="<<cave_source_miss.load()<<" cave_bounds_miss="<<cave_bounds_miss.load()<<" cave_checks="<<cave_checks.load()<<" cave_queries="<<cave_queries.load()<<" cave_negative_hits="<<cave_negative_hits.load()<<" cave_render_skips="<<cave_skips.load()<<" cave_render_native="<<cave_native.load()<<" mesh_cache_retired=1 mesh_payload_sample_period=64 mesh_writer_retired=1 mesh_writer_hook="<<terrain_writer_ready.load()<<" mesh_writer_windows="<<audit_windows.load()<<" mesh_writer_vertices="<<audit_vertices.load()<<" mesh_writer_quads="<<audit_quads.load()<<" mesh_writer_tiles="<<audit_tiles.load()<<" mesh_writer_stone="<<audit_stone.load()<<" mesh_writer_pairs="<<audit_pairs.load()<<" mesh_writer_repeat="<<audit_repeat.load()<<" mesh_writer_seam="<<audit_seam.load()<<" mesh_writer_preview="<<audit_preview.load()<<" mesh_writer_partial="<<audit_partial.load()<<" mesh_merge_visits="<<mesh_merge_visits.load()<<" mesh_merge_samples="<<mesh_merge_samples.load()<<" mesh_merge_stone="<<mesh_merge_stone.load()<<" mesh_merge_pairs="<<mesh_merge_pairs.load()<<" mesh_merge_cache_rejects="<<mesh_merge_cache_rejects.load()<<" mesh_payload_16="<<mesh_payload_16.load()<<" mesh_payload_32="<<mesh_payload_32.load()<<" mesh_payload_empty="<<mesh_payload_empty.load()<<" mesh_payload_read_reject="<<mesh_payload_read_reject.load()<<" mesh_payload_span_reject="<<mesh_payload_span_reject.load()<<" mesh_payload_range_reject="<<mesh_payload_range_reject.load()<<" mesh_payload_ranges="<<mesh_payload_ranges.load()<<" mesh_payload_quad_samples="<<mesh_payload_quad_samples.load()<<" mesh_payload_quad_matches="<<mesh_payload_quad_matches.load()<<" mesh_payload_quad_read_reject="<<mesh_payload_quad_read_reject.load()<<" mesh_native_requested="<<mesh_native_requested.load()<<" mesh_native_hook="<<mesh_native_hook.load()<<" mesh_native_candidates="<<mesh_native_candidates.load()<<" mesh_native_matches="<<mesh_native_matches.load()<<" mesh_native_mismatches="<<mesh_native_mismatches.load()<<" mesh_native_replaced="<<mesh_native_replaced.load()<<" mesh_native_rejected="<<mesh_native_rejected.load()<<" mesh_native_quarantined="<<mesh_native_quarantined.load()<<" mesh_payload_hook="<<mesh_payload_hook.load()<<" mesh_payload_calls="<<mesh_payload_calls.load()<<" mesh_payload_valid="<<mesh_payload_valid.load()<<" mesh_payload_invalid="<<mesh_payload_invalid.load()<<" mesh_payload_bytes="<<mesh_payload_bytes.load()<<" mesh_payload_records="<<mesh_payload_records.load()<<" mesh_payload_native_return="<<mesh_payload_native_return.load()<<" mesh_opaque_retired=1 chunk_closed_retired=1 mesh_cache_grouped_guard=1 mesh_hooks="<<mesh_hooks.load()<<" mesh_requested="<<mesh_native_requested.load()<<" leaves_requested="<<mesh_leaves.load()<<" mesh_calls="<<mesh_calls.load()<<" mesh_valid="<<mesh_valid.load()<<" mesh_rejects="<<mesh_rejects.load()<<" mesh_neighbor_queries="<<mesh_neighbors.load()<<" mesh_reused_bottom="<<mesh_reused_bottom.load()<<" mesh_opaque_trials="<<mesh_opaque_trials.load()<<" mesh_opaque_adaptive="<<!osmium::chunk::opaque_trial_allowed(mesh_opaque_trials.load(),mesh_opaque_faces.load())<<" mesh_opaque_faces_skipped="<<mesh_opaque_faces.load()<<" leaves_faces_skipped="<<mesh_leaf_faces.load()<<" leaves_shared_candidates="<<mesh_leaf_candidates.load()<<" leaves_ground_preserved="<<mesh_leaf_ground.load()<<" leaves_family_matches="<<mesh_leaf_family.load()<<" leaves_cache_edges="<<mesh_leaf_cache_edges.load()<<" leaves_air_shell_preserved="<<mesh_leaf_air_shell.load()<<" leaves_bottom_native_excluded="<<mesh_leaf_bottom_excluded.load()<<" leaves_bottom_restored="<<mesh_leaf_bottom_restored.load()<<" solid_leaf_faces_restored="<<mesh_solid_leaf_restored.load()<<" ground_leaf_faces_restored="<<mesh_grass_restored.load()<<" log_leaf_faces_restored="<<mesh_logs_restored.load();
 o<<" occlusion_proof="<<occlusion_proof.load()<<" occlusion_enabled="<<occlusion_enabled.load()<<" occlusion_checks="<<occ_checks.load()<<" occlusion_model_skips="<<occ_models.load()<<" occlusion_shadow_skips="<<occ_shadows.load()<<" occlusion_block_skips="<<occ_blocks.load()<<" occlusion_queries="<<occ_queries.load()<<" occlusion_unknown="<<occ_unknown.load()<<" occlusion_cache_hits="<<occ_cache_hits.load()<<" occlusion_budget_exhausted="<<occ_budget.load()<<" occlusion_open_cache_hits="<<occ_open_hits.load()
 <<" region_ops_cache_hits="<<region_ops_cache_hits.load()<<" region_ops_cache_misses="<<region_ops_cache_misses.load()<<" region_ops_cache_rejects="<<region_ops_cache_rejects.load()<<" block_mask="<<block_mask.load()<<" block_calls="<<block_calls.load()<<" block_skips="<<block_skips.load()<<" shadow_mask="<<shadow_mask.load()<<" shadow_distance_skips="<<shadow_distance_skips.load()<<" shadow_disabled="<<shadow_disabled.load();
 constexpr const char* route_names[]={"model","shadow","block"};
 for(unsigned i=0;i<3;++i){
  auto& m=occ_route[i];o<<" occlusion_"<<route_names[i]<<"_checks="<<m.checks.load()<<" occlusion_"<<route_names[i]<<"_queries="<<m.queries.load()<<" occlusion_"<<route_names[i]<<"_open_hits="<<m.open_hits.load()<<" occlusion_"<<route_names[i]<<"_samples="<<m.samples.load()<<" occlusion_"<<route_names[i]<<"_sample_ns="<<m.nanoseconds.load();
 }
 o<<" entity_batch_mask="<<batch_mask.load()<<" entity_batch_calls="<<batch_calls.load()<<" entity_batch_native="<<batch_native.load()<<" entity_batch_invalid="<<batch_invalid.load()<<" entity_batch_24="<<batch_24.load()<<" entity_batch_48="<<batch_48.load()<<" entity_batch_skip24="<<batch_skip24.load()<<" entity_batch_skip48="<<batch_skip48.load()<<" entity_batch_sheep="<<batch_sheep.load()<<" entity_batch_sheep_skip="<<batch_sheep_skip.load()<<" entity_batch_type_missing="<<batch_type_missing.load();
 o<<" entity_type_ready="<<(dispatch_type.load()!=nullptr)<<" entity_passive_matches="<<passive_matches.load()<<" entity_passive_skips="<<passive_skips.load()<<" entity_unknown_far="<<unknown_far.load();
 o<<" entity_dispatch_native="<<dispatch_native.load()<<" entity_dispatch_24="<<dispatch24.load()<<" entity_dispatch_48="<<dispatch48.load()<<" entity_dispatch_other="<<dispatch_other.load();
 o<<" entity_early_24="<<early_skip24.load()<<" entity_early_48="<<early_skip48.load()
  <<" entity_no_frame="<<early_no_frame.load()<<" entity_invalid_packet="<<early_invalid.load()<<" entity_forwarded="<<early_forward.load();
 o<<" entity_selector_total="<<selector_total.load()<<" entity_outside_world="<<selector_outside_world.load()
  <<" entity_detached_calls="<<detached_calls.load()<<" entity_detached_checked="<<detached_checked.load()
  <<" entity_detached_camera_miss="<<detached_camera_miss.load()<<" entity_detached_nonplayers="<<detached_nonplayers.load()
  <<" entity_draw_attempts="<<draw_attempts.load()<<" entity_detached_skips="<<detached_skips.load();
 o<<" entity_actual_mobs="<<actor_native_mobs.load()<<" entity_actual_nonmobs="<<actor_native_nonmobs.load()<<" entity_actual_players="<<actor_native_players.load()<<" entity_packet_owner_differs="<<actor_packet_owner_differs.load()<<" entity_unverified_view_passes="<<actor_unverified_view_passes.load();
 o<<" entity_camera_shared="<<camera_shared_used.load()<<" entity_camera_relative="<<camera_relative_used.load()
  <<" entity_camera_direct="<<camera_direct_used.load()<<" entity_camera_basis_rejected="<<camera_basis_rejected.load()
  <<" entity_camera_history_missing="<<camera_history_missing.load();
 {std::unique_lock lock(camera_probe_mu,std::try_to_lock);
  if(lock.owns_lock()){
   auto emit=[&](const char* key,const CameraProbe& p){
    if(!p.valid)return;
    o<<" "<<key<<"="<<p.evidence;
    for(const auto& v:{p.pos,p.packet,p.live,p.world})o<<":"<<v[0]<<","<<v[1]<<","<<v[2];
   };emit("entity_camera_sample_ok",camera_probe_ok);emit("entity_camera_sample_reject",camera_probe_reject);
  }
 }

 o<<" visibility_dispatch_hook="<<visibility_dispatch_hook.load()<<" visibility_dispatch_calls="<<vis_calls.load()<<" visibility_samples="<<vis_samples.load()<<" visibility_null="<<vis_null.load()<<" visibility_read_fail="<<vis_read_fail.load()<<" visibility_valid_bounds="<<vis_valid_bounds.load()<<" visibility_position_disagree="<<vis_position_disagree.load()<<" visibility_camera_same="<<vis_camera_same.load()<<" visibility_camera_unknown="<<vis_camera_unknown.load()<<" visibility_kept="<<vis_kept.load()<<" visibility_block_bridge=0 visibility_world_opacity_bridge=0 visibility_early_skips=0 ";
#ifdef OSMIUM_CLIENT26_FBO_AUDIT
 o<<" fbo_static_proof="<<fbo_static_proof.load()<<" fbo_cache_requested="<<fbo_cache_requested()<<" fbo_cache_quarantine="<<fbo_cache_quarantine.load()<<" fbo_cache_hits="<<fbo_cache_hits.load()<<" fbo_driver_queries="<<fbo_driver_queries.load()<<" fbo_cache_confirmations="<<fbo_cache_confirmations.load()<<" fbo_audit_mask="<<fbo_audit_mask.load()<<" fbo_bind_calls="<<fbo_bind_calls.load()<<" fbo_delete_calls="<<fbo_delete_calls.load()<<" fbo_matches="<<fbo_matches.load()<<" fbo_mismatches="<<fbo_mismatches.load()<<" fbo_unknown="<<fbo_unknown.load()<<" fbo_authoritative=0 ";
 o<<" graphics_audit_enabled="<<(graphics_audit_epoch.token()&1u)<<" fbo_query_samples="<<fbo_query_samples.load()<<" fbo_query_ns="<<fbo_query_ns.load()<<" resource_audit_mask="<<resource_audit_mask.load()<<" tex_image_requests="<<tex_image_requests.load()<<" tex_sub_requests="<<tex_sub_requests.load()<<" tex_delete_requests="<<tex_delete_requests.load()<<" tex_attach_requests="<<tex_attach_requests.load()<<" program_use_requests="<<program_use_requests.load()<<" tex_image_requested_pixels="<<tex_image_area.load()<<" tex_sub_requested_pixels="<<tex_sub_area.load()<<" tex_null_data_requests="<<tex_null_data_requests.load()<<" ";
#endif
for(unsigned i=0;i<actor_type_samples.size();++i){auto v=actor_type_samples[i].load();if(v)o<<" entity_type_sample"<<i<<"="<<int32_t(v>>32)<<":"<<uint32_t(v);}o<<" entity_type_sample_overflow="<<actor_type_sample_overflow.load();o<<" block_distance_mask="<<block_mask.load()<<" block_radius="<<block_radius.load()<<" block_render_calls="<<block_render_calls.load()<<" block_forwarded="<<block_forwarded.load()<<" block_calls="<<block_calls.load()<<" block_skips="<<block_skips.load()<<" block_rejects="<<block_rejects.load()<<" block_occ_admitted="<<block_occ_admitted.load()<<" block_occ_deferred="<<block_occ_deferred.load();for(unsigned k=0;k<7;++k)o<<" block_skip_kind"<<k<<"="<<block_kind_skips[k].load();
 o<<" bbe_framebuilder_chunk_geometry_hook="<<framebuilder_chunk_geometry_insert_hook.load()
  <<" bbe_framebuilder_chunk_geometry_calls="<<framebuilder_chunk_geometry_insert_calls.load()
  <<" bbe_framebuilder_chunk_geometry_known_callsite="<<framebuilder_chunk_geometry_known_callsite.load()
  <<" bbe_framebuilder_chunk_geometry_other_callsite="<<framebuilder_chunk_geometry_other_callsite.load()
  <<" bbe_framebuilder_chunk_geometry_last_pc=0x"<<std::hex<<framebuilder_chunk_geometry_last_return_pc.load()<<std::dec;
 o<<" block_gl_audit_mask="<<block_gl_audit_mask.load();
 o<<" block_shared_native_hook="<<block_shared_native_hook.load()<<" block_shared_native_chest_samples="<<block_shared_native_samples[0].load()<<" block_shared_native_shulker_samples="<<block_shared_native_samples[1].load();
 o<<" block_virtual_hook_mask="<<block_virtual_hook_mask.load()<<" block_virtual_chest_calls="<<block_virtual_calls[0].load()<<" block_virtual_shulker_calls="<<block_virtual_calls[1].load();
 o<<" block_geometry_emit_hook="<<block_geometry_emit_hook.load()
  <<" block_geometry_chest_callbacks="<<block_geometry_callbacks[0].load()
  <<" block_geometry_chest_emits="<<block_geometry_emit_calls[0].load()
  <<" block_geometry_shulker_callbacks="<<block_geometry_callbacks[1].load()
  <<" block_geometry_shulker_emits="<<block_geometry_emit_calls[1].load()
  <<" block_geometry_chest_payload_mask="<<block_geometry_payload_logged_masks[0].load()
  <<" block_geometry_shulker_payload_mask="<<block_geometry_payload_logged_masks[1].load();
 o<<" block_instance_writer_hook="<<block_instance_writer_hook.load()
  <<" block_instance_writer_calls="<<block_instance_writer_calls.load()
  <<" block_instance_writer_resolved="<<block_instance_writer_resolved.load()
  <<" block_instance_writer_rejected="<<block_instance_writer_rejected.load()
  <<" block_instance_groups="<<block_instance_groups.group_count()
  <<" block_instance_shared_kind_groups="<<block_instance_groups.shared_kind_groups()
  <<" block_instance_total_calls="<<block_instance_groups.total_calls()
  <<" block_instance_invalid="<<block_instance_groups.invalid_count()
  <<" block_instance_overflow="<<block_instance_groups.overflow_count();
#if defined(OSMIUM_EBE_INSTANCE_WRITE_DEDUP)
 o<<" block_chest_dedup_calls="<<block_instance_dedup_attempts.load()
  <<" block_chest_dedup_applied="<<block_instance_dedup_applied.load()
  <<" block_chest_dedup_primary_skips="<<block_instance_dedup_transform_skips.load()
  <<" block_chest_dedup_secondary_skips="<<block_instance_dedup_auxiliary_skips.load()
  <<" block_chest_dedup_primary_writes="<<block_instance_dedup_transform_writes.load()
  <<" block_chest_dedup_secondary_writes="<<block_instance_dedup_auxiliary_writes.load()
  <<" block_chest_dedup_flags_only="<<block_instance_dedup_flags_only.load()
  <<" block_chest_dedup_bytes_avoided="<<block_instance_dedup_bytes_saved.load()
  <<" block_chest_dedup_fallbacks="<<block_instance_dedup_fallbacks.load();
#endif
 for(unsigned k=0;k<7;++k){
  o<<" block_native_samples"<<k<<"="<<block_native_samples[k].load()
   <<" block_native_cpu_ns"<<k<<"="<<block_native_cpu_ns[k].load()
   <<" block_gl_draw_calls"<<k<<"="<<block_gl_draw_calls[k].load()
   <<" block_gl_indexed_calls"<<k<<"="<<block_gl_indexed_calls[k].load()
   <<" block_gl_array_calls"<<k<<"="<<block_gl_array_calls[k].load()
   <<" block_gl_indices"<<k<<"="<<block_gl_indices[k].load()
   <<" block_gl_vertices"<<k<<"="<<block_gl_vertices[k].load()
   <<" block_gl_instances"<<k<<"="<<block_gl_instances[k].load()
   <<" block_gl_site_overflow"<<k<<"="<<block_gl_site_overflow[k].load();
  for(unsigned j=0;j<block_draw_sites[k].size();++j){
   auto& site=block_draw_sites[k][j];
   if(site.state.load(std::memory_order_acquire)==2){
    o<<" block_gl_site"<<k<<"_"<<j<<"=0x"<<std::hex<<site.return_pc<<std::dec
     <<":"<<unsigned(site.api)<<":"<<site.mode<<":"<<site.index_type
     <<":"<<site.calls.load()<<":"<<site.elements.load()<<":"<<site.instances.load();
   }
  }
 }

o<<" shadow_mask="<<shadow_mask.load()<<" entity_shadows="<<entity_shadows.load()<<" shadow_calls="<<shadow_calls.load()<<" shadow_disabled="<<shadow_disabled.load()<<" shadow_distance_skips="<<shadow_distance_skips.load()<<" shadow_invalid="<<shadow_invalid.load();o<<" native_probe_state="<<native_probe_state.load()<<" native_probe_attempts="<<native_probe_attempts.load()<<" native_build_id=";constexpr char hex[]="0123456789abcdef";unsigned n=observed_build_size.load();if(!n)o<<"unknown";else for(unsigned j=0;j<n;++j){auto v=observed_build[j].load();o<<hex[v>>4]<<hex[v&15];}o<<" culler_build_match="<<build_match.load()<<" culler_hook_mask="<<cullerHookMask.load()<<" culler_proof="<<factoryProof.load()<<" culler_observe_only=1 culler_calls="<<cullerCalls.load()<<" culler_routes="<<cullerRouted.load()<<" culler_verified="<<cullerRoutedVerified.load()<<" culler_already="<<cullerAlreadyVerified.load()<<" culler_rejected="<<cullerResultRejected.load()<<" culler_quarantine="<<cullerQuarantine.load()<<" culler_last_native="<<lastNativeMode.load()<<" culler_last_actual="<<lastActualMode.load()<<" culler_native_returns="<<culler_native_returns.load()<<" culler_mode0="<<cullerModes[0].load()<<" culler_mode1="<<cullerModes[1].load()<<" culler_mode2="<<cullerModes[2].load()<<" culler_mode3="<<cullerModes[3].load()<<" culler_mode4="<<cullerModes[4].load()<<" culler_mode5="<<cullerModes[5].load()<<" entity_identity_mask="<<entity_identity_mask.load()<<" entity_culling="<<(actor_distance_ready.load()?"experimental":"unresolved")<<" entity_radius="<<entity_radius.load()<<" entity_candidates="<<actor_candidates.load()<<" entity_distance_verified="<<actor_distance_verified.load()<<" entity_render_skips="<<actor_skips.load()<<" entity_read_fail="<<actor_read_fail.load()<<" entity_type_reject="<<actor_type_reject.load()<<" entity_player_protected="<<actor_player_protected.load()<<" entity_category_rejected="<<actor_category_rejected.load()<<" entity_category_accepted="<<actor_category_accepted.load()<<" entity_category_read_failed="<<actor_category_read_failed.load()<<" entity_submit_hook="<<actor_submit_hook.load()<<" entity_submit_calls="<<actor_submit_calls.load()<<" entity_alt_calls="<<actor_alt_calls.load()<<" entity_alt_skips="<<actor_alt_skips.load()<<" entity_far_pass_calls="<<actor_far_pass_calls.load()<<" entity_far_identity_reject="<<actor_far_identity_reject.load()<<" entity_far_site_reject="<<actor_far_site_reject.load()<<" entity_far_no_pass="<<actor_far_no_pass.load()<<" entity_far_native="<<actor_far_native.load()<<" world_camera_hook="<<world_camera_hook.load()<<" world_camera_captures="<<world_camera_captures.load()<<" entity_world_context_match="<<actor_world_context_match.load()<<" entity_world_context_reject="<<actor_world_context_reject.load()<<" entity_cross_context="<<actor_cross_context.load()<<" entity_no_world_snapshot="<<actor_no_world_snapshot.load()<<" entity_camera_conflicts="<<camera_conflicts.load()<<" entity_zombie_checks="<<actor_zombie_checks.load()<<" entity_zombie_skips="<<actor_zombie_skips.load()<<" entity_bounds_checked="<<actor_bounds_checked.load()<<" entity_bounds_rejected="<<actor_bounds_rejected.load()<<" entity_bounds_near="<<actor_bounds_near.load()<<" entity_camera_busy="<<actor_camera_busy.load()<<" entity_pass_reads_avoided="<<actor_pass_reads_avoided.load()<<" entity_stale_scope="<<actor_stale_scope.load()<<" world_render_camera_hook="<<world_render_hook.load()<<" world_render_camera_captures="<<frame_camera_captures.load()<<" world_render_camera_rejects="<<frame_camera_rejects.load()<<" entity_frame_camera_used="<<actor_frame_camera_used.load()<<" entity_frame_camera_missing="<<actor_frame_camera_missing.load()<<" entity_frame_camera_disagree="<<actor_frame_camera_disagree.load()<<" entity_frame_camera_far="<<actor_frame_camera_far.load()<<" entity_target_only_reject="<<actor_target_only_reject.load()<<" entity_near="<<actor_near.load()<<" entity_invalid_distance="<<actor_invalid_distance.load()<<" entity_max_distance_mm="<<actor_max_distance_mm.load()<<" entity_packet_camera="<<actor_packet_camera.load()<<" entity_packet_origin="<<actor_packet_origin.load()<<" entity_packet_world="<<actor_packet_world.load()<<" entity_packet_reject="<<actor_packet_reject.load()<<" entity_submit_other="<<actor_submit_other.load()<<" native_hook_backend_requested="<<backend_requested.load()<<" native_hook_backend="<<backend_effective.load()<<" native_hook_backend_available="<<backend_available.load()<<" native_hook_attempts="<<backend_attempts.load()<<" native_hook_successes="<<backend_successes.load()<<" particle_vertices_omitted="<<particle_vertices_omitted.load()<<" particle_quads_omitted="<<particle_quads_omitted.load()<<" particle_quads_raster="<<particle_quads_raster.load()<<" beacon_segment_candidates="<<beacon_segment_candidates.load()<<" beacon_handle_reject="<<beacon_handle_reject.load()<<" beacon_actor_reject="<<beacon_actor_reject.load()<<" beacon_camera_reject="<<beacon_camera_reject.load()<<" beacon_hooks="<<beacon_hooks.load()<<" beacon_radius="<<beacon_radius.load()<<" beacon_enabled="<<(beacon_radius.load()!=0)<<" beacon_calls="<<beacon_calls.load()<<" beacon_verified="<<beacon_verified.load()<<" beacon_rejected="<<beacon_rejected.load()<<" beacon_far="<<beacon_far.load()<<" beacon_segments_skipped="<<beacon_segments_skipped.load()<<" live_recreate_bindings="<<live_recreate_bindings.load()<<" live_resize_timeouts="<<live_resize_timeouts.load()<<" live_surface_hooks="<<live_surface_hooks.load()<<" live_surface_bindings="<<live_surface_bindings.load()<<" live_surface_releases="<<live_surface_releases.load()<<" live_resize_calls="<<live_resize_calls.load()<<" live_resize_accepted="<<live_resize_accepted.load()<<" live_resize_failed="<<live_resize_failed.load()<<" live_resize_confirmed="<<live_resize_confirmed.load()<<" raster_lifecycle_hooks="<<raster_lifecycle_hooks.load()<<" raster_context_queries="<<raster_context_queries.load()<<" raster_context_cached="<<raster_context_cached.load()<<" raster_fast_forward="<<raster_fast_forward.load()<<" surface_raster_hooks="<<raster_hooks.load()<<" surface_viewport_fixes="<<viewport_fixes.load()<<" surface_scissor_fixes="<<scissor_fixes.load()<<" surface_raster_offscreen="<<raster_offscreen.load()<<" surface_raster_unconfirmed="<<raster_unconfirmed.load()<<" surface_geometry_hook="<<geometry_hook.load()<<" surface_geometry_events="<<geometry_events.load()<<" surface_geometry_applied="<<geometry_applied.load()<<" surface_geometry_failed="<<geometry_failed.load()<<" surface_geometry_ambiguous="<<geometry_ambiguous.load()<<" surface_geometry_verified="<<geometry_verified.load()<<" surface_geometry_matches="<<geometry_matches.load()<<" surface_native_width="<<requested_w.load()<<" surface_native_height="<<requested_h.load()<<" surface_accepted_width="<<applied_w.load()<<" surface_accepted_height="<<applied_h.load()<<" surface_actual_width="<<egl_w.load()<<" surface_actual_height="<<egl_h.load()<<" native_scale_requested_reads="<<scale_requested_reads.load()<<" native_scale_generation="<<scale_generation.load()<<" native_scale_seen_generation="<<scale_seen_generation.load()<<" actor_render_hook="<<actor_hook.load()<<" actor_render_calls="<<actor_render_calls.load()<<" native_scale_hooks="<<scale_hooks.load()<<" native_scale_request="<<scale_request.load()<<" native_scale_apply_calls="<<scale_apply_calls.load()<<" native_scale_notify_calls="<<scale_notify_calls.load()<<" native_scale_reads="<<scale_reads.load()<<" native_scale_routes="<<scale_routes.load()<<" native_scale_unsupported="<<scale_unsupported.load()<<" native_scale_original="<<scale_native.load()<<" native_scale_effective="<<scale_effective.load()<<" modern_particle_hooks="<<modern2670_hooks.load()<<" modern_particle_calls="<<modern2670_calls.load()<<" modern_particle_centers="<<modern2670_centers.load()<<" modern_particle_far="<<modern2670_far.load()<<" modern_particle_quads="<<modern2670_quads.load()<<" modern_particle_rejected="<<modern2670_rejected.load()<<" particle_distance_raw="<<distance_raw.load()<<" particle_distance_hook="<<distance_hook.load()<<" particle_distance_calls="<<distance_calls.load()<<" particle_distance_skips="<<distance_skips.load()<<" particle_distance_read_fail="<<distance_invalid.load()<<" particle_hooks="<<particle_hooks.load()<<" particle_proof="<<particle_proof.load()<<" particle_pattern_mask="<<particle_pattern_mask.load()<<" particle_edge_mask="<<particle_edge_mask.load()<<" particle_legacy_scopes="<<legacy_scopes.load()<<" particle_modern_scopes="<<modern_scopes.load()<<" particle_groups="<<particle_groups.load()<<" particle_collapsed="<<particle_collapsed.load()<<" particle_unknown_pc="<<particle_unknown.load()<<" particle_sequence_reject="<<particle_sequence_reject.load();return o.str();}
}