#include "storage.h"
#include "live.h"
#include "terrain.h"
#include "native_phase.h"
#include "visibility_runtime.h"
#include "renderer_lab.h"
#include "render_capture.h"
#include "osmium/api.h"
#include "osmium/selftest.h"
#include <pl/legacy/LegacyMod.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <dlfcn.h>
#include <link.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>
#include <algorithm>
#include <cstddef>
#include <ctime>
namespace {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Swap=EGLBoolean(*)(EGLDisplay,EGLSurface);
using Damage=EGLBoolean(*)(EGLDisplay,EGLSurface,const EGLint*,EGLint);
using Hook=int(*)(void*,void*,void**,int);
std::atomic<bool> active{false};
std::atomic<uint64_t> calls{0},accepted{0},failures{0};
std::atomic<int> width{0},height{0};
std::mutex frameLock;
EGLContext selected=EGL_NO_CONTEXT;
EGLSurface selectedSurface=EGL_NO_SURFACE;
Clock::time_point lastFrame{};
long long selectedArea=0;
char glVersion[128]{},glRenderer[128]{};
Swap origSwap=nullptr; Damage origKhr=nullptr,origExt=nullptr;
thread_local bool nesting=false;
void* selfPin=nullptr;
void* preloader=nullptr;
bool installed=false;
std::string hookStatus="not attempted";
std::mutex lifeLock,journalLock,waitLock;
std::condition_variable wake;
std::thread worker;
JavaVM* vm=nullptr;
fs::path modRoot,fallback,external;
std::vector<std::string> journal;
bool externalInitialized=false;
bool fallbackInitialized=false;
size_t externalWritten=0,fallbackWritten=0;
uint64_t journalEpoch=0,externalEpoch=0,fallbackEpoch=0;
Clock::time_point sessionStart=Clock::now(),lastCpuWall{};
std::int64_t lastCpuNs=0;
std::string process_metrics(){
    std::ifstream f("/proc/self/status");std::string line;std::ostringstream o;
    while(std::getline(f,line)){
        for(auto key:{"VmRSS:","VmHWM:","VmSize:","Threads:"}){
            if(line.rfind(key,0)==0){std::istringstream in(line.substr(std::strlen(key)));uint64_t n=0;if(in>>n){std::string k(key);k.pop_back();o<<" "<<k<<(k=="Threads"?"":"_kib")<<"="<<n;}}
        }
    }
    timespec ts{};auto now=Clock::now();
    if(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&ts)==0){int64_t n=int64_t(ts.tv_sec)*1000000000LL+ts.tv_nsec;
        if(lastCpuWall!=Clock::time_point{}){double elapsed=std::chrono::duration<double,std::nano>(now-lastCpuWall).count();if(elapsed>0&&n>=lastCpuNs)o<<" process_cpu_pct_one_core="<<100.0*(n-lastCpuNs)/elapsed;}
        lastCpuWall=now;lastCpuNs=n;
    }return o.str();
}
void write_snapshot(const fs::path& root,bool& initialized,size_t& written,uint64_t& epoch){
    if(root.empty())return;
    std::error_code ec;
    auto logs=root/"logs";
    fs::create_directories(logs,ec);if(ec)return;
    auto latest=logs/"latest.log",prev=logs/"previous.log",tmp=logs/"latest.tmp";
    if(!initialized){
        if(fs::exists(latest,ec)&&!ec&&fs::file_size(latest,ec)>0&&!ec){
            fs::rename(latest,prev,ec);
            if(ec)return;
        }
        initialized=true;
    }
    if(epoch!=journalEpoch||written>journal.size()||written==0){
        std::ofstream f(tmp,std::ios::trunc);if(!f)return;
        for(const auto& line:journal)f<<line<<'\n';
        f.close();if(!f)return;fs::rename(tmp,latest,ec);if(ec)return;
    }else if(written<journal.size()){
        std::ofstream f(latest,std::ios::app);if(!f)return;
        for(size_t i=written;i<journal.size();++i)f<<journal[i]<<'\n';
        f.close();if(!f){written=0;return;}
    }
    written=journal.size();epoch=journalEpoch;
}
void report(std::string line){
    __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line.c_str());
    std::lock_guard l(journalLock);
    if(journal.size()>=400){journal.erase(journal.begin()+16,journal.begin()+116);++journalEpoch;}
    journal.push_back("t_ms="+std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-sessionStart).count())+" "+std::move(line));
    write_snapshot(fallback,fallbackInitialized,fallbackWritten,fallbackEpoch);
    if(external!=fallback)write_snapshot(external,externalInitialized,externalWritten,externalEpoch);
}
struct NativeInfo {std::string build;bool game=false;bool egl=false;bool gles=false;bool preloader=false;};
std::string build_id(const dl_phdr_info& i){
    for(int j=0;j<i.dlpi_phnum;++j){
        const auto& p=i.dlpi_phdr[j];
        if(p.p_type!=PT_NOTE||p.p_memsz>65536||p.p_memsz<12)continue;
        // Only read notes fully contained in a readable loaded segment.
        bool mapped=false;
        for(int k=0;k<i.dlpi_phnum;++k){
            const auto& q=i.dlpi_phdr[k];
            if(q.p_type==PT_LOAD&&(q.p_flags&PF_R)&&p.p_vaddr>=q.p_vaddr&&p.p_vaddr-q.p_vaddr<=q.p_memsz&&p.p_memsz<=q.p_memsz-(p.p_vaddr-q.p_vaddr)){mapped=true;break;}
        }
        if(!mapped)continue;
        auto* data=reinterpret_cast<const unsigned char*>(i.dlpi_addr+p.p_vaddr);
        size_t n=p.p_memsz,off=0;
        while(n-off>=12){
            uint32_t a,b,t;std::memcpy(&a,data+off,4);std::memcpy(&b,data+off+4,4);std::memcpy(&t,data+off+8,4);off+=12;
            if(a>n-off)break;
            size_t name=(size_t(a)+3)&~size_t(3);
            if(name>n-off)break;
            bool gnu=a==4&&std::memcmp(data+off,"GNU",4)==0;off+=name;
            if(b>n-off)break;
            if(gnu&&t==NT_GNU_BUILD_ID&&b>0&&b<=64){
                static constexpr char hex[]="0123456789abcdef";std::string out;
                for(size_t x=0;x<b;++x){out+=hex[data[off+x]>>4];out+=hex[data[off+x]&15];}
                return out;
            }
            size_t desc=(size_t(b)+3)&~size_t(3);if(desc>n-off)break;off+=desc;
        }
    }
    return {};
}
int inspect(dl_phdr_info* i,size_t,void* opaque){
    auto& m=*static_cast<NativeInfo*>(opaque);
    if(!i->dlpi_name)return 0;
    const char* slash=std::strrchr(i->dlpi_name,'/');
    const char* b=slash?slash+1:i->dlpi_name;
    if(!std::strcmp(b,"libminecraftpe.so")){m.game=true;m.build=build_id(*i);}
    if(!std::strcmp(b,"libEGL.so"))m.egl=true;
    if(!std::strcmp(b,"libGLESv2.so")||!std::strcmp(b,"libGLESv3.so"))m.gles=true;
    if(!std::strcmp(b,"libpreloader.so"))m.preloader=true;
    return 0;
}
void probe(EGLDisplay d,EGLSurface s){
    if(!active.load(std::memory_order_relaxed))return;
    calls.fetch_add(1,std::memory_order_relaxed);
    thread_local bool hwui=[](){char n[16]{};prctl(PR_GET_NAME,n,0,0,0);return std::strcmp(n,"RenderThread")==0;}();
    if(hwui)return;
    auto c=eglGetCurrentContext();
    if(c==EGL_NO_CONTEXT||eglGetCurrentSurface(EGL_DRAW)!=s)return;
    std::unique_lock l(frameLock,std::try_to_lock);if(!l)return;
    auto now=Clock::now();
    if(c!=selected||s!=selectedSurface){
        EGLint w=0,h=0;
        if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<320||h<240)return;
        long long area=static_cast<long long>(w)*h;
        if(lastFrame!=Clock::time_point{}&&now-lastFrame<std::chrono::seconds(2)&&area<=selectedArea)return;
        selected=c;selectedSurface=s;selectedArea=area;width=w;height=h;lastFrame={};
        auto copy=[](char* dst,const GLubyte* src){if(src){std::strncpy(dst,reinterpret_cast<const char*>(src),127);dst[127]=0;}else dst[0]=0;};
        copy(glVersion,glGetString(GL_VERSION));copy(glRenderer,glGetString(GL_RENDERER));
        osmium_reset_frames();
    }
    if(lastFrame!=Clock::time_point{}){
        double ms=std::chrono::duration<double,std::milli>(now-lastFrame).count();
        if(ms>0&&ms<=1000)osmium_record_frame(ms);else osmium_reset_frames();
    }
    lastFrame=now;accepted.fetch_add(1,std::memory_order_relaxed);
    osmium::live::frame(d,s,width.load(),height.load());
}
template<class F,class... A>EGLBoolean present(F fn,EGLDisplay d,EGLSurface s,A... args){
    if(!fn)return EGL_FALSE;
    if(nesting)return fn(d,s,args...);
    nesting=true;
    // Always forward original call once, even when diagnostics fail.
    try{probe(d,s);}catch(...){}
    auto result=fn(d,s,args...);
    if(active.load(std::memory_order_relaxed)&&result==EGL_FALSE)failures.fetch_add(1,std::memory_order_relaxed);
    nesting=false;return result;
}
EGLBoolean swap(EGLDisplay d,EGLSurface s){return present(origSwap,d,s);}
EGLBoolean khr(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(origKhr,d,s,r,n);}
EGLBoolean ext(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(origExt,d,s,r,n);}
template<class F>bool attach(Hook h,void* address,F detour,F& original){
    if(!address)return false;
    return h(address,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),200)==0&&original;
}
void install(){
    if(installed)return;
    // Runtime API verified in pinned Preloader LegacyHook.h. No guessed game offsets.
    auto hook=reinterpret_cast<Hook>(dlsym(RTLD_DEFAULT,"pl_hook"));
    if(!hook){preloader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);if(preloader)hook=reinterpret_cast<Hook>(dlsym(preloader,"pl_hook"));}
    if(!hook){hookStatus="pl_hook unavailable";return;}
    Dl_info info{};
    if(!dladdr(reinterpret_cast<void*>(&install),&info)||!info.dli_fname){hookStatus="self path unavailable";return;}
    if(!selfPin)selfPin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
    if(!selfPin){hookStatus="self lifetime pin failed";return;}
    auto lib=dlopen("libEGL.so",RTLD_NOW|RTLD_NOLOAD);
    if(!lib){hookStatus="EGL unavailable";return;}
    void* a=dlsym(lib,"eglSwapBuffers"),*b=dlsym(lib,"eglSwapBuffersWithDamageKHR"),*c=dlsym(lib,"eglSwapBuffersWithDamageEXT");
    bool x=attach(hook,a,&swap,origSwap);
    bool y=b!=a&&attach(hook,b,&khr,origKhr);
    bool z=c!=a&&c!=b&&attach(hook,c,&ext,origExt);
    installed=x||y||z;
    if(installed){osmium::live::install(hook);NativeInfo game;dl_iterate_phdr(inspect,&game);osmium::phase::install(hook,game.build);osmium::terrain::install(hook,game.build);}
    std::ostringstream s;s<<"eglSwapBuffers="<<x<<" damageKHR="<<y<<" damageEXT="<<z;
    hookStatus=s.str();dlclose(lib);
}
void locate(){
    if(!external.empty())return;
    auto p=osmium::android::media_root(vm,modRoot);
    if(!p.empty()){
        {std::lock_guard l(journalLock);external=std::move(p);}
        report("external_media="+external.string());
    }
}
void sample(){
    osmium::visibility::tick();
    osmium::rendercapture::tick();
    osmium::renderer::tick_lab();
    NativeInfo m;dl_iterate_phdr(inspect,&m);
    char ver[128]{},gpu[128]{};
    {std::lock_guard l(frameLock);std::memcpy(ver,glVersion,128);std::memcpy(gpu,glRenderer,128);}
    auto stats=osmium_frame_stats();
    std::ostringstream s;
    s<<"runtime minecraft="<<m.game<<" build_id="<<(m.build.empty()?"unavailable":m.build)
     <<" archived_elf_match="<<(m.build=="eb291b883dfdfaff70c4999c2eabd61885ae3e15")
     <<" tested_device_build_match="<<(m.build=="e96ddd68541814923c35460f8b99f27a66c51232")
     <<" preloader="<<m.preloader<<" egl="<<m.egl<<" gles="<<m.gles
     <<" present_calls="<<calls.load()<<" selected_frames="<<accepted.load()<<" swap_failures="<<failures.load()
     <<" surface="<<width.load()<<"x"<<height.load()<<" samples="<<stats.samples
     <<" mean_ms="<<stats.mean_ms<<" p99_ms="<<stats.p99_ms<<" max_ms="<<stats.max_ms
     <<" gl_version="<<ver<<" renderer="<<gpu<<osmium::live::diagnostics()<<osmium::renderer::lab_diagnostics()<<process_metrics();
    report(s.str());
}
void loop(){
    while(active.load()){
        try{locate();osmium::live::persist_settings();sample();}catch(...){__android_log_print(ANDROID_LOG_WARN,"Osmium","diagnostic sample failed");}
        std::unique_lock l(waitLock);wake.wait_for(l,std::chrono::seconds(3),[]{return !active.load();});
    }
}
void stop(){
    active=false;osmium::live::disable();wake.notify_all();
    if(worker.joinable())worker.join();
    osmium::live::persist_settings();
}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Load(JavaVM* v,const PLModInfo* i){
    __android_log_print(ANDROID_LOG_INFO,"Osmium","1.0 execution PLMod_Load entered");
    try{
        std::lock_guard l(lifeLock);stop();
        if(!i||i->size<offsetof(PLModInfo,mod_root_path)+sizeof(i->mod_root_path)||!i->mod_root_path)return false;
        vm=v;modRoot=i->mod_root_path;fallback=modRoot/"data";external.clear();
        {std::lock_guard j(journalLock);journal.clear();sessionStart=Clock::now();lastCpuWall={};lastCpuNs=0;fallbackInitialized=externalInitialized=false;fallbackWritten=externalWritten=0;journalEpoch=externalEpoch=fallbackEpoch=0;}
        report("version=1.0 phase=load abi=C lifecycle entry=osmium_mod.so");
        auto mask=osmium_selftest();report("selftest_mask="+std::to_string(mask));
        locate();return true; // diagnostics still work when a primitive fails.
    }catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Load failed");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Enable(){
    try{
        std::lock_guard l(lifeLock);stop();
        {std::lock_guard f(frameLock);selected=EGL_NO_CONTEXT;selectedSurface=EGL_NO_SURFACE;lastFrame={};selectedArea=0;glVersion[0]=glRenderer[0]=0;}
        calls=0;accepted=0;failures=0;width=0;height=0;osmium_reset_frames();
        report("phase=enable UI=pause_and_manual world_optimization=two_opt_in_groups log_schema=23");
        locate();osmium::live::configure_path(external.empty()?fallback:external);install();report("observer "+hookStatus);
        osmium::live::enable();active=true;worker=std::thread(loop);return true;
    }catch(...){stop();__android_log_print(ANDROID_LOG_ERROR,"Osmium","PLMod_Enable failed");return false;}
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Disable(){
    try{std::lock_guard l(lifeLock);stop();report("phase=disable");}catch(...){}return true;
}
extern "C" __attribute__((visibility("default"))) bool PLMod_Unload(){
    try{std::lock_guard l(lifeLock);stop();report("phase=unload");vm=nullptr;}catch(...){}return true;
}
