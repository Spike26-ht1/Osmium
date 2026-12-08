#include "policy.hpp"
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
namespace {
using Clock=std::chrono::steady_clock;
std::mutex life;
std::atomic<bool> active{false};
std::atomic<int> vsync{-1},anisotropy{0};
std::atomic<bool> lighter{false},diagnostics{true};
std::filesystem::path config_path, fallback, external;
JavaVM* vm=nullptr;
std::mutex journal_lock,wait_lock; std::condition_variable wake; std::thread worker;
std::atomic<double> measured_rate{0}; std::atomic<unsigned long long> swaps{0};
void journal(const std::string& msg){std::lock_guard l(journal_lock);osmium::android::log_line(fallback,msg.c_str());if(!external.empty()&&external!=fallback)osmium::android::log_line(external,msg.c_str());}
void rotate(const std::filesystem::path& p){std::error_code ec;auto a=p/"logs/latest.log",b=p/"logs/previous.log";if(std::filesystem::exists(a,ec))std::filesystem::rename(a,b,ec);}
void locate(){auto p=osmium::android::media_root(vm,fallback.parent_path());if(!p.empty()){std::lock_guard l(journal_lock);if(external.empty()){external=p;osmium::android::log_line(external,"Osmium 1.0 restart UI: external log ready");}}}
void loop(){while(active){try{locate();journal("swap_count="+std::to_string(swaps.load())+" swap_rate="+std::to_string(measured_rate.load()));}catch(...){}std::unique_lock l(wait_lock);wake.wait_for(l,std::chrono::seconds(3),[]{return !active.load();});}}
void stop(){active=false;overlay_enable(false);wake.notify_all();if(worker.joinable())worker.join();}
void* pin=nullptr; void* preloader=nullptr; void* egl=nullptr; void* gles=nullptr;
using Hook=decltype(&pl_hook);
decltype(&eglSwapInterval) orig_interval=nullptr;
decltype(&eglSwapBuffers) orig_swap=nullptr;
decltype(&glTexParameteri) orig_i=nullptr;
decltype(&glTexParameterf) orig_f=nullptr;
using Damage=EGLBoolean(*)(EGLDisplay,EGLSurface,const EGLint*,EGLint);
Damage orig_khr=nullptr,orig_ext=nullptr;
struct Stats { EGLDisplay d=EGL_NO_DISPLAY; EGLSurface s=EGL_NO_SURFACE; Clock::time_point start{}; unsigned count=0; };
thread_local Stats stats;
thread_local unsigned depth=0;
void report(EGLBoolean ok,EGLDisplay d,EGLSurface s){
 if(!ok||!active.load()||s!=eglGetCurrentSurface(EGL_DRAW))return;
 ++swaps;
 auto now=Clock::now();
 if(stats.s!=s||stats.d!=d||stats.start==Clock::time_point{}){stats={d,s,now,0};return;}
 ++stats.count; double elapsed=std::chrono::duration<double>(now-stats.start).count();
 if(elapsed>=2){measured_rate=stats.count/elapsed;overlay_rate(measured_rate.load());if(diagnostics)__android_log_print(ANDROID_LOG_INFO,"Osmium","surface=%p swap_rate=%.2f/s mean_interval=%.2fms",s,stats.count/elapsed,elapsed*1000/stats.count);stats.start=now;stats.count=0;}
}
template<class F,class... A>EGLBoolean present(F f,EGLDisplay d,EGLSurface s,A... a){
 ++depth; if(depth==1&&active){try{overlay_frame(d,s);}catch(...){}} auto result=f(d,s,a...); if(--depth==0)report(result,d,s);return result;
}
EGLBoolean swap(EGLDisplay d,EGLSurface s){return present(orig_swap,d,s);}
EGLBoolean khr(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_khr,d,s,r,n);}
EGLBoolean ext(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(orig_ext,d,s,r,n);}
EGLBoolean interval(EGLDisplay d,EGLint requested){
 int setting=vsync.load();
 if(active.load()&&setting>=0&&eglGetCurrentDisplay()==d&&eglGetCurrentSurface(EGL_DRAW)!=EGL_NO_SURFACE){
 EGLint id=0,lo=0,hi=0,count=0; EGLConfig cfg{};
 if(eglQuerySurface(d,eglGetCurrentSurface(EGL_DRAW),EGL_CONFIG_ID,&id)){
 const EGLint attrs[]={EGL_CONFIG_ID,id,EGL_NONE};
 if(eglChooseConfig(d,attrs,&cfg,1,&count)&&count==1&&eglGetConfigAttrib(d,cfg,EGL_MIN_SWAP_INTERVAL,&lo)&&eglGetConfigAttrib(d,cfg,EGL_MAX_SWAP_INTERVAL,&hi))requested=osmium::swap_interval(requested,setting,lo,hi);
 }}
 return orig_interval(d,requested);
}
osmium::Config texture_config(){osmium::Config c;c.anisotropy=anisotropy.load();c.lighter_min_filter=lighter.load();return c;}
void texi(GLenum t,GLenum p,GLint v){if(active.load())v=osmium::texture_value(p,v,texture_config());orig_i(t,p,v);}
void texf(GLenum t,GLenum p,GLfloat v){if(active.load())v=osmium::texture_value(p,v,texture_config());orig_f(t,p,v);}
template<class F>bool attach(Hook h,void* addr,F detour,F& original,const char* name){
 if(original)return true;
 bool ok=addr&&h(addr,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL)==0&&original;
 journal(std::string(name)+(ok?" installed":" unavailable"));return ok;
}
bool install(){
 auto hook=reinterpret_cast<Hook>(dlsym(RTLD_DEFAULT,"pl_hook"));
 if(!preloader)preloader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
 if(!hook&&preloader)hook=reinterpret_cast<Hook>(dlsym(preloader,"pl_hook"));
 if(!hook){journal("pl_hook unavailable");return false;}
 Dl_info info{};if(!dladdr(reinterpret_cast<void*>(&install),&info)||!info.dli_fname)return false;
 if(!pin)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
 if(!pin)return false;
 if(!egl)egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
 if(!gles)gles=dlopen("libGLESv3.so",RTLD_NOW|RTLD_LOCAL);
 bool ok=false;
 if(egl){void* a=dlsym(egl,"eglSwapBuffers"),*b=dlsym(egl,"eglSwapBuffersWithDamageKHR"),*c=dlsym(egl,"eglSwapBuffersWithDamageEXT");
 ok=attach(hook,a,&swap,orig_swap,"eglSwapBuffers");
 if(b!=a)ok=attach(hook,b,&khr,orig_khr,"eglSwapBuffersWithDamageKHR")||ok;
 if(c!=a&&c!=b)ok=attach(hook,c,&ext,orig_ext,"eglSwapBuffersWithDamageEXT")||ok;
 attach(hook,dlsym(egl,"eglSwapInterval"),&interval,orig_interval,"eglSwapInterval");}
 if(gles){attach(hook,dlsym(gles,"glTexParameteri"),&texi,orig_i,"glTexParameteri");attach(hook,dlsym(gles,"glTexParameterf"),&texf,orig_f,"glTexParameterf");}
 overlay_install(preloader,external.empty()?fallback:external);
 return ok;
}
bool load_config(){
 std::filesystem::create_directories(config_path.parent_path());
 if(!std::filesystem::exists(config_path)){std::ofstream out(config_path);out<<"vsync=-1\nanisotropy=0\nlighter_min_filter=0\ndiagnostics=1\n";if(!out)return false;}
 std::ifstream in(config_path);if(!in)return false;auto c=osmium::read_config(in);
 vsync=c.vsync;anisotropy=c.anisotropy;lighter=c.lighter_min_filter;diagnostics=c.diagnostics;
 __android_log_print(ANDROID_LOG_INFO,"Osmium","config=%s",config_path.c_str());return true;
}
}
int overlay_vsync(){return vsync.load();}
int overlay_anisotropy(){return anisotropy.load();}
bool overlay_lighter(){return lighter.load();}
bool overlay_diagnostics(){return diagnostics.load();}
void overlay_apply(int v,int a,bool l,bool d){vsync=v;anisotropy=a;lighter=l;diagnostics=d;try{auto tmp=config_path;tmp+=".tmp";std::ofstream f(tmp);f<<"vsync="<<v<<"\nanisotropy="<<a<<"\nlighter_min_filter="<<l<<"\ndiagnostics="<<d<<"\n";f.close();if(f)std::filesystem::rename(tmp,config_path);}catch(...){journal("config write failed");}}
extern "C" __attribute__((visibility("default"))) bool PLMod_Load(JavaVM* v,const PLModInfo* i){
 try{
 std::lock_guard l(life);stop();vm=v;external.clear();
 __android_log_print(ANDROID_LOG_INFO,"Osmium","PLMod_Load restart UI fix2");
 if(!i||i->size<offsetof(PLModInfo,mod_root_path)+sizeof(i->mod_root_path)||!i->mod_root_path||!*i->mod_root_path){__android_log_print(ANDROID_LOG_ERROR,"Osmium","invalid PLModInfo");return false;}
 fallback=std::filesystem::path(i->mod_root_path)/"data";config_path=fallback/"osmium.properties";
 rotate(fallback);
 try{locate();}catch(...){__android_log_print(ANDROID_LOG_WARN,"Osmium","external media discovery failed");}
 journal("phase=load result=true revision=fix2");return true;
 }catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Load exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Enable(){
 std::lock_guard l(life);stop();
 try{
 journal("phase=enable revision=fix2");
 if(config_path.empty())return false;
 try{if(!load_config())journal("config unavailable; native defaults");}catch(...){journal("config exception; native defaults");}
 bool hooked=install();active=true;overlay_enable(hooked);worker=std::thread(loop);
 journal(hooked?"EGL active; result=true":"EGL unavailable; diagnostic-only result=true");return true;
 }catch(...){stop();__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Enable exception");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Disable(){std::lock_guard l(life);stop();journal("phase=disable");return true;}
extern "C" __attribute__((visibility("default"))) bool PLMod_Unload(){std::lock_guard l(life);stop();journal("phase=unload");return true;}
