#include "policy.hpp"
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
#include "diagnostic_fields.hpp"
#include "hud_probe.hpp"
#include "../tools/vita-api/include/vita_api.h"
#include <sstream>
#endif
#include "native_options.hpp"
#include "platform/culler.h"
#include "platform/buffer_reuse.h"
#include "platform/live_state.h"
#include "platform/native_settings.h"
#include "inject/script_inject.h"
#include "overlay.hpp"
#include "platform/storage.h"
#if defined(OSMIUM_RELEASE_BUILD) && defined(OSMIUM_ENABLE_DIAGNOSTICS)
#error "OSMIUM_ENABLE_DIAGNOSTICS must never be enabled in release builds"
#endif
#include <thread>
#include <condition_variable>
#include <pl/legacy/LegacyMod.h>
#include <pl/legacy/LegacyHook.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <cstddef>
#include <cstring>
#include <sys/prctl.h>
#include <array>
#include <ctime>
#include <cstdio>
unsigned overlay_take_screens();
namespace {
using Clock=std::chrono::steady_clock;
std::mutex life;
std::atomic<bool> active{false};
std::atomic<int> vsync{-1},anisotropy{0};
std::atomic<bool> lighter{false},diagnostics{false};
std::filesystem::path config_path, fallback, external;
JavaVM* vm=nullptr;

std::atomic<double> measured_rate{0}; std::atomic<unsigned long long> swaps{0},failed_swaps{0},interval_calls{0},interval_changes{0},interval_success{0},texture_calls{0},aniso_changes{0},mipmap_changes{0};
std::atomic<unsigned> hook_mask{0},config_generation{1};
std::atomic<int> fps_corner{0};
std::atomic<bool> fps_enabled{false},portuguese{false};
std::atomic<unsigned long long> live_interval_attempts{0},live_interval_ok{0},live_interval_clamped{0},native_restore_unknown{0},sampler_calls{0},sampler_changes{0};
std::atomic<int> effective_interval{-1};
thread_local bool own_overlay=false;
std::atomic<int> fps_cap{0};
std::atomic<bool> detailed_hud{false};
std::atomic<int> pause_cap{0},ui_scale{100},effective_cap_value{0};
std::atomic<bool> frame_stats{false},pacing{false};
std::atomic<int> native_distance{0},native_msaa{0},native_leaves{-1};
std::atomic<unsigned> native_mask{0},native_changed{0};
std::atomic<unsigned long long> pacing_waits{0},pacing_rebases{0};
std::atomic<bool> chunk_culler{false},buffer_reuse{false};
std::atomic<unsigned long long> swap_cpu_ns{0},swap_cpu_samples{0},pacing_sleep_ns{0};
std::atomic<int> particle_percent{0},upscale_percent{0},entity_radius{0},block_radius{0};
std::atomic<bool> entity_shadows{true},entity_occlusion{true};
std::atomic<int> beacon_radius{0};
std::atomic<bool> fast_leaves{false},chunk_mesh{false},hud_performance{false};
std::atomic<unsigned> backend_setting{0};
std::atomic<unsigned> stats_generation{1};
std::atomic<unsigned long long> pacing_missed{0};
std::atomic<unsigned long long> pause_sleeps{0},frame_samples{0};
std::atomic<double> frame_p50{0},frame_p95{0},frame_p99{0};
std::atomic<unsigned long long> cap_sleeps{0},cap_sleep_us{0},hud_draws{0},aniso_requests{0},mipmap_requests{0},vector_calls{0};
std::atomic<long long> rss_kib{-1},thread_count{-1};
std::atomic<uint64_t> hud_frames{0},hud_elapsed_ns{0},hud_overlay_ns{0},hud_route_unknown{0},hud_phase_config{0};
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
thread_local osmium::HudProbe hud_probe;
#endif

// Temporary diagnostic build; no background worker.
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
std::string metrics(){
 std::ostringstream out;
 out<<"swaps="<<swaps.load()<<" failed_swaps="<<failed_swaps.load()<<" hook_mask="<<hook_mask.load()
 <<" fps_cap="<<fps_cap.load()<<" pause_cap="<<pause_cap.load()<<" effective_cap="<<effective_cap_value.load()
 <<" cap_sleeps="<<cap_sleeps.load()<<" scale_available="<<osmium::phase::scale_available()
 <<" chunk_available="<<osmium::phase::culler_available()<<" beacon_available="<<osmium::phase::beacon_available()
 <<" paused="<<overlay_paused()<<" pause_sleeps="<<pause_sleeps.load()
 <<" sleep_us="<<cap_sleep_us.load()<<" aniso_changes="<<aniso_changes.load()<<" mipmap_changes="<<mipmap_changes.load()
 <<" hud_f1_toggles="<<overlay_f1_toggles()
 <<" hud_probe_frames="<<hud_frames.load()<<" hud_probe_ns="<<hud_elapsed_ns.load()
 <<" hud_overlay_cpu_ns="<<hud_overlay_ns.load()<<" hud_probe_config="<<hud_phase_config.load()
 <<" hud_unknown_route_frames="<<hud_route_unknown.load()
 <<" interval_applied="<<live_interval_ok.load()<<" interval_clamped="<<live_interval_clamped.load();
 std::istringstream native(osmium::phase::culler_metrics());std::string field;
 while(native>>field){auto k=field.substr(0,field.find('='));
 if(osmium::diagnostic_field(k))out<<" "<<field;}
 return out.str();
}
#endif
void journal(const char* line) noexcept{
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 if(!line)return;
 __android_log_print(ANDROID_LOG_INFO,"OsmiumDiag","%s",line);
#else
 (void)line;
#endif
}
// Optional dependency. Keep a loader reference only during this diagnostic sample.
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
void report_vita() noexcept{
 void* handle=dlopen("libVitaAPI.so",RTLD_NOW|RTLD_NOLOAD);
 if(!handle){journal("vita status=not_visible");return;}
 auto version=reinterpret_cast<decltype(&vita_api_version)>(dlsym(handle,"vita_api_version"));
 auto identity=reinterpret_cast<decltype(&vita_game_identity)>(dlsym(handle,"vita_game_identity"));
 auto query=reinterpret_cast<decltype(&vita_symbol_observation)>(dlsym(handle,"vita_symbol_observation"));
 auto submit=reinterpret_cast<decltype(&vita_submit_graphics_v1)>(dlsym(handle,"vita_submit_graphics_v1"));
 if(version && identity && query && submit && version()==1){
    const auto game=identity();
    unsigned observed=0;
    for(unsigned id=0;id<5;++id)if(query(id).state==2)observed|=1u<<id;
    auto extended=reinterpret_cast<decltype(&vita_submit_graphics_v2)>(dlsym(handle,"vita_submit_graphics_v2"));
    const auto queued=extended?extended(1,swaps.load(),failed_swaps.load(),hook_mask.load(),overlay_take_screens(),effective_cap_value.load(),upscale_percent.load()):submit(1,swaps.load(),failed_swaps.load(),hook_mask.load());
    char line[320]{};
    std::snprintf(line,sizeof line,"vita status=connected game_state=%u build_id=%.128s graphics_mask=%u queued=%u",game.state,game.build_id,observed,queued);
    journal(line);
 }else journal("vita status=incompatible");
 dlclose(handle);
}
void snapshot() noexcept{try{report_vita();const auto line=metrics();journal(line.c_str());}catch(...){}}
void periodic_snapshot(EGLBoolean result) noexcept{
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 if(result)++swaps;else ++failed_swaps;
 static std::atomic<long long> next_ms{0};static std::atomic<unsigned> samples{0};
 if(samples.load()>=120)return;
 const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
 auto deadline=next_ms.load();
 if(now<deadline||!next_ms.compare_exchange_strong(deadline,now+5000))return;
 if(samples.fetch_add(1)<120)snapshot();
#else
 (void)result;
#endif
}
#endif
void stop(){active=false;osmium::phase::set_hud_performance(false);effective_cap_value=0;++stats_generation;osmium::phase::set_beacon_radius(0);osmium::phase::set_mesh_options(false,false);osmium::phase::release_surface();osmium::phase::set_client_world(false);osmium::phase::set_entity_radius(0);osmium::phase::set_block_radius(0);osmium::phase::set_entity_shadows(true);osmium::phase::set_occlusion(false);osmium::phase::set_scale(0);osmium::phase::set_particle_level(0);osmium::phase::enable_culler(false);overlay_enable(false);}
void* pin=nullptr; void* preloader=nullptr; void* egl=nullptr; void* gles=nullptr;
using Hook=decltype(&pl_hook);
Hook native_retry_hook=nullptr;std::atomic<unsigned> native_retry_frames{0};
decltype(&eglSwapInterval) orig_interval=nullptr;
decltype(&eglSwapBuffers) orig_swap=nullptr;
decltype(&glTexParameteri) orig_i=nullptr;
decltype(&glTexParameterf) orig_f=nullptr;
decltype(&glSamplerParameteri) orig_si=nullptr;
decltype(&glSamplerParameterf) orig_sf=nullptr;
decltype(&glTexParameteriv) orig_iv=nullptr;
decltype(&glTexParameterfv) orig_fv=nullptr;
decltype(&glSamplerParameteriv) orig_siv=nullptr;
decltype(&glSamplerParameterfv) orig_sfv=nullptr;
struct IntervalState { EGLDisplay d=EGL_NO_DISPLAY; EGLSurface s=EGL_NO_SURFACE; EGLContext c=EGL_NO_CONTEXT; unsigned generation=0; int native=-1; bool overridden=false; };
thread_local IntervalState swap_state;
IntervalState& interval_state(EGLDisplay d,EGLSurface s){
 auto c=eglGetCurrentContext();
 if(swap_state.d!=d||swap_state.s!=s||swap_state.c!=c)swap_state={d,s,c,0,-1,false};
 return swap_state;
}
bool interval_bounds(EGLDisplay d,EGLSurface s,EGLint& lo,EGLint& hi){
 EGLint id=0,count=0; EGLConfig cfg{};
 if(s==EGL_NO_SURFACE||!eglQuerySurface(d,s,EGL_CONFIG_ID,&id))return false;
 const EGLint attrs[]={EGL_CONFIG_ID,id,EGL_NONE};
 return eglChooseConfig(d,attrs,&cfg,1,&count)&&count==1&&eglGetConfigAttrib(d,cfg,EGL_MIN_SWAP_INTERVAL,&lo)&&eglGetConfigAttrib(d,cfg,EGL_MAX_SWAP_INTERVAL,&hi)&&lo<=hi;
}
void apply_interval(EGLDisplay d,EGLSurface s){
 if(!orig_interval)return;
 auto& st=interval_state(d,s);auto gen=config_generation.load();
 if(st.generation==gen)return;st.generation=gen;
 int want=vsync.load();
 if(want<0){if(!st.overridden)return;if(st.native<0){++native_restore_unknown;return;}want=st.native;}
 EGLint lo=0,hi=0;if(!interval_bounds(d,s,lo,hi))return;
 int target=std::clamp(want,lo,hi);++live_interval_attempts;if(target!=want)++live_interval_clamped;
 if(orig_interval(d,target)){++live_interval_ok;effective_interval=target;st.overridden=vsync.load()>=0;}
}
using Damage=EGLBoolean(*)(EGLDisplay,EGLSurface,const EGLint*,EGLint);
Damage orig_khr=nullptr,orig_ext=nullptr;
struct Stats { EGLDisplay d=EGL_NO_DISPLAY; EGLSurface s=EGL_NO_SURFACE; Clock::time_point start{}; unsigned count=0; };
thread_local Stats stats;
thread_local osmium::FrameWindow frame_window;
thread_local Clock::time_point frame_previous{};
thread_local unsigned last_stats_generation=0;
thread_local int last_stats_cap=-1;
thread_local unsigned depth=0;
struct CapState {EGLSurface surface=EGL_NO_SURFACE;EGLContext context=EGL_NO_CONTEXT;EGLDisplay display=EGL_NO_DISPLAY;int cap=0;osmium::FramePacer timer{};unsigned epoch=0;};
thread_local CapState limiter;
void limit_present(EGLDisplay d,EGLSurface s){
 const int global=fps_cap.load(std::memory_order_relaxed),pause=pause_cap.load(std::memory_order_relaxed);
 if(global<=0&&pause<=0){effective_cap_value=0;if(limiter.cap)limiter={};return;}
 const bool paused=overlay_paused();
 const int cap=osmium::effective_cap(global,pause,paused);
 effective_cap_value=cap;
 if(cap<=0){limiter={};return;}
 auto ctx=eglGetCurrentContext();auto now=Clock::now();
 const unsigned epoch=stats_generation.load(std::memory_order_relaxed);
 if(cap!=limiter.cap||s!=limiter.surface||ctx!=limiter.context||d!=limiter.display||epoch!=limiter.epoch)
  limiter={s,ctx,d,cap,{},epoch};
 const auto tick=[](Clock::time_point t){return std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();};
 const auto delay=limiter.timer.delay(tick(now),cap,paused);
 if(delay>0){
  ++cap_sleeps;
  if(paused&&pause>0&&cap==pause)++pause_sleeps;
  std::this_thread::sleep_until(now+std::chrono::nanoseconds(delay));
  cap_sleep_us.fetch_add((tick(Clock::now())-tick(now))/1000,std::memory_order_relaxed);
 }
 limiter.timer.commit(tick(Clock::now()));
}
std::mutex surface_lock; EGLSurface chosen_surface=EGL_NO_SURFACE; EGLContext chosen_context=EGL_NO_CONTEXT; Clock::time_point chosen_at{}; long long chosen_area=0;
bool selected_surface(EGLDisplay d,EGLSurface s){
 thread_local const bool hwui=[](){char n[16]{};prctl(PR_GET_NAME,n,0,0,0);return std::strcmp(n,"RenderThread")==0;}();
 if(hwui||s==EGL_NO_SURFACE||eglGetCurrentSurface(EGL_DRAW)!=s)return false;
 auto c=eglGetCurrentContext();if(c==EGL_NO_CONTEXT)return false;
 std::lock_guard l(surface_lock);auto now=Clock::now();
 if(s!=chosen_surface||c!=chosen_context){EGLint w=0,h=0;if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<320||h<240)return false;long long area=static_cast<long long>(w)*h;if(chosen_at!=Clock::time_point{}&&now-chosen_at<std::chrono::seconds(2)&&area<=chosen_area)return false;chosen_surface=s;chosen_context=c;chosen_area=area;stats={};frame_window.clear();frame_previous={};frame_samples=0;frame_p50=0;frame_p95=0;frame_p99=0;}
 chosen_at=now;return true;
}
void report(EGLBoolean ok,EGLDisplay d,EGLSurface s){
 if(!ok||!active.load(std::memory_order_relaxed)||!fps_enabled.load(std::memory_order_relaxed)){stats={};return;}
 const auto now=Clock::now();
 if(stats.s!=s||stats.d!=d||stats.start==Clock::time_point{}){stats={d,s,now,0};return;}
 ++stats.count;const double elapsed=std::chrono::duration<double>(now-stats.start).count();
 if(elapsed>=1){const double value=stats.count/elapsed;measured_rate=value;overlay_rate(value);stats.start=now;stats.count=0;}
}
template<class F,class... A>EGLBoolean present(F f,EGLDisplay d,EGLSurface s,A... a){
 if(!f)return EGL_FALSE;
 ++depth;bool selected=false;uint64_t own_ns=0;
 if(depth==1&&active.load(std::memory_order_relaxed)){
  try{selected=selected_surface(d,s);if(selected){
   if(native_retry_hook&&native_retry_frames.load(std::memory_order_relaxed)<960&&native_retry_frames.fetch_add(1,std::memory_order_relaxed)%120==0)osmium::phase::install_culler(native_retry_hook);
   apply_interval(d,s);
   const auto own_start=Clock::now();
   own_overlay=true;try{overlay_frame(d,s);}catch(...){}own_overlay=false;
   own_ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-own_start).count();
   limit_present(d,s);
  }}catch(...){own_overlay=false;}
 }
 const auto result=f(d,s,a...);
 if(--depth==0&&selected){
  if(!result){limiter={};osmium::phase::set_client_world(false);}
  report(result,d,s);
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
  if(result){
   const bool world=overlay_world(),paused=overlay_paused();
   if(!world&&!paused)hud_route_unknown.fetch_add(1,std::memory_order_relaxed);
   const auto now=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
   const uint64_t config=(uint64_t(stats_generation.load())<<32)|uint32_t(osmium::phase::scale_effective_value());
   hud_probe.observe(now,overlay_f1_toggles(),config,world,paused,own_ns);
   hud_frames=hud_probe.frames;hud_elapsed_ns=hud_probe.ns;hud_overlay_ns=hud_probe.overlay_ns;hud_phase_config=config;
  }
   periodic_snapshot(result);
#endif
  if(result&&active.load(std::memory_order_relaxed)){
   osmium::phase::apply_live_scale(d,s);
   osmium::phase::set_client_world(overlay_world());
  }
 }
 return result;
}
EGLBoolean swap(EGLDisplay d,EGLSurface s){return present(orig_swap,d,s);}
EGLBoolean khr(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_khr,d,s,r,n);}
EGLBoolean ext(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_ext,d,s,r,n);}
EGLBoolean interval(EGLDisplay d,EGLint requested){
 if(!orig_interval)return EGL_FALSE;
 int original=requested;int setting=vsync.load();if(active)++interval_calls;
 auto surf=eglGetCurrentSurface(EGL_DRAW);
 if(active&&eglGetCurrentDisplay()==d&&surf!=EGL_NO_SURFACE){
 auto& st=interval_state(d,surf);st.native=original;
 EGLint lo=0,hi=0;if(setting>=0&&interval_bounds(d,surf,lo,hi))requested=osmium::swap_interval(requested,setting,lo,hi);
 auto result=orig_interval(d,requested);
 if(result){st.overridden=setting>=0&&requested!=original;effective_interval=requested;}
 if(requested!=original){++interval_changes;if(result)++interval_success;}return result;
 }
 return orig_interval(d,requested);
}
template<class T>T adjust(GLenum p,T v){
 if(!active.load(std::memory_order_relaxed)||own_overlay)return v;
 if(p==0x84FE){const int limit=anisotropy.load(std::memory_order_relaxed);if(limit>0&&v>T(limit)){++aniso_changes;return T(limit); }}
 if(p==0x2801&&v==T(0x2703)&&lighter.load(std::memory_order_relaxed)){++mipmap_changes;return T(0x2701);}
 return v;
}
void texi(GLenum t,GLenum p,GLint v){if(orig_i)orig_i(t,p,adjust(p,v));}
void texf(GLenum t,GLenum p,GLfloat v){if(orig_f)orig_f(t,p,adjust(p,v));}
template<class T>T adjust_sampler(GLenum p,T v){return adjust(p,v);}
void sampi(GLuint t,GLenum p,GLint v){if(orig_si)orig_si(t,p,adjust_sampler(p,v));}
void sampf(GLuint t,GLenum p,GLfloat v){if(orig_sf)orig_sf(t,p,adjust_sampler(p,v));}
template<class T,class F>void vector_param(F f,GLuint t,GLenum p,const T* v,bool sampler){
 if(!f)return;
 if(!active||own_overlay||!v||(p!=0x84FE&&p!=0x2801)){f(t,p,v);return;}
 T value=sampler?adjust_sampler(p,*v):adjust(p,*v);f(t,p,&value);
}
void texiv(GLenum t,GLenum p,const GLint* v){vector_param(orig_iv,t,p,v,false);}
void texfv(GLenum t,GLenum p,const GLfloat* v){vector_param(orig_fv,t,p,v,false);}
void sampiv(GLuint t,GLenum p,const GLint* v){vector_param(orig_siv,t,p,v,true);}
void sampfv(GLuint t,GLenum p,const GLfloat* v){vector_param(orig_sfv,t,p,v,true);}
template<class F>bool attach(Hook h,void* addr,F detour,F& original,const char* name){
 if(original)return true;
 int rc=addr?h(addr,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL):-1;
 bool ok=addr&&rc==0&&original;
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 char msg[256];std::snprintf(msg,sizeof(msg),"hook=%s resolved=%d installed=%d rc=%d original_present=%d",name,int(addr!=nullptr),int(ok),rc,int(original!=nullptr));journal(msg);
#endif
 return ok;
}
bool install(){
 auto hook=reinterpret_cast<Hook>(dlsym(RTLD_DEFAULT,"pl_hook"));
 if(!preloader)preloader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
 if(!hook&&preloader)hook=reinterpret_cast<Hook>(dlsym(preloader,"pl_hook"));
 if(!hook){journal("pl_hook unavailable");osmium::android::log_error("Preloader hook API unavailable");return false;}
 journal("pl_hook resolved");
 Dl_info info{};if(!dladdr(reinterpret_cast<void*>(&install),&info)||!info.dli_fname){osmium::android::log_error("unable to resolve Osmium module image");return false;}
 if(!pin)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
 if(!pin){journal("self lifetime pin failed");osmium::android::log_error("unable to pin Osmium module image");return false;}
 if(!egl)egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 if(!gles)gles=dlopen("libGLESv2.so",RTLD_NOW|RTLD_LOCAL);
 bool ok=false;
 if(egl){void* a=dlsym(egl,"eglSwapBuffers"),*b=dlsym(egl,"eglSwapBuffersWithDamageKHR"),*c=dlsym(egl,"eglSwapBuffersWithDamageEXT");
 ok=attach(hook,a,&swap,orig_swap,"eglSwapBuffers");
 if(b!=a)ok=attach(hook,b,&khr,orig_khr,"eglSwapBuffersWithDamageKHR")||ok;
 if(c!=a&&c!=b)ok=attach(hook,c,&ext,orig_ext,"eglSwapBuffersWithDamageEXT")||ok;
 if(attach(hook,dlsym(egl,"eglSwapInterval"),&interval,orig_interval,"eglSwapInterval"))hook_mask.fetch_or(2);}
 if(gles){if(attach(hook,dlsym(gles,"glTexParameteri"),&texi,orig_i,"glTexParameteri"))hook_mask.fetch_or(4);if(attach(hook,dlsym(gles,"glTexParameterf"),&texf,orig_f,"glTexParameterf"))hook_mask.fetch_or(8);}if(ok)hook_mask.fetch_or(1);
 if(gles){if(attach(hook,dlsym(gles,"glSamplerParameteri"),&sampi,orig_si,"glSamplerParameteri"))hook_mask.fetch_or(16);if(attach(hook,dlsym(gles,"glSamplerParameterf"),&sampf,orig_sf,"glSamplerParameterf"))hook_mask.fetch_or(32);}
 if(gles){if(attach(hook,dlsym(gles,"glTexParameteriv"),&texiv,orig_iv,"glTexParameteriv"))hook_mask.fetch_or(64);if(attach(hook,dlsym(gles,"glTexParameterfv"),&texfv,orig_fv,"glTexParameterfv"))hook_mask.fetch_or(128);if(attach(hook,dlsym(gles,"glSamplerParameteriv"),&sampiv,orig_siv,"glSamplerParameteriv"))hook_mask.fetch_or(256);if(attach(hook,dlsym(gles,"glSamplerParameterfv"),&sampfv,orig_sfv,"glSamplerParameterfv"))hook_mask.fetch_or(512);}
 native_retry_hook=hook;osmium::phase::install_culler(hook);
 osmium::inject::install(reinterpret_cast<void*>(hook));
 // No upload telemetry hooks in the performance build: reuse is unproven.
 // Simple mode uses the native Android surface; no blit/draw probes.
 overlay_install(preloader,fallback);
 if(!ok)osmium::android::log_error("EGL presentation hook installation failed");
 return ok;
}
unsigned saved_live_mask=0;
bool load_config(){
 std::filesystem::create_directories(config_path.parent_path());
 if(!std::filesystem::exists(config_path)){std::ofstream out(config_path);out<<"vsync=-1\nanisotropy=0\nlighter_min_filter=0\ndiagnostics=0\n";if(!out)return false;}
 std::ifstream in(config_path);if(!in)return false;auto c=osmium::read_config(in);
 osmium::guard_experimental_config(c);
 vsync=c.vsync;anisotropy=c.anisotropy;lighter=c.lighter_min_filter;diagnostics=false;fps_enabled=c.fps;fps_corner=c.corner;portuguese=false;fps_cap=c.fps_cap;detailed_hud=false;pause_cap=c.pause_cap;frame_stats=false;ui_scale=c.ui_scale;pacing=false;native_distance=0;native_msaa=0;native_leaves=-1;chunk_culler=c.cave_render_occlusion;hud_performance=c.hud_performance;osmium::phase::set_hud_performance(active&&c.hud_performance);particle_percent=0;upscale_percent=c.upscale_percent;entity_radius=c.entity_radius;block_radius=c.block_radius;entity_shadows=c.entity_shadows;entity_occlusion=c.entity_occlusion;osmium::phase::set_occlusion(active&&c.entity_occlusion);osmium::phase::set_block_radius(active?c.block_radius:0);osmium::phase::set_entity_shadows(!active||c.entity_shadows);beacon_radius=c.beacon_radius;fast_leaves=c.fast_leaves;chunk_mesh=c.chunk_mesh;osmium::phase::set_beacon_radius(active?c.beacon_radius:0);osmium::phase::set_mesh_options(active&&c.fast_leaves,active&&c.chunk_mesh);backend_setting=c.native_hook_backend;osmium::phase::set_entity_radius(active?c.entity_radius:0);osmium::phase::set_scale(active?c.upscale_percent:0);osmium::phase::set_particle_level(0);saved_live_mask=0;buffer_reuse=false;osmium::phase::enable_culler(active&&c.cave_render_occlusion);++config_generation;++stats_generation;
 return true;
}
}
bool overlay_open_url(const char* url){return osmium::android::open_url(vm,url);}
unsigned overlay_hook_mask(){return hook_mask.load();}
std::string overlay_metrics(){
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 return metrics();
#else
 return {};
#endif
}
int overlay_vsync(){return vsync.load();}
int overlay_anisotropy(){return anisotropy.load();}
bool overlay_lighter(){return lighter.load();}
bool overlay_diagnostics(){return diagnostics.load();}
bool overlay_fps(){return fps_enabled.load();}
int overlay_corner(){return fps_corner.load();}
bool overlay_pt(){return portuguese.load();}
bool overlay_refresh(){try{return load_config();}catch(...){return false;}}
int overlay_cap(){return fps_cap.load();}
bool overlay_detailed(){return detailed_hud.load();}
long long overlay_rss(){return rss_kib.load();}
long long overlay_threads(){return thread_count.load();}
int overlay_effective_interval(){return effective_interval.load();}
void overlay_hud_draw(){}
int overlay_pause_cap(){return pause_cap.load();}
bool overlay_frame_stats(){return frame_stats.load();}
int overlay_ui_scale(){return ui_scale.load();}
int overlay_active_cap(){return effective_cap_value.load();}
unsigned long long overlay_frame_samples(){return frame_samples.load();}
double overlay_p50(){return frame_p50.load();}
double overlay_p95(){return frame_p95.load();}
double overlay_p99(){return frame_p99.load();}
bool overlay_pacing(){return pacing.load();}
int overlay_native_distance(){return native_distance.load();}
int overlay_native_msaa(){return native_msaa.load();}
int overlay_native_leaves(){return native_leaves.load();}
unsigned overlay_native_mask(){return native_mask.load();}
bool overlay_chunk_culler(){return chunk_culler.load();}
bool overlay_culler_available(){return osmium::phase::culler_available();}
int overlay_block_radius(){return block_radius.load();}
bool overlay_entity_occlusion(){return entity_occlusion.load();}
bool overlay_entity_shadows(){return entity_shadows.load();}
int overlay_entity_radius(){return entity_radius.load();}
int overlay_beacon_radius(){return beacon_radius.load();}
bool overlay_fast_leaves(){return fast_leaves.load();}
bool overlay_chunk_mesh(){return chunk_mesh.load();}
bool overlay_hud_performance(){return hud_performance.load();}
bool overlay_beacon_available(){return osmium::phase::beacon_available();}
bool overlay_entity_available(){return osmium::phase::entity_available();}
int overlay_scale_effective(){return osmium::phase::scale_effective_value();}
bool overlay_scale_pending(){return osmium::phase::scale_pending();}
std::string overlay_resolution_summary(){return osmium::phase::surface_summary();}
int overlay_upscale_percent(){return upscale_percent.load();}
bool overlay_upscale_available(){return osmium::phase::scale_available();}
int overlay_particle_percent(){return particle_percent.load();}
bool overlay_buffer_reuse(){return buffer_reuse.load();}
bool overlay_particles_available(){return osmium::phase::particles_available();}
unsigned overlay_live_mask(){return saved_live_mask;}
unsigned overlay_live_available(){return osmium::live8::available();}
bool overlay_buffer_available(){return osmium::buffers::available();}
bool overlay_apply(int v,int a,bool l,bool d,bool fps,int corner,bool pt,int cap,bool detailed,int pause,bool stats,int scale,bool paced,int distance,int msaa,int leaves,bool culler,int particle,bool reuse,unsigned live_mask,int upscale,int entity,int beacon,bool shadows,bool occlusion,bool leaves_fast,bool mesh,bool hud_perf ){
 // Experimental HUD Performance and Chunk Mesh stay unavailable in 1.1.
 mesh=false;hud_perf=false;
 if(!osmium::phase::culler_available())culler=false;if(!osmium::phase::entity_available()||!osmium::phase::block_available()||(entity!=24&&entity!=48))entity=0;particle=0;
 if(!osmium::phase::beacon_available()||(beacon!=16&&beacon!=32&&beacon!=48))beacon=0;
 if(!osmium::phase::mesh_available())leaves_fast=false;
 if(!osmium::phase::mesh_native_available())mesh=false;
 const int block=entity;
 if(!osmium::phase::shadows_available())shadows=true;
 // Requested occlusion remains saved; verified native gate handles unavailable builds.
 paced=false;
 // Unsupported native options are forced off above.
 upscale=osmium::render_scale_setting(upscale);
 d=false;detailed=false;stats=false;
 if(!osmium::phase::scale_available())upscale=0;
 live_mask=0;reuse=false;
 distance=0;msaa=0;leaves=-1;if(!osmium::phase::particles_available())particle=0;
 try{auto tmp=config_path;tmp+=".tmp";std::ofstream f(tmp);f<<"render_profile=267105\nvsync="<<v<<"\nanisotropy="<<a<<"\nlighter_min_filter="<<l<<"\ndiagnostics="<<d<<"\nfps="<<fps<<"\ncorner="<<corner<<"\npt="<<false<<"\nfps_cap="<<cap<<"\ndetailed_hud="<<detailed<<"\npause_cap="<<pause<<"\nframe_stats="<<stats<<"\nui_scale="<<scale<<"\npacing="<<paced<<"\nnative_distance="<<distance<<"\nnative_msaa="<<msaa<<"\nnative_leaves="<<leaves<<"\nhud_performance="<<hud_perf<<"\ncave_render_occlusion="<<culler<<"\nparticle_distance_blocks="<<particle<<"\nbuffer_reuse="<<reuse<<"\nlive_mask="<<live_mask<<"\nrender_scale_percent="<<upscale<<"\nbeacon_radius="<<beacon<<"\nentity_view_distance="<<entity<<"\nfast_leaves="<<leaves_fast<<"\nchunk_mesh="<<mesh<<"\nentity_shadows="<<shadows<<"\nentity_occlusion="<<occlusion<<"\nnative_hook_backend="<<backend_setting.load()<<"\n";f.close();if(!f)return false;std::filesystem::rename(tmp,config_path);
 bool stats_changed=hud_performance.load()!=hud_perf||entity_occlusion.load()!=occlusion||block_radius.load()!=block||entity_shadows.load()!=shadows||beacon_radius.load()!=beacon||fast_leaves.load()!=leaves_fast||chunk_mesh.load()!=mesh||entity_radius.load()!=entity||upscale_percent.load()!=upscale||vsync.load()!=v||fps_cap.load()!=cap||pause_cap.load()!=pause||frame_stats.load()!=stats||pacing.load()!=paced||chunk_culler.load()!=culler||particle_percent.load()!=particle||saved_live_mask!=live_mask||anisotropy.load()!=a||lighter.load()!=l||buffer_reuse.load()!=reuse;
 if(vsync.exchange(v)!=v)++config_generation;anisotropy=a;lighter=l;diagnostics=d;fps_enabled=fps;fps_corner=corner;portuguese=false;fps_cap=cap;detailed_hud=detailed;pause_cap=pause;frame_stats=stats;ui_scale=scale;pacing=paced;native_distance=distance;native_msaa=msaa;native_leaves=leaves;chunk_culler=culler;hud_performance=hud_perf;osmium::phase::set_hud_performance(hud_perf);particle_percent=particle;osmium::phase::set_particle_level(particle);upscale_percent=upscale;osmium::phase::set_scale(upscale);entity_radius=entity;block_radius=block;entity_shadows=shadows;entity_occlusion=occlusion;osmium::phase::set_occlusion(occlusion);osmium::phase::set_block_radius(block);osmium::phase::set_entity_shadows(shadows);osmium::phase::set_entity_radius(entity);beacon_radius=beacon;fast_leaves=leaves_fast;chunk_mesh=mesh;osmium::phase::set_beacon_radius(beacon);osmium::phase::set_mesh_options(leaves_fast,mesh);buffer_reuse=reuse;saved_live_mask=live_mask;osmium::phase::enable_culler(culler);if(stats_changed)++stats_generation;
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 char changed[240];std::snprintf(changed,sizeof(changed),"config_applied hud_perf=%d cave_clip=%d chunk_mesh=%d fast_leaves=%d entity_occlusion=%d entity_radius=%d shadows=%d beacon_radius=%d render_scale=%d",int(hud_perf),int(culler),int(mesh),int(leaves_fast),int(occlusion),entity,int(shadows),beacon,upscale);journal(changed);
 try{journal(metrics().c_str());}catch(...){}
#endif
 return true;
 }catch(...){journal("config write failed");osmium::android::log_error("configuration write failed");return false;}}

