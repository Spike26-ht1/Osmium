#include "ui_opt.h"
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
using Fn=void(*)(GLint,GLint,GLsizei,GLsizei);
Fn originals[2]{};
void* targets[2]{};
std::atomic<unsigned> installed{0},verified{0},quarantine{0};
std::atomic<bool> enabled{false};
std::atomic<int> owner{0};
std::atomic<uint64_t> calls{0},skips{0},audits{0},bad{0},frames[2]{},timeNs[2]{};
std::atomic<uint64_t> raw[2]{},requestedRaw[2]{},candidateRaw[2]{},candidateFrames{0},requestedCandidateFrames{0},overlayFrames{0},wrongOwner{0},wrongContext{0},unverified{0},invalid{0},notCandidate{0};
thread_local const int tid=gettid();
thread_local EGLContext context=EGL_NO_CONTEXT;
thread_local bool eligible=false;
struct Entry{bool known=false;std::array<GLint,4> args{};unsigned repeats=0;};
thread_local Entry cache[2]{};
using Clock=std::chrono::steady_clock;
thread_local Clock::time_point last{};
thread_local bool lastCandidate=false,lastOn=false;
void apply(unsigned i,GLint x,GLint y,GLsizei w,GLsizei h){
    auto f=originals[i];if(!f)return;
    auto forward=[&](){cache[i].known=false;f(x,y,w,h);};
    if(!owner.load(std::memory_order_relaxed)){forward();return;}
    raw[i].fetch_add(1,std::memory_order_relaxed);
    if(!enabled.load(std::memory_order_relaxed)){forward();return;}
    requestedRaw[i].fetch_add(1,std::memory_order_relaxed);
    if(owner.load(std::memory_order_relaxed)!=tid){wrongOwner.fetch_add(1,std::memory_order_relaxed);forward();return;}
    if(!eligible){notCandidate.fetch_add(1,std::memory_order_relaxed);forward();return;}
    candidateRaw[i].fetch_add(1,std::memory_order_relaxed);
    if(!(verified.load(std::memory_order_relaxed)&(1u<<i))||(quarantine.load(std::memory_order_relaxed)&(1u<<i))){unverified.fetch_add(1,std::memory_order_relaxed);forward();return;}
    if(w<0||h<0){invalid.fetch_add(1,std::memory_order_relaxed);forward();return;}
    if(eglGetCurrentContext()!=context){wrongContext.fetch_add(1,std::memory_order_relaxed);forward();return;}
    calls.fetch_add(1,std::memory_order_relaxed);
    std::array<GLint,4> v{x,y,w,h};auto& e=cache[i];
    if(e.known&&e.args==v){
        if((e.repeats++&63u)==0){std::array<GLint,4> actual{};glGetIntegerv(i?GL_VIEWPORT:GL_SCISSOR_BOX,actual.data());audits.fetch_add(1,std::memory_order_relaxed);
            if(actual!=v){bad.fetch_add(1,std::memory_order_relaxed);quarantine.fetch_or(1u<<i);e.known=false;f(x,y,w,h);return;}}
        skips.fetch_add(1,std::memory_order_relaxed);return;
    }
    f(x,y,w,h);e={true,v,0};
}
void scissor(GLint x,GLint y,GLsizei w,GLsizei h){apply(0,x,y,w,h);}
void viewport(GLint x,GLint y,GLsizei w,GLsizei h){apply(1,x,y,w,h);}
}
void install(Hook h){
    if(!h||installed)return;
    auto lib=dlopen("libGLESv2.so",RTLD_NOW|RTLD_NOLOAD);if(!lib)return;
    const char* names[]={"glScissor","glViewport"};Fn f[]={scissor,viewport};unsigned mask=0;
    for(unsigned i=0;i<2;++i){targets[i]=dlsym(lib,names[i]);if(targets[i]&&(i==0||targets[i]!=targets[0])&&h(targets[i],reinterpret_cast<void*>(f[i]),reinterpret_cast<void**>(&originals[i]),200)==0&&originals[i])mask|=1u<<i;}
    installed=mask;dlclose(lib);
}
void frame(EGLContext ctx,bool candidate,bool overlay){
    auto now=Clock::now();bool on=enabled.load();
    if(candidate){candidateFrames.fetch_add(1,std::memory_order_relaxed);if(overlay)overlayFrames.fetch_add(1,std::memory_order_relaxed);else if(on)requestedCandidateFrames.fetch_add(1,std::memory_order_relaxed);}
    if(lastCandidate&&candidate&&!overlay&&ctx==context&&lastOn==on&&last!=Clock::time_point{}){
        auto n=std::chrono::duration_cast<std::chrono::nanoseconds>(now-last).count();
        if(n>0&&n<=1000000000){frames[on].fetch_add(1,std::memory_order_relaxed);timeNs[on].fetch_add(n,std::memory_order_relaxed);}
    }
    if(context!=ctx||owner.load()!=tid){unsigned m=0;const char* names[]={"glScissor","glViewport"};for(unsigned i=0;i<2;++i)if((installed.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==targets[i])m|=1u<<i;verified=m;}
    owner=tid;context=ctx;eligible=candidate&&!overlay&&ctx!=EGL_NO_CONTEXT;lastCandidate=eligible;lastOn=on;last=now;cache[0]={};cache[1]={};
}
void suspend_overlay(){eligible=false;cache[0]={};cache[1]={};}
void set_enabled(bool v){enabled=v;cache[0]={};cache[1]={};}
bool available(){return installed.load()!=0;}
void disable(){enabled=false;owner=0;}
std::string diagnostics(){std::ostringstream o;o<<" oreui_candidate_cache="<<enabled.load()<<" oreui_hooks="<<installed.load()<<" oreui_verified="<<verified.load()<<" oreui_quarantine="<<quarantine.load()<<" oreui_candidate_calls="<<calls.load()<<" oreui_candidate_skips="<<skips.load()<<" oreui_candidate_audits="<<audits.load()<<" oreui_candidate_mismatch="<<bad.load();o<<" oreui_candidate_frames="<<candidateFrames.load()<<" oreui_requested_candidate_frames="<<requestedCandidateFrames.load()<<" oreui_candidate_overlay_frames="<<overlayFrames.load()<<" oreui_wrong_owner="<<wrongOwner.load()<<" oreui_wrong_context="<<wrongContext.load()<<" oreui_unverified="<<unverified.load()<<" oreui_invalid_args="<<invalid.load()<<" oreui_not_candidate="<<notCandidate.load()<<" oreui_scissor_raw="<<raw[0].load()<<" oreui_viewport_raw="<<raw[1].load()<<" oreui_scissor_requested="<<requestedRaw[0].load()<<" oreui_viewport_requested="<<requestedRaw[1].load()<<" oreui_scissor_candidate="<<candidateRaw[0].load()<<" oreui_viewport_candidate="<<candidateRaw[1].load()<<" feature_better_oreui="<<osmium::evidence::state(true,available(),enabled.load(),requestedRaw[0].load()+requestedRaw[1].load(),calls.load(),skips.load(),verified.load()!=0&&(quarantine.load()&verified.load())==verified.load())<<" oreui_exact_route=not_integrated";for(unsigned i=0;i<2;++i){auto n=frames[i].load(),t=timeNs[i].load();o<<" frontend"<<i<<"_intervals="<<n<<" frontend"<<i<<"_fps="<<(t?1e9*n/t:0);}return o.str();}
}
