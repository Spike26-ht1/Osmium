#include "policy.hpp"
#include "native_options.hpp"
#include "platform/culler.h"
#include "platform/buffer_reuse.h"
#include "platform/live_state.h"
#include "platform/native_settings.h"
#include "overlay.hpp"
#include "platform/storage.h"
#include <sstream>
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
namespace {
using Clock=std::chrono::steady_clock;
std::mutex life;
std::atomic<bool> active{false};
std::atomic<int> vsync{-1},anisotropy{0};
std::atomic<bool> lighter{false},diagnostics{true};
std::filesystem::path config_path, fallback, external;
JavaVM* vm=nullptr;
std::mutex journal_lock,wait_lock; std::condition_variable wake; std::thread worker;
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
std::atomic<int> particle_percent{0},upscale_percent{0},entity_radius{0};
std::atomic<bool> beacon_culling{false},texture_downscale{false};
std::atomic<unsigned> backend_setting{0};
std::atomic<unsigned> stats_generation{1};
std::atomic<unsigned long long> pacing_missed{0};
std::atomic<unsigned long long> pause_sleeps{0},frame_samples{0};
std::atomic<double> frame_p50{0},frame_p95{0},frame_p99{0};
std::atomic<unsigned long long> cap_sleeps{0},cap_sleep_us{0},hud_draws{0},aniso_requests{0},mipmap_requests{0},vector_calls{0};
std::atomic<long long> rss_kib{-1},thread_count{-1};
void sample_process(){std::ifstream f("/proc/self/status");std::string line;while(std::getline(f,line)){if(line.starts_with("VmRSS:")){std::istringstream in(line.substr(6));long long v;if(in>>v)rss_kib=v;}else if(line.starts_with("Threads:")){std::istringstream in(line.substr(8));long long v;if(in>>v)thread_count=v;}}}

std::string metrics(){std::ostringstream o;o<<"swaps="<<swaps.load()<<" failed_swaps="<<failed_swaps.load()<<" swap_rate="<<measured_rate.load()<<" hook_mask="<<hook_mask.load()<<" interval_calls="<<interval_calls.load()<<" interval_changes="<<interval_changes.load()<<" interval_success="<<interval_success.load()<<" texture_calls="<<texture_calls.load()<<" aniso_changes="<<aniso_changes.load()<<" mipmap_changes="<<mipmap_changes.load()<<" live_interval_attempts="<<live_interval_attempts.load()<<" live_interval_ok="<<live_interval_ok.load()<<" live_interval_clamped="<<live_interval_clamped.load()<<" native_restore_unknown="<<native_restore_unknown.load()<<" effective_interval="<<effective_interval.load()<<" sampler_calls="<<sampler_calls.load()<<" sampler_changes="<<sampler_changes.load()<<" requested_vsync="<<vsync.load()<<" requested_anisotropy="<<anisotropy.load()<<" requested_mipmap="<<lighter.load()<<" fps_cap="<<fps_cap.load()<<" cap_sleeps="<<cap_sleeps.load()<<" cap_sleep_us="<<cap_sleep_us.load()<<" hud_draws="<<hud_draws.load()<<" aniso_requests="<<aniso_requests.load()<<" mipmap_requests="<<mipmap_requests.load()<<" vector_calls="<<vector_calls.load()<<" rss_kib="<<rss_kib.load()<<" threads="<<thread_count.load()<<" pause_cap="<<pause_cap.load()<<" effective_cap="<<effective_cap_value.load()<<" pause_sleeps="<<pause_sleeps.load()<<" frame_stats="<<frame_stats.load()<<" frame_samples="<<frame_samples.load()<<" frame_p50_ms="<<frame_p50.load()<<" frame_p95_ms="<<frame_p95.load()<<" frame_p99_ms="<<frame_p99.load()<<" pacing="<<pacing.load()<<" pacing_waits="<<pacing_waits.load()<<" pacing_rebases="<<pacing_rebases.load()<<" native_option_mask="<<native_mask.load()<<" native_file_changed_mask="<<native_changed.load()<<" native_requested_distance="<<native_distance.load()<<" native_requested_msaa="<<native_msaa.load()<<" native_requested_leaves="<<native_leaves.load()<<" particle_percent="<<particle_percent.load()<<" chunk_culler="<<chunk_culler.load()<<" pacing_missed_deadlines="<<pacing_missed.load()<<" swap_cpu_ns="<<swap_cpu_ns.load()<<" swap_cpu_samples="<<swap_cpu_samples.load()<<" pacing_sleep_ns="<<pacing_sleep_ns.load()<<osmium::phase::culler_metrics()<<osmium::buffers::metrics()<<osmium::live8::metrics();return o.str();}
void journal(const std::string& msg){std::lock_guard l(journal_lock);osmium::android::log_line(fallback,msg.c_str());if(!external.empty()&&external!=fallback)osmium::android::log_line(external,msg.c_str());}
void rotate(const std::filesystem::path& p){std::error_code ec;auto a=p/"logs/latest.log",b=p/"logs/previous.log";if(std::filesystem::exists(a,ec))std::filesystem::rename(a,b,ec);}
void locate(){auto p=osmium::android::media_root(vm,fallback.parent_path());if(!p.empty()){std::lock_guard l(journal_lock);if(external.empty()){external=p;if(external!=fallback){rotate(external);std::ifstream f(fallback/"logs/latest.log");std::string line;while(std::getline(f,line))osmium::android::log_line(external,line.c_str());}osmium::android::log_line(external,"Osmium 1.0 module test: external log ready");}}}
void loop(){while(active){try{locate();sample_process();if(diagnostics)journal(metrics());}catch(...){}std::unique_lock l(wait_lock);wake.wait_for(l,std::chrono::seconds(3),[]{return !active.load();});}}
void stop(){osmium::phase::set_texture(false);osmium::phase::set_beacon(false);osmium::phase::release_surface();osmium::phase::set_client_world(false);osmium::phase::set_entity_radius(0);osmium::phase::set_scale(0);osmium::live8::set_mask(0);osmium::phase::set_particle_level(0);osmium::buffers::set_enabled(false);osmium::phase::enable_culler(false);active=false;overlay_enable(false);wake.notify_all();if(worker.joinable())worker.join();}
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
struct CapState {EGLSurface surface=EGL_NO_SURFACE;EGLContext context=EGL_NO_CONTEXT;EGLDisplay display=EGL_NO_DISPLAY;int cap=0;Clock::time_point previous{},deadline{};bool paced=false;};
thread_local CapState limiter;
void limit_present(EGLDisplay d,EGLSurface s){
 const bool paused=pause_cap.load()>0&&overlay_paused();const int cap=osmium::effective_cap(fps_cap.load(),pause_cap.load(),paused);effective_cap_value=cap;auto ctx=eglGetCurrentContext();auto now=Clock::now();
 bool paced=false; // Retired until controlled pacing benchmark.if(cap!=limiter.cap||s!=limiter.surface||ctx!=limiter.context||d!=limiter.display||paced!=limiter.paced){limiter={s,ctx,d,cap,{},{},paced};}
 if(cap>0&&limiter.previous!=Clock::time_point{}){
 auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(now-limiter.previous).count();
 auto delay=osmium::cap_delay_ns(cap,elapsed);if(paced&&limiter.deadline!=Clock::time_point{}){auto n=std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();auto dl=std::chrono::duration_cast<std::chrono::nanoseconds>(limiter.deadline.time_since_epoch()).count();delay=osmium::pacing_delay_ns(n,dl,1000000000LL/cap);if(delay>0)++pacing_waits;else if(now>limiter.deadline)++pacing_missed;}
 if(delay>0){auto deadline=now+std::chrono::nanoseconds(delay);std::this_thread::sleep_until(deadline);if(paced)pacing_sleep_ns+=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-now).count());++cap_sleeps;if(paused)++pause_sleeps;cap_sleep_us+=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-now).count());}
 }
 limiter.previous=Clock::now();if(paced&&cap>0){auto period=std::chrono::nanoseconds(1000000000LL/cap);auto actual=std::chrono::duration_cast<std::chrono::nanoseconds>(limiter.previous.time_since_epoch()).count();auto old=std::chrono::duration_cast<std::chrono::nanoseconds>(limiter.deadline.time_since_epoch()).count();
 if(old>0&&actual-old>period.count()/4)++pacing_rebases;
 limiter.deadline=Clock::time_point(std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(osmium::next_pacing_deadline_ns(old,actual,period.count()))));}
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
 if(!ok||!active.load()||s!=eglGetCurrentSurface(EGL_DRAW))return;
 ++swaps;
 auto now=Clock::now();
 if(last_stats_generation!=stats_generation.load()||last_stats_cap!=effective_cap_value.load()){last_stats_generation=stats_generation.load();last_stats_cap=effective_cap_value.load();frame_window.clear();frame_previous={};frame_samples=0;frame_p50=0;frame_p95=0;frame_p99=0;stats={};}
 if(frame_stats.load()){
 if(frame_previous!=Clock::time_point{}){double delta=std::chrono::duration<double,std::milli>(now-frame_previous).count();if(delta>2000){frame_window.clear();frame_samples=0;frame_p50=0;frame_p95=0;frame_p99=0;}else frame_window.add(delta);}
 frame_previous=now;
 }else{if(frame_previous!=Clock::time_point{}){frame_window.clear();frame_samples=0;frame_p50=0;frame_p95=0;frame_p99=0;}frame_previous={};}
 if(stats.s!=s||stats.d!=d||stats.start==Clock::time_point{}){stats={d,s,now,0};return;}
 ++stats.count; double elapsed=std::chrono::duration<double>(now-stats.start).count();
 if(elapsed>=2){if(frame_stats){frame_samples=frame_window.count;frame_p50=frame_window.percentile(50);frame_p95=frame_window.percentile(95);frame_p99=frame_window.percentile(99);}measured_rate=stats.count/elapsed;overlay_rate(measured_rate.load());if(diagnostics)__android_log_print(ANDROID_LOG_INFO,"Osmium","surface=%p swap_rate=%.2f/s mean_interval=%.2fms",s,stats.count/elapsed,elapsed*1000/stats.count);stats.start=now;stats.count=0;}
}
template<class F,class... A>EGLBoolean present(F f,EGLDisplay d,EGLSurface s,A... a){
 if(!f)return EGL_FALSE;
 ++depth; bool selected=false; if(depth==1&&active){try{selected=selected_surface(d,s);if(selected){if(native_retry_hook&&!osmium::phase::particles_available()&&!overlay_world()&&native_retry_frames.fetch_add(1)%120==0){osmium::phase::install_culler(native_retry_hook);if(osmium::phase::particles_available())osmium::phase::set_particle_level(particle_percent.load());}osmium::live8::suspend();osmium::buffers::suspend();apply_interval(d,s);own_overlay=true;try{overlay_frame(d,s);}catch(...){}own_overlay=false;limit_present(d,s);}}catch(...){own_overlay=false;}} auto begin=Clock::now();auto result=f(d,s,a...); if(--depth==0&&selected){swap_cpu_ns+=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-begin).count());++swap_cpu_samples;if(!result){++failed_swaps;osmium::phase::set_client_world(false);}report(result,d,s);if(result&&active){osmium::phase::apply_live_scale(d,s);auto current=eglGetCurrentContext();bool world=overlay_world();osmium::phase::set_client_world(world);if(world){static thread_local unsigned size_sample=0;if(++size_sample%60==1){EGLint sw=0,sh=0;if(eglQuerySurface(d,s,EGL_WIDTH,&sw)&&eglQuerySurface(d,s,EGL_HEIGHT,&sh)){osmium::live8::set_surface_size(sw,sh);osmium::phase::observe_surface(sw,sh);}}}osmium::buffers::frame(current,world);osmium::live8::frame(current,world);}}return result;
}
EGLBoolean swap(EGLDisplay d,EGLSurface s){return present(orig_swap,d,s);}
EGLBoolean khr(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_khr,d,s,r,n);}
EGLBoolean ext(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_ext,d,s,r,n);}
EGLBoolean interval(EGLDisplay d,EGLint requested){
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
osmium::Config texture_config(){osmium::Config c;c.anisotropy=anisotropy.load();c.lighter_min_filter=lighter.load();return c;}
template<class T>T adjust(GLenum p,T v){if(!active||own_overlay)return v; if(p!=0x84FE&&p!=0x2801)return v;++texture_calls;if(p==0x84FE)++aniso_requests;else ++mipmap_requests;auto next=osmium::texture_value(p,v,texture_config());if(next!=v){if(p==0x84FE)++aniso_changes;else ++mipmap_changes;}return next;}
void texi(GLenum t,GLenum p,GLint v){orig_i(t,p,adjust(p,v));}
void texf(GLenum t,GLenum p,GLfloat v){orig_f(t,p,adjust(p,v));}
template<class T>T adjust_sampler(GLenum p,T v){
 if(!active||own_overlay||(p!=0x84FE&&p!=0x2801))return v;
 ++sampler_calls;if(p==0x84FE)++aniso_requests;else ++mipmap_requests;auto next=osmium::texture_value(p,v,texture_config());if(next!=v)++sampler_changes;return next;
}
void sampi(GLuint t,GLenum p,GLint v){orig_si(t,p,adjust_sampler(p,v));}
void sampf(GLuint t,GLenum p,GLfloat v){orig_sf(t,p,adjust_sampler(p,v));}
template<class T,class F>void vector_param(F f,GLuint t,GLenum p,const T* v,bool sampler){
 if(!active||own_overlay||!v||(p!=0x84FE&&p!=0x2801)){f(t,p,v);return;}
 ++vector_calls; T value=sampler?adjust_sampler(p,*v):adjust(p,*v);f(t,p,&value);
}
void texiv(GLenum t,GLenum p,const GLint* v){vector_param(orig_iv,t,p,v,false);}
void texfv(GLenum t,GLenum p,const GLfloat* v){vector_param(orig_fv,t,p,v,false);}
void sampiv(GLuint t,GLenum p,const GLint* v){vector_param(orig_siv,t,p,v,true);}
void sampfv(GLuint t,GLenum p,const GLfloat* v){vector_param(orig_sfv,t,p,v,true);}
template<class F>bool attach(Hook h,void* addr,F detour,F& original,const char* name){
 if(original)return true;
 bool ok=addr&&h(addr,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL)==0&&original;
 __android_log_print(ok?ANDROID_LOG_INFO:ANDROID_LOG_WARN,"Osmium","%s target=%p resolved=%d hooked=%d original=%p",name,addr,int(addr!=nullptr),int(ok),reinterpret_cast<void*>(original));journal(std::string(name)+(ok?" installed":" unavailable"));return ok;
}
bool install(){
 auto hook=reinterpret_cast<Hook>(dlsym(RTLD_DEFAULT,"pl_hook"));
 if(!preloader)preloader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
 if(!hook&&preloader)hook=reinterpret_cast<Hook>(dlsym(preloader,"pl_hook"));
 if(!hook){journal("pl_hook unavailable");return false;}
 Dl_info info{};if(!dladdr(reinterpret_cast<void*>(&install),&info)||!info.dli_fname)return false;
 if(!pin)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
 if(!pin){journal("self lifetime pin failed");return false;}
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
 // No upload telemetry hooks in the performance build: reuse is unproven.
 // Simple mode uses the native Android surface; no blit/draw probes.
 overlay_install(preloader,external.empty()?fallback:external);
 return ok;
}
unsigned saved_live_mask=0;
bool load_config(){
 std::filesystem::create_directories(config_path.parent_path());
 if(!std::filesystem::exists(config_path)){std::ofstream out(config_path);out<<"vsync=-1\nanisotropy=0\nlighter_min_filter=0\ndiagnostics=1\n";if(!out)return false;}
 std::ifstream in(config_path);if(!in)return false;auto c=osmium::read_config(in);
 vsync=c.vsync;anisotropy=c.anisotropy;lighter=c.lighter_min_filter;diagnostics=c.diagnostics;fps_enabled=c.fps;fps_corner=c.corner;portuguese=c.pt;fps_cap=c.fps_cap;detailed_hud=c.detailed_hud;pause_cap=c.pause_cap;frame_stats=c.frame_stats;ui_scale=c.ui_scale;pacing=false;native_distance=0;native_msaa=0;native_leaves=-1;chunk_culler=c.chunk_culler;particle_percent=c.particle_percent;upscale_percent=c.upscale_percent;entity_radius=c.entity_radius;texture_downscale=c.texture_downscale;osmium::phase::set_texture(active&&c.diagnostics);beacon_culling=c.beacon_culling;osmium::phase::set_beacon(active&&c.beacon_culling);backend_setting=c.native_hook_backend;osmium::phase::set_entity_radius(active?c.entity_radius:0);osmium::phase::set_scale(active?c.upscale_percent:0);osmium::phase::set_particle_level(active&&osmium::phase::particles_available()?c.particle_percent:0);saved_live_mask=0;osmium::live8::set_mask(0);buffer_reuse=false;osmium::buffers::set_enabled(false);osmium::phase::enable_culler(active&&c.chunk_culler);++config_generation;++stats_generation;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","config=%s",config_path.c_str());return true;
}
}
unsigned overlay_hook_mask(){return hook_mask.load();}
std::string overlay_metrics(){return metrics();}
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
void overlay_hud_draw(){++hud_draws;}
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
int overlay_entity_radius(){return entity_radius.load();}
bool overlay_texture(){return texture_downscale.load();}
bool overlay_texture_available(){return osmium::phase::texture_available();}
bool overlay_beacon(){return beacon_culling.load();}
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
bool overlay_apply(int v,int a,bool l,bool d,bool fps,int corner,bool pt,int cap,bool detailed,int pause,bool stats,int scale,bool paced,int distance,int msaa,int leaves,bool culler,int particle,bool reuse,unsigned live_mask,int upscale,int entity,bool beacon,bool texture){
 if(!osmium::phase::texture_available())texture=false;
 if(!osmium::phase::beacon_available())beacon=false;
 paced=false;
 if(entity!=24&&entity!=48)entity=0;if(!osmium::phase::entity_available())entity=0;
 if(upscale!=50&&upscale!=75)upscale=0;
 if(!osmium::phase::scale_available())upscale=0;
 live_mask=0;reuse=false;
 distance=0;msaa=0;leaves=-1;if(!osmium::phase::particles_available())particle=0;
 try{auto tmp=config_path;tmp+=".tmp";std::ofstream f(tmp);f<<"vsync="<<v<<"\nanisotropy="<<a<<"\nlighter_min_filter="<<l<<"\ndiagnostics="<<d<<"\nfps="<<fps<<"\ncorner="<<corner<<"\npt="<<pt<<"\nfps_cap="<<cap<<"\ndetailed_hud="<<detailed<<"\npause_cap="<<pause<<"\nframe_stats="<<stats<<"\nui_scale="<<scale<<"\npacing="<<paced<<"\nnative_distance="<<distance<<"\nnative_msaa="<<msaa<<"\nnative_leaves="<<leaves<<"\nchunk_culler="<<culler<<"\nparticle_distance_blocks="<<particle<<"\nbuffer_reuse="<<reuse<<"\nlive_mask="<<live_mask<<"\nsurface_scale_corrected_percent="<<upscale<<"\ntexture_downscale_owned="<<texture<<"\nbeacon_culling="<<beacon<<"\nentity_radius="<<entity<<"\nnative_hook_backend="<<backend_setting.load()<<"\n";f.close();if(!f)return false;std::filesystem::rename(tmp,config_path);
 bool stats_changed=texture_downscale.load()!=texture||beacon_culling.load()!=beacon||entity_radius.load()!=entity||upscale_percent.load()!=upscale||vsync.load()!=v||fps_cap.load()!=cap||pause_cap.load()!=pause||frame_stats.load()!=stats||pacing.load()!=paced||chunk_culler.load()!=culler||particle_percent.load()!=particle||saved_live_mask!=live_mask||anisotropy.load()!=a||lighter.load()!=l||buffer_reuse.load()!=reuse;
 if(vsync.exchange(v)!=v)++config_generation;anisotropy=a;lighter=l;diagnostics=d;fps_enabled=fps;fps_corner=corner;portuguese=pt;fps_cap=cap;detailed_hud=detailed;pause_cap=pause;frame_stats=stats;ui_scale=scale;pacing=paced;native_distance=distance;native_msaa=msaa;native_leaves=leaves;chunk_culler=culler;particle_percent=particle;osmium::phase::set_particle_level(particle);upscale_percent=upscale;osmium::phase::set_scale(upscale);entity_radius=entity;osmium::phase::set_entity_radius(entity);beacon_culling=beacon;osmium::phase::set_beacon(beacon);texture_downscale=texture;osmium::phase::set_texture(d);buffer_reuse=reuse;saved_live_mask=live_mask;osmium::live8::set_mask(live_mask);osmium::buffers::set_enabled(reuse);osmium::phase::enable_culler(culler);if(stats_changed)++stats_generation;
 journal("settings applied vsync="+std::to_string(v)+" anisotropy="+std::to_string(a)+" mipmap="+std::to_string(l)+" fps_cap="+std::to_string(cap)+" detailed_hud="+std::to_string(detailed)+" pause_cap="+std::to_string(pause)+" frame_stats="+std::to_string(stats)+" ui_scale="+std::to_string(scale)+" pacing="+std::to_string(paced)+" distance="+std::to_string(distance)+" msaa="+std::to_string(msaa)+" leaves="+std::to_string(leaves)+" culler="+std::to_string(culler)+" particle_percent="+std::to_string(particle)+" buffer_reuse="+std::to_string(reuse)+" live_mask="+std::to_string(live_mask)+" upscale_percent="+std::to_string(upscale)+" entity_radius="+std::to_string(entity));return true;
 }catch(...){journal("config write failed");return false;}}