extern "C" __attribute__((visibility("default"))) bool PLMod_Load(JavaVM* v,const PLModInfo* i){
 try{
 std::lock_guard l(life);stop();osmium::android::log_close();vm=v;external.clear();
 if(!i||i->size<offsetof(PLModInfo,mod_root_path)+sizeof(i->mod_root_path)||!i->mod_root_path||!*i->mod_root_path){osmium::android::log_error("PLMod_Load rejected: invalid PLModInfo");return false;}
 fallback=std::filesystem::path(i->mod_root_path)/"data";config_path=fallback/"osmium.properties";
 osmium::android::log_open(fallback);
 osmium::android::log_info("lifecycle=load");
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 journal("expected_native_build_id=fe42af0577971740c92ff18cd32978ef4287d824");
 journal("phase=load result=true revision=1.1.0-26.71");
#endif
 return true;
 }catch(...){osmium::android::log_error("PLMod_Load exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Enable(){
 std::lock_guard l(life);stop();
 try{
 osmium::android::log_info("lifecycle=enable begin");
 if(config_path.empty()){osmium::android::log_error("PLMod_Enable failed: configuration path unavailable");return false;}
 try{if(!load_config())osmium::android::log_warn("configuration unavailable; native defaults retained");}catch(...){osmium::android::log_warn("configuration exception; native defaults retained");}
 native_mask=0;native_changed=0;
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 journal("native file overrides disabled: live-only policy");
#endif
 osmium::phase::configure_backend(backend_setting.load());osmium::phase::set_scale(upscale_percent.load());bool hooked=install();active=true;osmium::phase::set_hud_performance(hud_performance.load());osmium::phase::set_beacon_radius(beacon_radius.load());osmium::phase::set_mesh_options(fast_leaves.load(),chunk_mesh.load());osmium::phase::set_entity_radius(entity_radius.load());osmium::phase::set_block_radius(block_radius.load());osmium::phase::set_entity_shadows(entity_shadows.load());osmium::phase::set_occlusion(entity_occlusion.load());osmium::phase::set_scale(upscale_percent.load());osmium::phase::set_particle_level(osmium::phase::particles_available()?particle_percent.load():0);osmium::phase::enable_culler(chunk_culler.load());overlay_enable(hooked);
 if(hooked)osmium::android::log_info("lifecycle=enable complete; graphics hooks active");
 else osmium::android::log_warn("lifecycle=enable complete; graphics hooks unavailable");
#ifdef OSMIUM_ENABLE_DIAGNOSTICS
 snapshot();
#endif
 return true;
 }catch(...){stop();osmium::android::log_error("PLMod_Enable exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Disable(){
 std::lock_guard l(life);stop();osmium::android::log_info("lifecycle=disable");return true;
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Unload(){
 std::lock_guard l(life);stop();osmium::android::log_info("lifecycle=unload");osmium::android::log_close();return true;
}

