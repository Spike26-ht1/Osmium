#include "ui_opt.h"
#include "ui_state_policy.h"
#include "native_phase.h"
#include "feature_evidence.h"
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <atomic>
#include <array>
#include <chrono>
#include <sstream>
#include <unistd.h>
namespace osmium::uiopt {
namespace {
using Rect=void(*)(GLint,GLint,GLsizei,GLsizei);
using Pair=void(*)(GLenum,GLenum);
using Quad=void(*)(GLenum,GLenum,GLenum,GLenum);
using Enum=void(*)(GLenum);
Rect origScissor=nullptr,origViewport=nullptr;
Pair origBlend=nullptr,origEquationSeparate=nullptr;
Quad origBlendSeparate=nullptr;
Enum origEquation=nullptr;
constexpr const char* names[]={"glScissor","glViewport","glBlendFunc","glBlendFuncSeparate","glBlendEquation","glBlendEquationSeparate"};
void* targets[6]{};
std::atomic<unsigned> installed{0},verified{0},quarantine{0};
std::atomic<int> maxDrawBuffers{0};
std::atomic<bool> ore{false},hud{false};
std::atomic<int> owner{0};
struct Counts{uint64_t calls=0,skips=0,audits=0,bad=0;};
struct Published{std::atomic<uint64_t> calls{0},skips{0},audits{0},bad{0};};
std::array<std::array<Published,4>,2> stats{};
std::atomic<uint64_t> frames[2][2]{},timeNs[2][2]{},framePublishes{0};
thread_local const int tid=gettid();
thread_local EGLContext context=EGL_NO_CONTEXT;
thread_local int scope=-1; // 0 frontend, 1 HUD-classified world (not exact HUD pass)
thread_local bool eligible=false,overlayBlocked=false,worldFrame=false;
thread_local osmium::phase::Scene nativeScene=osmium::phase::Scene::None;
thread_local unsigned sceneDepth=0;
std::atomic<unsigned> acceptedSceneMask{0};
thread_local bool frameEligible=false;
std::atomic<uint64_t> scopedCalls{0},scopedSkips{0};
thread_local uint64_t localScopedCalls=0,localScopedSkips=0;
thread_local StateEntry cache[4]{};
thread_local Counts local[4]{};
thread_local bool dirty=false;
using Clock=std::chrono::steady_clock;
thread_local Clock::time_point last{};
thread_local int lastScope=-1;
thread_local bool lastOn=false,lastOverlay=false;
bool enabled(int n){return n==0?ore.load(std::memory_order_relaxed):n==1?hud.load(std::memory_order_relaxed):false;}
void flush(){
    if(!dirty)return;
    if(scope>=0&&scope<2)for(unsigned i=0;i<4;++i){
        auto& p=stats[scope][i];auto& l=local[i];
        p.calls.fetch_add(l.calls,std::memory_order_relaxed);p.skips.fetch_add(l.skips,std::memory_order_relaxed);
        p.audits.fetch_add(l.audits,std::memory_order_relaxed);p.bad.fetch_add(l.bad,std::memory_order_relaxed);
    }
    scopedCalls.fetch_add(localScopedCalls,std::memory_order_relaxed);scopedSkips.fetch_add(localScopedSkips,std::memory_order_relaxed);localScopedCalls=localScopedSkips=0;
    for(auto& l:local)l={};dirty=false;framePublishes++;
}
void clear(){for(auto& e:cache)e.reset();}
Value actual(unsigned i){
    Value a{};
    if(i<2)glGetIntegerv(i?GL_VIEWPORT:GL_SCISSOR_BOX,a.data());
    else if(i==2){glGetIntegerv(GL_BLEND_SRC_RGB,&a[0]);glGetIntegerv(GL_BLEND_DST_RGB,&a[1]);glGetIntegerv(GL_BLEND_SRC_ALPHA,&a[2]);glGetIntegerv(GL_BLEND_DST_ALPHA,&a[3]);}
    else {glGetIntegerv(GL_BLEND_EQUATION_RGB,&a[0]);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&a[1]);}
    return a;
}
unsigned slotMask(unsigned i){return i<2?1u<<i:i==2?12u:48u;}
template<class F>void apply(unsigned i,Value v,bool valid,F forward){
    auto& e=cache[i];unsigned mask=slotMask(i);
    // When native scene contracts resolve, restrict reuse to that actual
    // callback. Fallback remains the previously validated screen scope.
    if(!eligible||!enabled(scope)){e.reset();forward();return;}
    const unsigned nativeMask=acceptedSceneMask.load(std::memory_order_relaxed);
    const bool scoped=nativeScene!=osmium::phase::Scene::None;
    const bool hasRoute=scope==1?(nativeMask&2u)!=0:(nativeMask&1u)!=0;
    if(hasRoute&&(!scoped||!osmium::phase::native_scope_allowed(nativeScene,worldFrame,ore.load(std::memory_order_relaxed),hud.load(std::memory_order_relaxed)))){e.reset();forward();return;}
    if(owner.load(std::memory_order_relaxed)!=tid||!valid||
       (verified.load(std::memory_order_relaxed)&mask)!=mask||(quarantine.load(std::memory_order_relaxed)&(1u<<i))||
       eglGetCurrentContext()!=context){e.reset();forward();return;}
    auto& l=local[i];dirty=true;++l.calls;if(scoped)++localScopedCalls;
    if(e.same(v)){
        if(e.audit()){
            ++l.audits;if(actual(i)!=v){++l.bad;quarantine.fetch_or(1u<<i,std::memory_order_relaxed);e.reset();forward();return;}
        }
        ++l.skips;if(scoped)++localScopedSkips;return;
    }
    forward();e.remember(v);
}
void scissor(GLint x,GLint y,GLsizei w,GLsizei h){if(origScissor)apply(0,{x,y,w,h},w>=0&&h>=0,[&]{origScissor(x,y,w,h);});}
void viewport(GLint x,GLint y,GLsizei w,GLsizei h){if(origViewport)apply(1,{x,y,w,h},w>=0&&h>=0,[&]{origViewport(x,y,w,h);});}
void blend(GLenum a,GLenum b){if(origBlend)apply(2,{int(a),int(b),int(a),int(b)},common_blend(a)&&common_blend(b),[&]{origBlend(a,b);});}
void blend_sep(GLenum a,GLenum b,GLenum c,GLenum d){if(origBlendSeparate)apply(2,{int(a),int(b),int(c),int(d)},common_blend(a)&&common_blend(b)&&common_blend(c)&&common_blend(d),[&]{origBlendSeparate(a,b,c,d);});}
void equation(GLenum a){if(origEquation)apply(3,{int(a),int(a),0,0},blend_equation(a),[&]{origEquation(a);});}
void equation_sep(GLenum a,GLenum b){if(origEquationSeparate)apply(3,{int(a),int(b),0,0},blend_equation(a)&&blend_equation(b),[&]{origEquationSeparate(a,b);});}
template<class F>bool hook(Hook h,void* lib,unsigned i,F f,F& orig){
    auto p=dlsym(lib,names[i]);if(!p)return false;
    for(unsigned j=0;j<i;++j)if(targets[j]==p)return false;
    if(h(p,reinterpret_cast<void*>(f),reinterpret_cast<void**>(&orig),200)!=0||!orig)return false;
    targets[i]=p;return true;
}
uint64_t sum(unsigned scope,unsigned field){
    uint64_t n=0;for(auto& x:stats[scope])n+=field==0?x.calls.load():field==1?x.skips.load():field==2?x.audits.load():x.bad.load();return n;
}
}
void install(Hook h){
    if(!h||installed)return;
    auto lib=dlopen("libGLESv2.so",RTLD_NOW|RTLD_NOLOAD);if(!lib)return;
    unsigned m=0;
    if(hook(h,lib,0,scissor,origScissor))m|=1;
    if(hook(h,lib,1,viewport,origViewport))m|=2;
    if(hook(h,lib,2,blend,origBlend))m|=4;
    if(hook(h,lib,3,blend_sep,origBlendSeparate))m|=8;
    if(hook(h,lib,4,equation,origEquation))m|=16;
    if(hook(h,lib,5,equation_sep,origEquationSeparate))m|=32;
    installed=m;dlclose(lib);
}
void frame(EGLContext ctx,bool candidate,bool world,bool overlay){
    flush();auto now=Clock::now();int mode=candidate?0:world?1:-1;bool on=enabled(mode);
    if(mode>=0&&lastScope==mode&&!lastOverlay&&!overlay&&ctx==context&&lastOn==on&&last!=Clock::time_point{}){
        auto n=std::chrono::duration_cast<std::chrono::nanoseconds>(now-last).count();
        if(n>0&&n<=1000000000){frames[mode][on].fetch_add(1,std::memory_order_relaxed);timeNs[mode][on].fetch_add(n,std::memory_order_relaxed);}
    }
    if(context!=ctx||owner.load()!=tid){unsigned m=0;for(unsigned i=0;i<6;++i)if((installed.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==targets[i])m|=1u<<i;// Non-indexed blend setters also affect indexed draw buffers. A single
        // glGetIntegerv is not proof of equality for all attachments.
        GLint maxBuffers=0;glGetIntegerv(GL_MAX_DRAW_BUFFERS,&maxBuffers);maxDrawBuffers=maxBuffers;
        if(maxBuffers!=1)m&=3u;verified=m;}
    owner=tid;context=ctx;scope=mode;worldFrame=world;overlayBlocked=overlay;nativeScene=osmium::phase::Scene::None;sceneDepth=0;frameEligible=mode>=0&&!overlay&&ctx!=EGL_NO_CONTEXT;eligible=frameEligible;lastScope=mode;lastOn=on;lastOverlay=overlay;last=now;clear();
}
void suspend_overlay(){eligible=false;frameEligible=false;overlayBlocked=true;clear();}
bool enter_scene(osmium::phase::Scene scene,EGLContext ctx){
    if(owner.load(std::memory_order_relaxed)!=tid||ctx==EGL_NO_CONTEXT||ctx!=context||overlayBlocked)return false;
    // Do not change the frame cohort. An actual OreUI callback may supply
    // positive menu evidence even if the preceding Preloader flags did not.
    if(scope<0&&!worldFrame&&scene==osmium::phase::Scene::Ore){flush();scope=0;}
    if(scope<0)return false;
    if(!worldFrame&&scene==osmium::phase::Scene::Ore)acceptedSceneMask.fetch_or(1u,std::memory_order_relaxed);
    if(worldFrame&&scene==osmium::phase::Scene::Json)acceptedSceneMask.fetch_or(2u,std::memory_order_relaxed);
    nativeScene=scene;++sceneDepth;clear();eligible=true;return true;
}
void leave_scene(osmium::phase::Scene previous){if(!sceneDepth)return;--sceneDepth;nativeScene=previous;clear();if(!sceneDepth){nativeScene=osmium::phase::Scene::None;eligible=frameEligible;}}
void set_enabled(bool v){ore=v;clear();}
void set_hud(bool v){hud=v;clear();}
bool available(){return installed.load()!=0;}
void disable(){ore=false;hud=false;owner=0;acceptedSceneMask=0;}
uint64_t hud_skips(){return sum(1,1);}
uint64_t hud_mismatches(){return sum(1,3);}
std::string diagnostics(){
    std::ostringstream o;o<<" oreui_candidate_cache="<<ore.load()<<" hud_state_cache="<<hud.load()<<" ui_state_hooks="<<installed.load()<<" ui_state_verified="<<verified.load()<<" ui_state_max_draw_buffers="<<maxDrawBuffers.load()<<" ui_state_quarantine="<<quarantine.load()<<" ui_state_frame_publishes="<<framePublishes.load()<<" ui_native_accepted_scene_mask="<<acceptedSceneMask.load()<<" ui_native_scope_calls="<<scopedCalls.load()<<" ui_native_scope_skips="<<scopedSkips.load();
    for(unsigned j=0;j<2;++j){const char* p=j?"hud_world":"oreui_candidate";o<<" "<<p<<"_calls="<<sum(j,0)<<" "<<p<<"_skips="<<sum(j,1)<<" "<<p<<"_audits="<<sum(j,2)<<" "<<p<<"_mismatch="<<sum(j,3);
        const char* slots[]={"scissor","viewport","blend_func","blend_equation"};
        for(unsigned i=0;i<4;++i){auto& x=stats[j][i];o<<" "<<p<<"_"<<slots[i]<<"_calls="<<x.calls.load()<<" "<<p<<"_"<<slots[i]<<"_skips="<<x.skips.load();}
        for(unsigned i=0;i<2;++i){auto n=frames[j][i].load(),t=timeNs[j][i].load();o<<" "<<(j?"hudworld":"frontend")<<i<<"_intervals="<<n<<" "<<(j?"hudworld":"frontend")<<i<<"_fps="<<(t?1e9*n/t:0);}
    }
    o<<" feature_better_oreui="<<osmium::evidence::state(true,available(),ore.load(),sum(0,0),sum(0,0),sum(0,1))
     <<" feature_hud_culling="<<osmium::evidence::state(true,available(),hud.load(),sum(1,0),sum(1,0),sum(1,1))
     <<" hud_scene_route="<<((acceptedSceneMask.load()&2u)?"native_json":"frame_fallback")<<" oreui_scene_route="<<((acceptedSceneMask.load()&1u)?"native_ore":"frame_fallback")<<" hud_exact_control=not_integrated";
    return o.str();
}
}