extern "C" __attribute__((visibility("default"))) bool PLMod_Load(JavaVM* v,const PLModInfo* i){
 try{
 std::lock_guard l(life);stop();vm=v;external.clear();
 __android_log_print(ANDROID_LOG_INFO,"Osmium","PLMod_Load module test");
 if(!i||i->size<offsetof(PLModInfo,mod_root_path)+sizeof(i->mod_root_path)||!i->mod_root_path||!*i->mod_root_path){__android_log_print(ANDROID_LOG_ERROR,"Osmium","invalid PLModInfo");return false;}
 fallback=std::filesystem::path(i->mod_root_path)/"data";config_path=fallback/"osmium.properties";
 rotate(fallback);
 try{locate();}catch(...){__android_log_print(ANDROID_LOG_WARN,"Osmium","external media discovery failed");}
 journal("phase=load result=true revision=client-28-visibility-26.70");return true;
 }catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Load exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Enable(){
 std::lock_guard l(life);stop();
 try{
 journal("phase=enable revision=client-28-visibility-26.70");
 if(config_path.empty())return false;
 try{if(!load_config())journal("config unavailable; native defaults");}catch(...){journal("config exception; native defaults");}
 // Test 6: no game options.txt writes, including old saved requests.
 native_mask=0;native_changed=0;journal("native file overrides disabled: live-only policy");
 osmium::phase::configure_backend(backend_setting.load());osmium::phase::set_scale(upscale_percent.load());osmium::phase::set_texture(diagnostics.load());bool hooked=install();active=true;osmium::phase::set_beacon(beacon_culling.load());osmium::phase::set_entity_radius(entity_radius.load());osmium::phase::set_scale(upscale_percent.load());osmium::live8::set_mask(saved_live_mask);osmium::phase::set_particle_level(osmium::phase::particles_available()?particle_percent.load():0);osmium::buffers::set_enabled(buffer_reuse.load());osmium::phase::enable_culler(chunk_culler.load());journal("native culler ready="+std::to_string(osmium::phase::culler_available()));overlay_enable(hooked);worker=std::thread(loop);
 journal(hooked?"EGL active; result=true":"EGL unavailable; diagnostic-only result=true");return true;
 }catch(...){stop();__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Enable exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Disable(){std::lock_guard l(life);stop();journal("phase=disable");return true;}
extern "C" __attribute__((visibility("default"))) bool PLMod_Unload(){std::lock_guard l(life);stop();journal("phase=unload");return true;}
