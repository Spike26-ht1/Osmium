#include "live.h"
#include "renderer_lab.h"
#include "render_capture.h"
#include "../renderer/live_terrain.h"
#include "audit_policy.h"
#include "performance_policy.h"
#include "benchmark_policy.h"
#include "draw_policy.h"
#include "terrain.h"
#include "native_phase.h"
#include "ui_opt.h"
#include "feature_evidence.h"
#include "osmium_font_data.h"
#include <unistd.h>
#include <fstream>
#include "osmium/api.h"
#include <pl/legacy/LegacyInput.h>
#include <GLES3/gl3.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <android/log.h>
#include <dlfcn.h>
#include <atomic>
#include <array>
#include <mutex>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>
#include <numeric>
#include <cstdint>
namespace osmium::live {
namespace {
using Clock=std::chrono::steady_clock;
long long ms(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
enum Screen{Unknown,MainCandidate,Pause,World,Other};
using Query=jboolean(*)(JNIEnv*,jclass);
Query hud=nullptr,pause=nullptr,menu=nullptr;
std::atomic<bool> running{false},opened{false},applied{false},appliedCaps{false},seenWorld{false},inputReady{false},manualOpen{false};
std::atomic<unsigned> quarantined{0};
std::atomic<bool> balanced{false},targeted{false},fullCatalog{false},singleDraw{false};
std::atomic<bool> routeVerified{false};
std::atomic<uint64_t> routedDraws{0},routeFrames{0};
thread_local uint64_t frameRoutedDraws=0;
thread_local bool insideRoutedDraw=false;
std::atomic<uint64_t> catalogSampleFrames{0},catalogEligibleFrames{0},catalogFramePublishes{0},stateFramePublishes{0};
std::atomic<uint64_t> drawFrameMax{0};
std::atomic<unsigned> requestedSlots{0};
std::atomic<bool> benchmarkRequested{false},benchmarkCancel{false},benchmarkRunning{false};
std::atomic<int> ownerTid{0};
std::atomic<unsigned> settingsGeneration{0};
std::filesystem::path settingsPath;
unsigned savedGeneration=0;
std::atomic<bool> settingsWriteFailed{false};
std::atomic<unsigned> screenFlags{0};
std::atomic<uint64_t> screenChanges{0},uiFrames{0},applyChanges{0};
std::atomic<int> screen{Unknown};
std::atomic<long long> drawnAt{0};
std::atomic<uint64_t> forwarded{0},skipped{0},mismatches{0},worldFrames{0};
std::atomic<unsigned> installedMask{0},verifiedMask{0};
std::atomic<EGLContext> chosen{EGL_NO_CONTEXT};
std::atomic<unsigned> revision{1};
struct Rect{float x=0,y=0,w=0,h=0;bool contains(float a,float b)const{return a>=x&&a<x+w&&b>=y&&b<y+h&&w>0&&h>0;}};
struct Touch{float x,y;int action;};
std::mutex touchLock;
std::vector<Touch> events;
Rect buttonRect;
int captured=-1;
bool downOnButton=false;
ImGuiContext* gui=nullptr;
EGLContext guiOwner=EGL_NO_CONTEXT;
bool backend=false,broken=false;
bool draft=false,draftCaps=false,draftBalanced=false,draftTargeted=false,draftFullCatalog=false,draftSingleDraw=false,draftLeaves=false;
bool draftOre=false,draftHud=false,draftCave=false,draftDebug=false,draftQuery=false,draftNativeCave=false;
std::atomic<bool> oreApplied{false},hudApplied{false},caveApplied{false},debugApplied{false},queryApplied{false};
std::atomic<int> fontKind{0};
std::atomic<uint64_t> debugDrawFrames{0},pauseButtonFrames{0},panelFrames{0},debugBlockedFrames{0},debugEmptyFrames{0};
std::array<std::atomic<uint64_t>,8> rawFlagFrames{};
std::atomic<unsigned> configMask{0};
std::vector<unsigned char> localFont;
int tab=1;
int lastScreen=Unknown;
bool callbacks=false;
void* runtime=nullptr;
struct Entry{bool known=false;unsigned value=0;unsigned hits=0;AuditCadence cadence{};};
struct Cache{EGLContext ctx=EGL_NO_CONTEXT;unsigned rev=0;std::array<Entry,9> e{};};
thread_local Cache cache;
thread_local bool ownDraw=false;
thread_local const int thisTid=gettid();
using DepthMask=void(*)(GLboolean);
using EnumFn=void(*)(GLenum);
DepthMask depthMaskOriginal=nullptr;
EnumFn depthFuncOriginal=nullptr,cullOriginal=nullptr,frontOriginal=nullptr,enableOriginal=nullptr,disableOriginal=nullptr;
std::array<void*,6> targets{};
constexpr std::array<const char*,6> names={"glDepthMask","glDepthFunc","glCullFace","glFrontFace","glEnable","glDisable"};
constexpr std::array<GLenum,5> caps={GL_DEPTH_TEST,GL_CULL_FACE,GL_STENCIL_TEST,GL_DITHER,GL_POLYGON_OFFSET_FILL};
constexpr std::array<const char*,9> slotNames={"depth_mask","depth_func","cull_face","front_face","depth_test","cull_enable","stencil_test","dither","polygon_offset"};
struct SlotStats{std::atomic<uint64_t> off{0},on{0},pass{0},skip{0},audit{0},bad{0};};
std::array<SlotStats,9> slotStats{};
struct LocalSlot{uint64_t off=0,on=0,pass=0,skip=0,audit=0,bad=0;};
thread_local std::array<LocalSlot,9> localSlots{};
thread_local bool stateDirty=false;
void flush_states(){
    if(!stateDirty)return;
    uint64_t pass=0,skip=0,bad=0;
    for(unsigned i=0;i<localSlots.size();++i){auto& a=localSlots[i];auto& b=slotStats[i];
        if(a.off)b.off.fetch_add(a.off,std::memory_order_relaxed);
        if(a.on)b.on.fetch_add(a.on,std::memory_order_relaxed);
        if(a.pass)b.pass.fetch_add(a.pass,std::memory_order_relaxed);
        if(a.skip)b.skip.fetch_add(a.skip,std::memory_order_relaxed);
        if(a.audit)b.audit.fetch_add(a.audit,std::memory_order_relaxed);
        if(a.bad)b.bad.fetch_add(a.bad,std::memory_order_relaxed);
        pass+=a.pass;skip+=a.skip;bad+=a.bad;a={};
    }
    if(pass)forwarded.fetch_add(pass,std::memory_order_relaxed);
    if(skip)skipped.fetch_add(skip,std::memory_order_relaxed);
    if(bad)mismatches.fetch_add(bad,std::memory_order_relaxed);
    stateDirty=false;stateFramePublishes.fetch_add(1,std::memory_order_relaxed);
}
unsigned requested_mask(){return requestedSlots.load(std::memory_order_relaxed);}
void update_mask(){requestedSlots.store(selected_mask(applied.load(),appliedCaps.load(),targeted.load()),std::memory_order_relaxed);}
constexpr std::array<GLenum,4> queries={GL_DEPTH_WRITEMASK,GL_DEPTH_FUNC,GL_CULL_FACE_MODE,GL_FRONT_FACE};
void reset_cache(){cache=Cache{};}
bool valid(unsigned i,unsigned v){
    if(i>=4||i==0)return v==GL_FALSE||v==GL_TRUE;
    if(i==1)return v>=GL_NEVER&&v<=GL_ALWAYS;
    if(i==2)return v==GL_FRONT||v==GL_BACK||v==GL_FRONT_AND_BACK;
    return v==GL_CW||v==GL_CCW;
}
// Only the selected presentation thread and current context are eligible.
// Other threads, invalid enums, UI and unverified entry points always forward.
EGLContext world_context_id(){
    if(ownDraw||!running.load(std::memory_order_relaxed)||screen.load(std::memory_order_relaxed)!=World||ownerTid.load(std::memory_order_relaxed)!=thisTid)return EGL_NO_CONTEXT;
    auto ctx=eglGetCurrentContext();
    return ctx==chosen.load(std::memory_order_relaxed)?ctx:EGL_NO_CONTEXT;
}
bool world_context(){return world_context_id()!=EGL_NO_CONTEXT;}
template<class F>void state_value(unsigned i,unsigned v,F invoke){
    // The OFF path performs no EGL query or counter update. The state cache
    // never decides to skip a call unless both context and slot are verified.
    unsigned requested=requested_mask();
    if(!(requested&(1u<<i))){invoke();return;}
    if(!valid(i,v)){cache.e[i].known=false;invoke();return;}
    auto ctx=world_context_id();
    if(ctx==EGL_NO_CONTEXT){cache.e[i].known=false;invoke();return;}
    auto& stat=localSlots[i];stateDirty=true;++stat.on;
    if(!(verifiedMask.load(std::memory_order_relaxed)&(1u<<i))||(quarantined.load(std::memory_order_relaxed)&(1u<<i))){
        ++stat.pass;cache.e[i].known=false;invoke();return;
    }
    auto r=revision.load(std::memory_order_relaxed);
    if(cache.ctx!=ctx||cache.rev!=r){reset_cache();cache.ctx=ctx;cache.rev=r;}
    auto& e=cache.e[i];
    if(e.known&&e.value==v){
        if(e.cadence.duplicate(balanced.load(std::memory_order_relaxed))){
            ++stat.audit;
            GLint actual=-1;
            if(i<4)glGetIntegerv(queries[i],&actual);
            else actual=glIsEnabled(caps[i-4])==GL_TRUE?1:0;
            if(actual!=static_cast<GLint>(v)){
                ++stat.bad;quarantined.fetch_or(1u<<i,std::memory_order_relaxed);e.known=false;
                ++stat.pass;invoke();return;
            }
        }
        ++stat.skip;return;
    }
    invoke();++stat.pass;e.known=true;e.value=v;e.cadence.changed();
}
void depth_mask(GLboolean v){if(depthMaskOriginal)state_value(0,v,[&]{depthMaskOriginal(v);});}
void depth_func(GLenum v){if(depthFuncOriginal)state_value(1,v,[&]{depthFuncOriginal(v);});}
void cull_face(GLenum v){if(cullOriginal)state_value(2,v,[&]{cullOriginal(v);});}
void front_face(GLenum v){if(frontOriginal)state_value(3,v,[&]{frontOriginal(v);});}
void cap_call(EnumFn original,GLenum cap,bool on){
    if(!original)return;
    auto it=std::find(caps.begin(),caps.end(),cap);
    if(it==caps.end()){original(cap);return;}
    state_value(4+static_cast<unsigned>(it-caps.begin()),on?1u:0u,[&]{original(cap);});
}
void enable_cap(GLenum cap){cap_call(enableOriginal,cap,true);}
void disable_cap(GLenum cap){cap_call(disableOriginal,cap,false);}
template<class F>bool hook_state(Hook h,void* address,F detour,F& original){
    return address&&h(address,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),200)==0&&original;
}
// Passive workload catalogue: only intercepted calls on the selected world
// rendering context. Counts are submitted arguments, not GPU execution or
// terrain/actor identification. Never suppress draws or uploads.
using DrawA=void(*)(GLenum,GLint,GLsizei);
using DrawE=void(*)(GLenum,GLsizei,GLenum,const void*);
using BufferD=void(*)(GLenum,GLsizeiptr,const void*,GLenum);
using BufferS=void(*)(GLenum,GLintptr,GLsizeiptr,const void*);
DrawA origDrawA=nullptr;DrawE origDrawE=nullptr;BufferD origBufferD=nullptr;BufferS origBufferS=nullptr;
std::atomic<unsigned> catalogMask{0},procMatchMask{0};
std::array<void*,12> catalogTargets{};
constexpr std::array<const char*,12> catalogNames={"glDrawArrays","glDrawElements","glBufferData","glBufferSubData","glDrawArraysInstanced","glDrawElementsInstanced","glDrawRangeElements","glDrawArraysIndirect","glDrawElementsIndirect","glDrawElementsBaseVertex","glDrawElementsInstancedBaseVertex","glDrawRangeElementsBaseVertex"};
std::array<std::atomic<uint64_t>,12> observedAll{},observedWorld{};
struct Workload {
    std::array<uint64_t,12> calls{};
    std::array<uint64_t,4> instancedIndexBins{};
    uint64_t instancedSingle=0,instancedMulti=0;
    uint64_t drawA=0,drawE=0,vertices=0,indices=0,bufferD=0,bufferS=0,allocated=0,uploaded=0,nullData=0,indirectCalls=0,instances=0,arrayBufferBytes=0,elementBufferBytes=0,otherBufferBytes=0,orphanCalls=0;
};
thread_local Workload workload{};
thread_local bool sampleCatalog=false;
thread_local EGLContext sampleContext=EGL_NO_CONTEXT;
thread_local unsigned sampleCohort=0;
thread_local uint64_t sampleSequence=0;
std::array<std::atomic<uint64_t>,64> cohortDrawCalls{},cohortBufferBytes{},cohortSamples{},cohortRouted{};
thread_local unsigned routedCohort=0;
std::array<std::atomic<uint64_t>,4> instancedIndexBins{};
std::atomic<uint64_t> instancedSingle{0},instancedMulti{0};
thread_local bool catalogNested=false;
struct CatalogScope{bool outer;explicit CatalogScope(bool sample):outer(sample&&!catalogNested){if(outer)catalogNested=true;}~CatalogScope(){if(outer)catalogNested=false;}};
std::atomic<uint64_t> indirectCalls{0},instances{0},arrayBufferBytes{0},elementBufferBytes{0},otherBufferBytes{0},orphanCalls{0};
bool catalog_count(unsigned i){
    if(!sampleCatalog||ownerTid.load(std::memory_order_relaxed)!=thisTid||ownDraw||!running.load(std::memory_order_relaxed))return false;
    if(eglGetCurrentContext()!=sampleContext)return false;
    ++workload.calls[i];return true;
}
std::atomic<uint64_t> drawA{0},drawE{0},vertices{0},indices{0},bufferD{0},bufferS{0},allocated{0},uploaded{0},nullData{0};
void draw_arrays(GLenum mode,GLint first,GLsizei n){
    CatalogScope scope(sampleCatalog);if(scope.outer&&catalog_count(0)){(workload.drawA+=(1));if(n>0)(workload.vertices+=(n));}
    if(origDrawA)origDrawA(mode,first,n);
}
void draw_elements(GLenum mode,GLsizei n,GLenum type,const void* ptr){
    CatalogScope scope(sampleCatalog);if(scope.outer&&catalog_count(1)){(workload.drawE+=(1));if(n>0)(workload.indices+=(n));}
    if(!ownDraw&&ownerTid.load(std::memory_order_relaxed)==thisTid)osmium::rendercapture::draw(1,mode,n,type,ptr,1);
    if(osmium::renderer::live::enabled()&&(scope.outer||!catalogNested)&&!ownDraw&&ownerTid.load(std::memory_order_relaxed)==thisTid&&(procMatchMask.load(std::memory_order_relaxed)&2u)&&osmium::phase::scene()==osmium::phase::Scene::None&&osmium::renderer::live::replace(origDrawE,mode,n,type,ptr))return;
    if(origDrawE)origDrawE(mode,n,type,ptr);
}
void buffer_data(GLenum target,GLsizeiptr n,const void* data,GLenum usage){
    CatalogScope scope(sampleCatalog);if(scope.outer&&catalog_count(2)){(workload.bufferD+=(1));if(n>0){auto bytes=static_cast<uint64_t>(n);(workload.allocated+=(bytes));(target==GL_ARRAY_BUFFER?workload.arrayBufferBytes:target==GL_ELEMENT_ARRAY_BUFFER?workload.elementBufferBytes:workload.otherBufferBytes)+=bytes;if(data)(workload.uploaded+=(bytes));else{(workload.nullData+=(bytes));(workload.orphanCalls+=(1));}}}
    if(origBufferD)origBufferD(target,n,data,usage);
}
void buffer_sub(GLenum target,GLintptr off,GLsizeiptr n,const void* data){
    CatalogScope scope(sampleCatalog);if(scope.outer&&catalog_count(3)){(workload.bufferS+=(1));if(n>0&&data)(workload.uploaded+=(static_cast<uint64_t>(n)));}
    if(origBufferS)origBufferS(target,off,n,data);
}
using DrawAI=void(*)(GLenum,GLint,GLsizei,GLsizei);
using DrawEI=void(*)(GLenum,GLsizei,GLenum,const void*,GLsizei);
using DrawRange=void(*)(GLenum,GLuint,GLuint,GLsizei,GLenum,const void*);
using DrawIndirectA=void(*)(GLenum,const void*);
using DrawIndirectE=void(*)(GLenum,GLenum,const void*);
using DrawBase=void(*)(GLenum,GLsizei,GLenum,const void*,GLint);
using DrawBaseI=void(*)(GLenum,GLsizei,GLenum,const void*,GLsizei,GLint);
using DrawBaseRange=void(*)(GLenum,GLuint,GLuint,GLsizei,GLenum,const void*,GLint);
DrawAI origAI=nullptr;DrawEI origEI=nullptr;DrawRange origRange=nullptr;
DrawIndirectA origIA=nullptr;DrawIndirectE origIE=nullptr;DrawBase origBase=nullptr;DrawBaseI origBaseI=nullptr;DrawBaseRange origBaseRange=nullptr;
void count_elements(unsigned i,GLsizei n,GLsizei inst,bool indexed){
    if(catalog_count(i)&&n>0&&inst>0){
        (indexed?workload.indices:workload.vertices)+=uint64_t(n)*uint64_t(inst);
        if(i==4||i==5||i==10){workload.instances+=inst;if(indexed){++workload.instancedIndexBins[index_bin(static_cast<unsigned>(n))];if(inst==1)++workload.instancedSingle;else ++workload.instancedMulti;}}
    }
}
void draw_ai(GLenum m,GLint f,GLsizei n,GLsizei i){CatalogScope s(sampleCatalog);if(s.outer)count_elements(4,n,i,false);if(origAI)origAI(m,f,n,i);}
void live_draw_one_instance(GLenum m,GLsizei n,GLenum t,const void* p){origEI(m,n,t,p,1);}
void draw_ei(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i){
    if(!origEI)return;
    // Do not re-route a nested dispatch from the alternate entry point.
    if(insideRoutedDraw){origEI(m,n,t,p,i);return;}
    CatalogScope scope(sampleCatalog);if(scope.outer)count_elements(5,n,i,true);
    if(!ownDraw&&ownerTid.load(std::memory_order_relaxed)==thisTid)osmium::rendercapture::draw(5,m,n,t,p,i);
    if(i==1&&osmium::renderer::live::enabled()&&(scope.outer||!catalogNested)&&!ownDraw&&ownerTid.load(std::memory_order_relaxed)==thisTid&&(procMatchMask.load(std::memory_order_relaxed)&(1u<<5))&&osmium::phase::scene()==osmium::phase::Scene::None&&osmium::renderer::live::replace(&live_draw_one_instance,m,n,t,p))return;
    if(singleDraw.load(std::memory_order_relaxed)&&routeVerified.load(std::memory_order_relaxed)&&
       eligible_single_draw(m,n,t,i)&&origDrawE&&world_context()){
        struct RoutingGuard{RoutingGuard(){insideRoutedDraw=true;}~RoutingGuard(){insideRoutedDraw=false;}} guard;
        // Both calls have the same valid-draw semantics for one instance.
        // Forward exactly once; preserve index pointer, count, type and order.
        ++frameRoutedDraws;origDrawE(m,n,t,p);return;
    }
    origEI(m,n,t,p,i);
}
void draw_range(GLenum m,GLuint a,GLuint b,GLsizei n,GLenum t,const void* p){CatalogScope s(sampleCatalog);if(s.outer)count_elements(6,n,1,true);if(!ownDraw&&ownerTid.load(std::memory_order_relaxed)==thisTid)osmium::rendercapture::draw(6,m,n,t,p,1);if(origRange)origRange(m,a,b,n,t,p);}
void draw_ia(GLenum m,const void* p){CatalogScope s(sampleCatalog);if(s.outer&&catalog_count(7))(workload.indirectCalls+=(1));if(origIA)origIA(m,p);}
void draw_ie(GLenum m,GLenum t,const void* p){CatalogScope s(sampleCatalog);if(s.outer&&catalog_count(8))(workload.indirectCalls+=(1));if(origIE)origIE(m,t,p);}
void draw_base(GLenum m,GLsizei n,GLenum t,const void* p,GLint b){CatalogScope s(sampleCatalog);if(s.outer)count_elements(9,n,1,true);if(origBase)origBase(m,n,t,p,b);}
void draw_base_i(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i,GLint b){CatalogScope s(sampleCatalog);if(s.outer)count_elements(10,n,i,true);if(origBaseI)origBaseI(m,n,t,p,i,b);}
void draw_base_range(GLenum m,GLuint a,GLuint b,GLsizei n,GLenum t,const void* p,GLint v){CatalogScope s(sampleCatalog);if(s.outer)count_elements(11,n,1,true);if(origBaseRange)origBaseRange(m,a,b,n,t,p,v);}
template<class F>bool catalog_hook(Hook h,void* lib,void* lib3,unsigned i,F detour,F& original){
    auto p=dlsym(lib,catalogNames[i]);if(!p&&lib3)p=dlsym(lib3,catalogNames[i]);
    if(!p)return false;
    for(auto t:targets)if(t==p)return false;
    for(unsigned j=0;j<i;++j)if(catalogTargets[j]==p)return false;
    if(!hook_state(h,p,detour,original))return false;
    catalogTargets[i]=p;return true;
}
void install_catalog(Hook h,void* lib){
    auto lib3=dlopen("libGLESv3.so",RTLD_NOW|RTLD_NOLOAD);
    unsigned m=0;
    if(catalog_hook(h,lib,lib3,0,&draw_arrays,origDrawA))m|=1u<<0;
    if(catalog_hook(h,lib,lib3,1,&draw_elements,origDrawE))m|=1u<<1;
    if(catalog_hook(h,lib,lib3,2,&buffer_data,origBufferD))m|=1u<<2;
    if(catalog_hook(h,lib,lib3,3,&buffer_sub,origBufferS))m|=1u<<3;
    if(catalog_hook(h,lib,lib3,4,&draw_ai,origAI))m|=1u<<4;
    if(catalog_hook(h,lib,lib3,5,&draw_ei,origEI))m|=1u<<5;
    if(catalog_hook(h,lib,lib3,6,&draw_range,origRange))m|=1u<<6;
    if(catalog_hook(h,lib,lib3,7,&draw_ia,origIA))m|=1u<<7;
    if(catalog_hook(h,lib,lib3,8,&draw_ie,origIE))m|=1u<<8;
    if(catalog_hook(h,lib,lib3,9,&draw_base,origBase))m|=1u<<9;
    if(catalog_hook(h,lib,lib3,10,&draw_base_i,origBaseI))m|=1u<<10;
    if(catalog_hook(h,lib,lib3,11,&draw_base_range,origBaseRange))m|=1u<<11;
    catalogMask=m;if(lib3)dlclose(lib3);
}
void verify_catalog(){
    unsigned mask=0;
    for(unsigned i=0;i<catalogTargets.size();++i)if(catalogTargets[i]&&reinterpret_cast<void*>(eglGetProcAddress(catalogNames[i]))==catalogTargets[i])mask|=1u<<i;
    procMatchMask=mask;
    // Both direct symbols must be independently hooked and match EGL lookup.
    routeVerified=(mask&((1u<<1)|(1u<<5)))==((1u<<1)|(1u<<5))&&origDrawE&&origEI&&catalogTargets[1]!=catalogTargets[5];
}
void finish_catalog(EGLContext ctx){
    if(!sampleCatalog)return;
    sampleCatalog=false;
    if(sampleContext!=ctx){workload={};return;}
    uint64_t draws=0;
    for(unsigned i=0;i<workload.calls.size();++i){
        auto n=workload.calls[i];if(n){observedWorld[i].fetch_add(n,std::memory_order_relaxed);if(i!=2&&i!=3)draws+=n;}
    }
    if(workload.drawA)drawA.fetch_add(workload.drawA,std::memory_order_relaxed);
    if(workload.drawE)drawE.fetch_add(workload.drawE,std::memory_order_relaxed);
    if(workload.vertices)vertices.fetch_add(workload.vertices,std::memory_order_relaxed);
    if(workload.indices)indices.fetch_add(workload.indices,std::memory_order_relaxed);
    if(workload.bufferD)bufferD.fetch_add(workload.bufferD,std::memory_order_relaxed);
    if(workload.bufferS)bufferS.fetch_add(workload.bufferS,std::memory_order_relaxed);
    if(workload.allocated)allocated.fetch_add(workload.allocated,std::memory_order_relaxed);
    if(workload.uploaded)uploaded.fetch_add(workload.uploaded,std::memory_order_relaxed);
    if(workload.nullData)nullData.fetch_add(workload.nullData,std::memory_order_relaxed);
    if(workload.indirectCalls)indirectCalls.fetch_add(workload.indirectCalls,std::memory_order_relaxed);
    if(workload.instances)instances.fetch_add(workload.instances,std::memory_order_relaxed);
    if(workload.arrayBufferBytes)arrayBufferBytes.fetch_add(workload.arrayBufferBytes,std::memory_order_relaxed);
    if(workload.elementBufferBytes)elementBufferBytes.fetch_add(workload.elementBufferBytes,std::memory_order_relaxed);
    if(workload.otherBufferBytes)otherBufferBytes.fetch_add(workload.otherBufferBytes,std::memory_order_relaxed);
    if(workload.orphanCalls)orphanCalls.fetch_add(workload.orphanCalls,std::memory_order_relaxed);
    for(unsigned i=0;i<4;++i)if(workload.instancedIndexBins[i])instancedIndexBins[i].fetch_add(workload.instancedIndexBins[i],std::memory_order_relaxed);
    if(workload.instancedSingle)instancedSingle.fetch_add(workload.instancedSingle,std::memory_order_relaxed);
    if(workload.instancedMulti)instancedMulti.fetch_add(workload.instancedMulti,std::memory_order_relaxed);
    cohortDrawCalls[sampleCohort].fetch_add(draws,std::memory_order_relaxed);
    cohortBufferBytes[sampleCohort].fetch_add(workload.allocated,std::memory_order_relaxed);
    cohortSamples[sampleCohort].fetch_add(1,std::memory_order_relaxed);
    auto max=drawFrameMax.load(std::memory_order_relaxed);if(draws>max)drawFrameMax.store(draws,std::memory_order_relaxed);
    catalogSampleFrames.fetch_add(1,std::memory_order_relaxed);catalogFramePublishes.fetch_add(1,std::memory_order_relaxed);
    workload={};
}
void begin_catalog(int mode,EGLContext ctx,unsigned cohort){
    sampleCatalog=false;workload={};
    if(mode!=World||!fullCatalog.load(std::memory_order_relaxed))return;
    catalogEligibleFrames.fetch_add(1,std::memory_order_relaxed);
    sampleCatalog=true;
    sampleContext=ctx;sampleCohort=cohort;
}
void publish_routed(){
    if(frameRoutedDraws){routedDraws.fetch_add(frameRoutedDraws,std::memory_order_relaxed);cohortRouted[routedCohort].fetch_add(frameRoutedDraws,std::memory_order_relaxed);routeFrames.fetch_add(1,std::memory_order_relaxed);frameRoutedDraws=0;}
}
std::string catalog_report(){
    std::ostringstream o;o<<" catalog_sample_frames="<<catalogSampleFrames.load()<<" catalog_eligible_frames="<<catalogEligibleFrames.load()<<" catalog_frame_publishes="<<catalogFramePublishes.load()<<" sampled_draw_frame_max="<<drawFrameMax.load()<<" catalog_hooks="<<catalogMask.load()<<" catalog_proc_match="<<procMatchMask.load()<<" draw_arrays="<<drawA.load()<<" draw_elements="<<drawE.load()<<" submitted_vertices="<<vertices.load()<<" submitted_indices="<<indices.load()<<" submitted_instances="<<instances.load()<<" indirect_calls="<<indirectCalls.load()<<" buffer_data="<<bufferD.load()<<" buffer_sub_data="<<bufferS.load()<<" buffer_requested_bytes="<<allocated.load()<<" buffer_upload_argument_bytes="<<uploaded.load()<<" buffer_null_data_bytes="<<nullData.load()<<" buffer_null_data_calls="<<orphanCalls.load()<<" buffer_array_requested_bytes="<<arrayBufferBytes.load()<<" buffer_element_requested_bytes="<<elementBufferBytes.load()<<" buffer_other_requested_bytes="<<otherBufferBytes.load();
    for(unsigned i=0;i<catalogNames.size();++i)o<<" "<<catalogNames[i]<<"_sampled_world="<<observedWorld[i].load();
    o<<" singleton_route_verified="<<routeVerified.load()<<" singleton_routed_draws="<<routedDraws.load()<<" singleton_route_frames="<<routeFrames.load();
    for(unsigned i=0;i<cohortRouted.size();++i){auto v=cohortRouted[i].load();if(v)o<<" cohort"<<i<<"_routed_draws="<<v;}
    o<<" sampled_instanced_one="<<instancedSingle.load()<<" sampled_instanced_many="<<instancedMulti.load();
    for(unsigned i=0;i<4;++i)o<<" sampled_index_bin"<<i<<"="<<instancedIndexBins[i].load();
    for(unsigned i=0;i<cohortSamples.size();++i){auto n=cohortSamples[i].load();if(n)o<<" cohort"<<i<<"_workload_samples="<<n<<" cohort"<<i<<"_sampled_draws="<<cohortDrawCalls[i].load()<<" cohort"<<i<<"_sampled_buffer_requested_bytes="<<cohortBufferBytes[i].load();}
    return o.str();
}
// Disjoint timing cohorts: OFF, four setters, five capabilities, both.
// Adjacent frames must be in the same world/context/configuration cohort.
struct Timing {
    uint64_t n=0,slow33=0,slow50=0,slow100=0,gap=0;
    double sum=0,maximum=0;
    std::array<double,240> recent{};
    size_t next=0,count=0;
    void add(double v){
        if(v>1000){gap++;return;}
        if(v<=0||!std::isfinite(v))return;
        n++;sum+=v;maximum=std::max(maximum,v);
        slow33+=v>33.333;slow50+=v>50;slow100+=v>100;
        recent[next]=v;next=(next+1)%recent.size();count=std::min(count+1,recent.size());
    }
};
std::mutex metricsLock;
std::array<Timing,64> timings{};
std::array<uint64_t,5> screenFrames{};
struct ValidationSegment {unsigned generation=0,legacy=0,features=0;Timing world{},frontend{};};
std::array<ValidationSegment,16> segments{};
unsigned segmentNext=0,segmentCount=0;
unsigned prevGeneration=0,prevFeatures=0,prevFlags=0;
Clock::time_point previousFrame{};
int previousMode=Unknown;unsigned previousSetting=0;
EGLContext previousContext=EGL_NO_CONTEXT;
EGLSurface previousSurface=EGL_NO_SURFACE;
void reset_metrics(){
    std::lock_guard l(metricsLock);timings={};screenFrames={};previousFrame={};previousMode=Unknown;previousSetting=0;previousContext=EGL_NO_CONTEXT;previousSurface=EGL_NO_SURFACE;segments={};segmentNext=segmentCount=0;prevGeneration=prevFeatures=prevFlags=0;
}
void record_world(int mode,unsigned setting){
    auto now=Clock::now();auto ctx=eglGetCurrentContext();auto surface=eglGetCurrentSurface(EGL_DRAW);
    std::lock_guard l(metricsLock);
    if(mode>=0&&mode<5)screenFrames[mode]++;
    unsigned gen=settingsGeneration.load(),features=(osmium::phase::native_cave_requested()?64u:0u)|osmium::evidence::feature_mask(osmium::phase::native_leaves_requested(),queryApplied.load(),caveApplied.load(),hudApplied.load(),oreApplied.load(),debugApplied.load()),flags=screenFlags.load()&7u;
    configMask=features;rawFlagFrames[flags].fetch_add(1,std::memory_order_relaxed);
    unsigned at=(segmentNext+segments.size()-1)%segments.size();
    if(!segmentCount||segments[at].generation!=gen||segments[at].legacy!=setting||segments[at].features!=features){
        at=segmentNext;segments[at]={};segments[at].generation=gen;segments[at].legacy=setting;segments[at].features=features;
        segmentNext=(segmentNext+1)%segments.size();segmentCount=std::min<unsigned>(segmentCount+1,segments.size());
    }
    if(setting==previousSetting&&gen==prevGeneration&&features==prevFeatures&&ctx==previousContext&&surface==previousSurface&&previousFrame!=Clock::time_point{}){
        double dt=std::chrono::duration<double,std::milli>(now-previousFrame).count();
        if(mode==World&&previousMode==World){timings[setting].add(dt);segments[at].world.add(dt);}
        if(flags==4u&&prevFlags==4u&&!opened.load()&&!manualOpen.load())segments[at].frontend.add(dt);
    }
    prevGeneration=gen;prevFeatures=features;prevFlags=flags;
    previousFrame=now;previousMode=mode;previousSetting=setting;previousContext=ctx;previousSurface=surface;
}
std::string metric_report(){
    std::array<Timing,64> local;std::array<uint64_t,5> screens;
    {std::lock_guard l(metricsLock);local=timings;screens=screenFrames;}
    std::ostringstream o;
    for(size_t i=0;i<screens.size();++i)o<<" screen_"<<i<<"_frames="<<screens[i];
    for(size_t i=0;i<local.size();++i){
        auto& t=local[i];if(!t.n&&!t.gap&&i!=0)continue;auto pre=" cohort"+std::to_string(i)+"_";
        std::sort(t.recent.begin(),t.recent.begin()+t.count);
        double p99=t.count?t.recent[(99*t.count+99)/100-1]:0;
        o<<pre<<"n="<<t.n<<pre<<"mean_ms="<<(t.n?t.sum/t.n:0)<<pre<<"fps="<<(t.sum>0?1000*t.n/t.sum:0)<<pre<<"recent_p99_ms="<<p99<<pre<<"max_ms="<<t.maximum<<pre<<"slow33="<<t.slow33<<pre<<"slow50="<<t.slow50<<pre<<"slow100="<<t.slow100<<pre<<"gaps_over_1000ms="<<t.gap;
    }
    return o.str();
}
void* sym(const char* n){
    auto p=dlsym(RTLD_DEFAULT,n);
    return p?p:(runtime?dlsym(runtime,n):nullptr);
}
int get_screen(){
    // These exact JNI exports in the inspected Preloader revision only read
    // atomics; neither argument is used by their implementation.
    if(!hud||!pause||!menu)return Unknown;
    const bool h=hud(nullptr,nullptr),p=pause(nullptr,nullptr),m=menu(nullptr,nullptr);
    screenFlags=(h?1u:0u)|(p?2u:0u)|(m?4u:0u);
    if(h)seenWorld=true;
    if(p)return Pause;
    if(h&&!m)return World;
    if(!h&&m&&!seenWorld.load())return MainCandidate; // ambiguous: not permission to draw automatically
    return Other;
}
bool touch(int action,int pointer,float x,float y){
    if(!running)return false;
    std::lock_guard lock(touchLock);
    bool fresh=ms()-drawnAt.load()<500;
    if(action==0||action==5){
        if(captured!=-1)return false;
        if(!fresh)return false;
        auto now=get_screen();
        if(now!=Pause&&!manualOpen){opened=false;return false;}
        if(!opened&&!buttonRect.contains(x,y))return false;
        captured=pointer;downOnButton=!opened;
        if(!downOnButton&&events.size()<120)events.push_back({x,y,0});
        return true;
    }
    if(pointer!=captured)return false;
    if(action==1||action==6||action==3){
        if(downOnButton){
            if(action!=3&&fresh&&buttonRect.contains(x,y)&&get_screen()==Pause){opened=true;events.clear();}
        }else if(events.size()<128)events.push_back({x,y,action==3?3:1});
        captured=-1;downOnButton=false;return true;
    }
    if(!downOnButton&&action==2&&events.size()<120)events.push_back({x,y,2});
    return true;
}
bool key(int code,unsigned int,bool down){
    if(!running)return false;
    if(code==138&&!down&&get_screen()!=World&&get_screen()!=Unknown){manualOpen=!opened.load();opened=manualOpen.load();return true;}
    if(opened&&(code==4||code==111)){if(!down){opened=false;manualOpen=false;}return true;}
    return false;
}
void color_style(){
    ImGui::StyleColorsDark();
    auto& s=ImGui::GetStyle();
    s.WindowRounding=10;s.ChildRounding=6;s.FrameRounding=5;s.WindowBorderSize=1;
    s.WindowPadding={14,12};s.FramePadding={10,6};s.ItemSpacing={8,7};
    s.Colors[ImGuiCol_WindowBg]=ImVec4(.12,.14,.15,1);
    s.Colors[ImGuiCol_ChildBg]=ImVec4(.16,.18,.19,1);
    s.Colors[ImGuiCol_Button]=ImVec4(.22,.24,.25,1);
    s.Colors[ImGuiCol_ButtonHovered]=ImVec4(.28,.38,.37,1);
    s.Colors[ImGuiCol_ButtonActive]=ImVec4(.30,.43,.41,1);
    s.Colors[ImGuiCol_CheckMark]=ImVec4(.55,.85,.65,1);
    s.Colors[ImGuiCol_Header]=ImVec4(.27,.38,.37,1);
}
std::string validation_segments(){
    std::array<ValidationSegment,16> copy;unsigned next,count;
    {std::lock_guard l(metricsLock);copy=segments;next=segmentNext;count=segmentCount;}
    std::ostringstream o;o<<" validation_segment_count="<<count<<" validation_feature_mask="<<configMask.load();
    for(unsigned i=0;i<8;++i)o<<" screen_flags"<<i<<"_frames="<<rawFlagFrames[i].load();
    for(unsigned i=0;i<count;++i){
        auto& x=copy[(next+copy.size()-count+i)%copy.size()];auto pre=" segment"+std::to_string(i)+"_";
        o<<pre<<"gen="<<x.generation<<pre<<"gles="<<x.legacy<<pre<<"features="<<x.features
         <<pre<<"world_n="<<x.world.n<<pre<<"world_fps="<<(x.world.sum>0?1000*x.world.n/x.world.sum:0)<<pre<<"world_slow50="<<x.world.slow50
         <<pre<<"world_gap="<<x.world.gap<<pre<<"frontend_n="<<x.frontend.n<<pre<<"frontend_fps="<<(x.frontend.sum>0?1000*x.frontend.n/x.frontend.sum:0);
    }
    return o.str();
}
unsigned cohort_id(){return cohort_index(applied.load(),appliedCaps.load(),balanced.load(),targeted.load(),fullCatalog.load(),singleDraw.load());}
void change(bool v,bool c,bool fast,bool selective,bool detailed,bool single=false){applied=v;appliedCaps=c;balanced=fast;targeted=selective;fullCatalog=detailed;terrain::set_profiling(detailed);singleDraw=single;update_mask();applyChanges++;revision++;settingsGeneration++;reset_cache();}
std::mutex benchmarkLock;
BenchmarkRun bench;
unsigned restoreProfile=0;
bool restoreHud=false;uint64_t benchInitialHudSkips=0,benchInitialHudBad=0;
int benchChoice=0;
unsigned benchMode=0;
uint64_t benchInitialMismatches=0,benchInitialRoutes=0;
Clock::time_point benchPrevious{};
EGLContext benchContext=EGL_NO_CONTEXT;
EGLSurface benchSurface=EGL_NO_SURFACE;
bool benchWasWorld=false;
void restore_benchmark(){
    const auto r=restoreProfile;
    if(benchMode==3){hudApplied=restoreHud;uiopt::set_hud(restoreHud);draftHud=restoreHud;settingsGeneration++;}
    change(r&1u,r&2u,r&4u,r&8u,r&16u,r&32u);
    draft=applied;draftCaps=appliedCaps;draftBalanced=balanced;draftTargeted=targeted;draftFullCatalog=fullCatalog;draftSingleDraw=singleDraw;
}
void set_benchmark_profile(bool candidate){
    if(benchMode==3){hudApplied=candidate;uiopt::set_hud(candidate);settingsGeneration++;return;}
    // Choice 0: state cache; 1: singleton only; 2: singleton added to selective.
    bool states=benchMode==2||(benchMode==0&&candidate);
    bool single=candidate&&benchMode!=0;
    change(states,states,false,states,false,single);
}
void benchmark_frame(int mode,EGLContext ctx,EGLSurface surface){
    std::lock_guard lock(benchmarkLock);
    auto now=Clock::now();
    if(benchmarkCancel.exchange(false)){
        benchmarkRequested=false;
        if(benchmarkRunning.exchange(false)){bench.cancel();restore_benchmark();}
        benchWasWorld=false;benchPrevious={};return;
    }
    if(benchmarkRequested.exchange(false)&&!benchmarkRunning){
        restoreProfile=(applied?1u:0u)|(appliedCaps?2u:0u)|(balanced?4u:0u)|(targeted?8u:0u)|(fullCatalog?16u:0u)|(singleDraw?32u:0u);
        benchMode=static_cast<unsigned>(benchChoice);restoreHud=hudApplied.load();benchInitialHudSkips=uiopt::hud_skips();benchInitialHudBad=uiopt::hud_mismatches();benchInitialMismatches=mismatches.load();benchInitialRoutes=routedDraws.load();
        bench.start();benchmarkRunning=true;benchWasWorld=false;benchPrevious={};
        set_benchmark_profile(false);
    }
    if(!benchmarkRunning)return;
    const bool world=mode==World;
    if(world&&benchWasWorld&&ctx==benchContext&&surface==benchSurface&&benchPrevious!=Clock::time_point{}){
        auto step=bench.advance(std::chrono::duration<double,std::milli>(now-benchPrevious).count());
        if(step==BenchAction::Selective)set_benchmark_profile(true);
        if(step==BenchAction::Baseline)set_benchmark_profile(false);
        if(step==BenchAction::Finished){benchmarkRunning=false;restore_benchmark();}
    }
    benchPrevious=now;benchWasWorld=world;benchContext=ctx;benchSurface=surface;
}
BenchAssessment assessment(){
    return assess_benchmark(bench,benchMode==3?uiopt::hud_skips()>benchInitialHudSkips:benchMode==0||routedDraws.load()>benchInitialRoutes,mismatches.load()==benchInitialMismatches&&(benchMode!=3||uiopt::hud_mismatches()==benchInitialHudBad));
}
std::string benchmark_report(){
    std::lock_guard lock(benchmarkLock);std::ostringstream o;o<<" benchmark_running="<<benchmarkRunning.load()<<" benchmark_phase="<<bench.phase<<" benchmark_cancelled="<<bench.cancelled<<" benchmark_complete="<<bench.complete()<<" benchmark_mode="<<benchMode;
    auto result=assessment();o<<" bench_baseline_fps="<<result.baseline<<" bench_gain_pct="<<result.gain<<" bench_drift_pct="<<result.drift<<" bench_assessment="<<static_cast<int>(result.status);
    for(unsigned i=0;i<3;++i){const auto& x=bench.samples[i];o<<" bench"<<i<<"_n="<<x.n<<" bench"<<i<<"_ms="<<x.total<<" bench"<<i<<"_fps="<<(x.total>0?1000*x.n/x.total:0)<<" bench"<<i<<"_slow50="<<x.slow50<<" bench"<<i<<"_max_ms="<<x.maximum;}
    return o.str();
}
void row(const char* title,const char* state){
    ImGui::TextUnformatted(title);ImGui::SameLine(ImGui::GetContentRegionAvail().x*.70f);
    ImGui::TextDisabled("%s",state);
}
// A locally supplied, legally obtained static TrueType font can override
// Monocraft. Bound file size and validate SFNT table ranges before handing
// it to ImGui. This is not a sandbox for arbitrary malformed font files.
bool read_local_font(){
    if(settingsPath.empty())return false;
    auto path=settingsPath.parent_path()/"minecraft.ttf";std::error_code ec;
    auto size=std::filesystem::file_size(path,ec);if(ec||size<12||size>4*1024*1024)return false;
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    localFont.resize(static_cast<size_t>(size));if(!f.read(reinterpret_cast<char*>(localFont.data()),localFont.size())){localFont.clear();return false;}
    auto* p=localFont.data();
    auto u16=[](const unsigned char* a){return (unsigned(a[0])<<8)|unsigned(a[1]);};
    auto u32=[](const unsigned char* a){return (uint32_t(a[0])<<24)|(uint32_t(a[1])<<16)|(uint32_t(a[2])<<8)|uint32_t(a[3]);};
    unsigned n=u16(p+4);if(u32(p)!=0x00010000u||!n||n>128||12u+16u*n>size){localFont.clear();return false;}
    unsigned required=0;
    for(unsigned i=0;i<n;++i){auto* t=p+12+16*i;auto off=u32(t+8),len=u32(t+12);if(off>size||len>size-off){localFont.clear();return false;}
        const char* tags[]={"cmap","head","hhea","hmtx","maxp","glyf","loca"};
        for(unsigned j=0;j<7;++j)if(!std::memcmp(t,tags[j],4)&&len)required|=1u<<j;
    }
    if(required!=127u){localFont.clear();return false;}return true;
}
void reset_ui_draft(){draftOre=draftHud=draftCave=draftDebug=draftQuery=false;}
void sync_ui_draft(){draftOre=oreApplied;draftHud=hudApplied;draftCave=caveApplied;draftDebug=debugApplied;draftQuery=queryApplied;}
void apply_ui_draft(){oreApplied=draftOre&&uiopt::available();hudApplied=draftHud&&uiopt::available();caveApplied=draftCave&&terrain::query_available();debugApplied=draftDebug;queryApplied=false;draftQuery=false;uiopt::set_enabled(oreApplied);uiopt::set_hud(hudApplied);terrain::set_options(queryApplied,caveApplied,debugApplied,false);}
void render_native_preview(){
    auto image=osmium::rendercapture::preview();if(!image||image->rgba.empty())return;
    static GLuint texture=0;static EGLContext owner=EGL_NO_CONTEXT;static uint64_t serial=0;
    auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT)return;
    if(owner!=ctx){texture=0;serial=0;owner=ctx;}
    if(serial!=image->serial||!texture){
        GLint bound=0,pbo=0,align=0,row=0,skipRows=0,skipPixels=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);
        glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);
        if(!texture)glGenTextures(1,&texture);
        if(texture){glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glBindTexture(GL_TEXTURE_2D,texture);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,GLsizei(image->width),GLsizei(image->height),0,GL_RGBA,GL_UNSIGNED_BYTE,image->rgba.data());
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            serial=image->serial;
        }
        glBindTexture(GL_TEXTURE_2D,GLuint(bound));glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(pbo));
        glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);
    }
    if(!texture)return;
    float width=std::min(float(image->width),ImGui::GetContentRegionAvail().x);
    if(width<=1)return;
    ImGui::TextWrapped("Captured native draw replay (approximate material, historical view)");
    ImGui::Image((ImTextureID)(intptr_t)texture,ImVec2(width,width*float(image->height)/image->width),ImVec2(0,1),ImVec2(1,0));
}
void panel(float w,float h){
    ImGui::SetNextWindowPos({w*.5f,h*.5f},ImGuiCond_Always,{.5f,.5f});
    ImGui::SetNextWindowSize({w*.88f,h*.88f},ImGuiCond_Always);
    ImGui::Begin("##osmium",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("OSMIUM");ImGui::SameLine(ImGui::GetWindowWidth()*.68f);ImGui::TextDisabled("Video Settings");
    ImGui::Separator();
    float body=std::max(60.f,ImGui::GetContentRegionAvail().y-ImGui::GetFrameHeightWithSpacing()*1.8f);
    float side=ImGui::GetContentRegionAvail().x*.30f;
    ImGui::BeginChild("navigation",{side,body},true);
    const char* tabs[]={"General","Performance","Quality","Advanced","Diagnostics","Renderer"};
    for(int i=0;i<6;++i){
        if(tab==i)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.27,.38,.37,1));
        bool clicked=ImGui::Button(tabs[i],{-1,ImGui::GetFrameHeight()*1.3f});
        if(tab==i)ImGui::PopStyleColor();
        if(clicked)tab=i;
    }
    ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("options",{0,body},true);
    if(tab==0){ImGui::TextUnformatted("Osmium 1.0 - Integrated Engine");
        bool liveRenderer=osmium::renderer::live::enabled();if(ImGui::Checkbox("Osmium live terrain (experimental)",&liveRenderer))osmium::renderer::live::set_enabled(liveRenderer);
        int drawBudget=int(osmium::renderer::live::budget());if(ImGui::SliderInt("Live terrain draws/frame",&drawBudget,1,256))osmium::renderer::live::set_budget(unsigned(drawBudget));
        ImGui::TextWrapped("Session only. Replaces compatible native shader draws, not chunk building. Visual differences possible. OFF restores RenderDragon. Budget controls draw takeover, NOT map loading speed.");
        ImGui::TextWrapped("%s",osmium::renderer::live::report().c_str());ImGui::TextWrapped("A/B/A benchmark. HUD comparison changes only HUD state reuse. Keep HUD visible and use the same scene.");
        const char* choices[]={"OFF vs Selective","OFF vs Single Draw","Selective vs Selective + Draw","HUD state cache OFF vs ON"};
        ImGui::BeginDisabled(benchmarkRunning.load()||benchmarkRequested.load());ImGui::Combo("Comparison",&benchChoice,choices,4);ImGui::EndDisabled();
        if(!benchmarkRunning){if(ImGui::Button("Start world benchmark"))benchmarkRequested=true;}else{if(ImGui::Button("Cancel benchmark"))benchmarkCancel=true;}
        {std::lock_guard l(benchmarkLock);ImGui::Text("Phase: %u | %s",bench.phase,bench.complete()?"Complete":bench.cancelled?"Cancelled":benchmarkRunning?"Running":"Idle");for(unsigned i=0;i<3;++i){auto& x=bench.samples[i];ImGui::Text("Segment %u: %.1f FPS (%llu frames)",i+1,x.total>0?1000*x.n/x.total:0,static_cast<unsigned long long>(x.n));}if(bench.complete()){auto r=assessment();ImGui::Text("Gain: %+.2f%% | baseline drift: %.2f%%",r.gain,r.drift);ImGui::TextWrapped("%s",assessment_text(r.status));}}
    }
    if(tab==1){
        ImGui::TextUnformatted("World geometry");
        ImGui::BeginDisabled(!osmium::phase::native_leaves_available()&&!draftLeaves);ImGui::Checkbox("Fast Leaves (native setting)",&draftLeaves);ImGui::EndDisabled();
        ImGui::TextWrapped("Apply and restart Minecraft. Uses the native preference, not face deletion. Disabling restores the saved original preference at the next native load.");
        ImGui::BeginDisabled(!osmium::phase::native_cave_available()&&!draftNativeCave);ImGui::Checkbox("Cave Culling (native perspective)",&draftNativeCave);ImGui::EndDisabled();
        ImGui::TextWrapped("Apply and reload world. Both verified coordinator paths select native perspective instead of Manhattan; other engine modes are preserved.");
        ImGui::TextWrapped("%s",osmium::phase::native_options_summary().c_str());
        ImGui::Separator();ImGui::TextUnformatted("Interface");
        ImGui::BeginDisabled(!uiopt::available());ImGui::Checkbox("Better OreUI (native scene / fallback)",&draftOre);ImGui::EndDisabled();
        ImGui::BeginDisabled(!uiopt::available());ImGui::Checkbox("HUD scene state reuse",&draftHud);ImGui::EndDisabled();
        ImGui::TextWrapped("Reuses repeated UI graphics state in menu and HUD-classified gameplay. Does not hide controls or skip draws.");
        if(ImGui::Button("Performance profile")){draft=true;draftCaps=true;draftBalanced=false;draftTargeted=true;draftFullCatalog=false;draftSingleDraw=false;reset_ui_draft();draftOre=uiopt::available();draftHud=false;}
        ImGui::SameLine();if(ImGui::Button("Maximum (trial)")){draft=true;draftCaps=true;draftBalanced=true;draftTargeted=true;draftFullCatalog=false;draftSingleDraw=true;reset_ui_draft();draftOre=uiopt::available();draftHud=uiopt::available();}
        ImGui::TextWrapped("Both profiles keep full diagnostics and cave survey OFF to reduce overhead.");
    }
    if(tab==2){row("Visual quality",osmium::phase::native_leaves_requested()?"Native Fast Leaves requested":"Vanilla");ImGui::TextWrapped("Native leaf preference may change foliage after restart. No custom face deletion or texture changes.");}
    if(tab==3){
        ImGui::TextUnformatted("Low-level GLES options");
        ImGui::Checkbox("GL State Reuse (4 states)",&draft);
        ImGui::Checkbox("Capability Reuse (5 states)",&draftCaps);
        ImGui::Checkbox("Balanced audit",&draftBalanced);
        ImGui::Checkbox("Selective state cache",&draftTargeted);
        ImGui::Checkbox("Single-instance draw path",&draftSingleDraw);
        ImGui::TextWrapped("Legacy experimental options. Single Draw has mixed results; disabled in terrain preset.");
        if(ImGui::Button("Selective profile")){draft=true;draftCaps=true;draftBalanced=false;draftTargeted=true;draftFullCatalog=false;draftSingleDraw=false;}
    }
    if(tab==4){
        ImGui::Checkbox("Free Debug overlay (world)",&draftDebug);
        ImGui::BeginDisabled(!terrain::query_available());ImGui::Checkbox("Cave visibility graph (preview)",&draftCave);ImGui::EndDisabled();
        ImGui::Checkbox("Full workload diagnostics",&draftFullCatalog);
        ImGui::TextWrapped("%s",terrain::debug_summary().c_str());
        ImGui::Text("Debug draw frames: %llu",static_cast<unsigned long long>(debugDrawFrames.load()));
        ImGui::TextWrapped("Schema 23: opt-in live terrain shader substitution; native chunk construction retained.");
        ImGui::TextDisabled("Font: %s",fontKind==2?"Local Minecraft":fontKind==1?"Monocraft OFL":"Built-in fallback");
        ImGui::TextWrapped("Optional local minecraft.ttf in Osmium data folder; restart to load.");
        {std::lock_guard l(metricsLock);unsigned i=cohort_id();const auto& t=timings[i];ImGui::Text("World cohort %u: %.2f FPS (%llu intervals)",i,t.sum>0?1000*t.n/t.sum:0,static_cast<unsigned long long>(t.n));}
        ImGui::Text("State hooks: 0x%X | verified: 0x%X",installedMask.load(),verifiedMask.load());
        ImGui::Text("Forwarded: %llu",static_cast<unsigned long long>(forwarded.load()));
        ImGui::Text("Skipped: %llu",static_cast<unsigned long long>(skipped.load()));
        ImGui::Text("Audit mismatches: %llu",static_cast<unsigned long long>(mismatches.load()));
        ImGui::Text("World frames: %llu",static_cast<unsigned long long>(worldFrames.load()));
        ImGui::Text("Routed draws: %llu",static_cast<unsigned long long>(routedDraws.load()));
    }
    if(tab==5){ImGui::TextUnformatted("OSMIUM RENDERER 1.0");ImGui::TextWrapped("Independent terrain engine. Real captured draw replay uses its own shader and geometry. Live shader substitution is available under General; other terrain remains RenderDragon.");if(ImGui::Button("Run isolated renderer"))osmium::renderer::request_lab();
        if(ImGui::Button("Capture native section")){osmium::renderer::request_native_capture();osmium::rendercapture::request();}
        if(ImGui::Button("Render captured terrain"))osmium::rendercapture::request();
        ImGui::TextWrapped("%s",osmium::rendercapture::summary().c_str());render_native_preview();
        ImGui::TextWrapped("Capture then move to newly rebuilt chunks. A separate symbolic ID model renders automatically; it is NOT the original block geometry or materials.");ImGui::TextWrapped("%s",osmium::renderer::lab_summary().c_str());}
    ImGui::EndChild();ImGui::Separator();
    float each=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
    if(ImGui::Button("Reset",{each,0})){draft=false;draftCaps=false;draftBalanced=false;draftTargeted=false;draftFullCatalog=false;draftSingleDraw=false;draftLeaves=false;draftNativeCave=false;reset_ui_draft();}
    ImGui::SameLine();ImGui::BeginDisabled(benchmarkRunning.load()||benchmarkRequested.load());if(ImGui::Button("Apply",{each,0})){osmium::phase::request_native_options(draftLeaves,draftNativeCave);apply_ui_draft();change(draft,draftCaps,draftBalanced,draftTargeted,draftFullCatalog,draftSingleDraw);}ImGui::EndDisabled();
    ImGui::SameLine();if(ImGui::Button("Done",{each,0})){draft=applied;draftCaps=appliedCaps;draftBalanced=balanced;draftTargeted=targeted;draftFullCatalog=fullCatalog;draftSingleDraw=singleDraw;draftLeaves=osmium::phase::native_leaves_requested();draftNativeCave=osmium::phase::native_cave_requested();sync_ui_draft();opened=false;manualOpen=false;}
    ImGui::End();
}
void render_button(float w,float h,int mode){
    float unit=std::clamp(h/720.f,.7f,2.f),bw=mode==Pause?230*unit:120*unit,bh=44*unit,margin=12*unit;
    Rect r{mode==Pause?w-bw-margin:margin,mode==Pause?h-bh-margin:margin,bw,bh};
    ImGui::SetNextWindowPos({r.x,r.y},ImGuiCond_Always);
    ImGui::SetNextWindowSize({r.w,r.h},ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
    ImGui::Begin("##osmium-entry",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
    ImGui::Button(mode==Pause?"Osmium - Options":"Osmium",{bw,bh});
    ImGui::End();ImGui::PopStyleVar();
    {std::lock_guard lock(touchLock);buttonRect=r;}
}
}
void install(Hook h){uiopt::install(h);
    runtime=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
    hud=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsHudScreenOpen"));
    pause=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsPauseMenuOpen"));
    menu=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsShowingMenu"));
    auto input=reinterpret_cast<PreloaderInput_Interface*(*)()>(sym("GetPreloaderInput"));
    if(input&&!callbacks){auto* p=input();if(p&&p->RegisterTouchCallback&&p->RegisterKeyEventCallback){p->RegisterTouchCallback(touch);p->RegisterKeyEventCallback(key);callbacks=true;inputReady=true;}}
    if(!h||installedMask.load())return;
    auto lib=dlopen("libGLESv2.so",RTLD_NOW|RTLD_NOLOAD);if(!lib)return;
    for(unsigned i=0;i<6;++i)targets[i]=dlsym(lib,names[i]);
    unsigned mask=0;
    if(hook_state(h,targets[0],&depth_mask,depthMaskOriginal))mask|=1;
    if(hook_state(h,targets[1],&depth_func,depthFuncOriginal))mask|=2;
    if(hook_state(h,targets[2],&cull_face,cullOriginal))mask|=4;
    if(hook_state(h,targets[3],&front_face,frontOriginal))mask|=8;
    bool en=hook_state(h,targets[4],&enable_cap,enableOriginal);
    bool dis=hook_state(h,targets[5],&disable_cap,disableOriginal);
    if(en&&dis)mask|=0x1F0u;
    install_catalog(h,lib);
    installedMask=mask;dlclose(lib);
}
void enable(){osmium::phase::enable();terrain::enable();uiopt::disable();oreApplied=false;hudApplied=false;caveApplied=false;debugApplied=false;queryApplied=false;reset_ui_draft();draftLeaves=osmium::phase::native_leaves_requested();draftNativeCave=osmium::phase::native_cave_requested();opened=false;manualOpen=false;applied=false;appliedCaps=false;balanced=false;draft=false;draftCaps=false;draftBalanced=false;draftTargeted=false;draftFullCatalog=false;draftSingleDraw=false;targeted=false;fullCatalog=false;singleDraw=false;requestedSlots=0;benchmarkRequested=false;benchmarkCancel=false;benchmarkRunning=false;{std::lock_guard l(benchmarkLock);bench={};benchWasWorld=false;benchPrevious={};}seenWorld=false;screen=Unknown;ownerTid=0;revision++;reset_metrics();running=true;}
void disable(){osmium::renderer::live::set_enabled(false);osmium::rendercapture::cancel();osmium::phase::disable();terrain::disable();uiopt::disable();debugApplied=false;running=false;singleDraw=false;opened=false;manualOpen=false;screen=Unknown;ownerTid=0;requestedSlots=0;benchmarkRequested=false;benchmarkRunning=false;revision++;}
void frame(EGLDisplay,EGLSurface,int w,int h){
    if(!running||w<320||h<240)return;
    auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT)return;
    flush_states();finish_catalog(ctx);publish_routed();
    auto old=chosen.exchange(ctx);
    if(old!=ctx){
        unsigned mask=0;
        for(unsigned i=0;i<4;++i)if((installedMask.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==targets[i])mask|=1u<<i;
        if((installedMask.load()&0x1F0u)&&reinterpret_cast<void*>(eglGetProcAddress("glEnable"))==targets[4]&&reinterpret_cast<void*>(eglGetProcAddress("glDisable"))==targets[5])mask|=0x1F0u;
        verifiedMask=mask;verify_catalog();revision++;
    }
    reset_cache();
    ownerTid=thisTid;
    int mode=get_screen();screen=mode;terrain::set_hud_screen(mode==World);uiopt::frame(ctx,mode!=Unknown&&screenFlags.load()==4u,mode==World,opened.load()||(mode==World&&debugApplied.load()));
    osmium::rendercapture::boundary(ctx,mode==World,procMatchMask.load(std::memory_order_relaxed));
    osmium::renderer::live::boundary(ctx,mode==World&&!opened.load()&&!debugApplied.load()&&!benchmarkRunning.load()&&(procMatchMask.load()&(2u|(1u<<5))));
    record_world(mode,cohort_id());benchmark_frame(mode,ctx,eglGetCurrentSurface(EGL_DRAW));routedCohort=cohort_id();begin_catalog(mode,ctx,routedCohort);
    if(mode!=lastScreen){screenChanges++;lastScreen=mode;__android_log_print(ANDROID_LOG_INFO,"Osmium","screen=%d",mode);}
    bool worldDebug=mode==World&&debugApplied.load();
    if(mode==World){worldFrames++;opened=false;manualOpen=false;drawnAt=0;if(!worldDebug)return;}
    if(mode!=Pause&&!manualOpen&&!worldDebug){opened=false;drawnAt=0;return;}
    if(mode==Unknown){opened=false;manualOpen=false;drawnAt=0;return;}
    if(!inputReady||broken){if(worldDebug)debugBlockedFrames.fetch_add(1,std::memory_order_relaxed);return;}
    uiopt::suspend_overlay();
    auto previous=ImGui::GetCurrentContext();
    struct Guard{ImGuiContext* prev;Guard(ImGuiContext* p):prev(p){ownDraw=true;}~Guard(){ImGui::SetCurrentContext(prev);ownDraw=false;reset_cache();}} guard(previous);
    if(gui&&guiOwner!=ctx){broken=true;opened=false;drawnAt=0;if(worldDebug)debugBlockedFrames.fetch_add(1,std::memory_order_relaxed);return;}
    if(!gui){
        auto ver=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(!ver||!std::strstr(ver,"OpenGL ES 3"))return;
        gui=ImGui::CreateContext();guiOwner=ctx;ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;color_style();
        ImFontConfig cfg;cfg.OversampleH=1;cfg.OversampleV=1;cfg.PixelSnapH=true;cfg.FontDataOwnedByAtlas=false;
        ImFont* font=nullptr;
        if(read_local_font()){
            font=io.Fonts->AddFontFromMemoryTTF(localFont.data(),static_cast<int>(localFont.size()),18.0f,&cfg);
            if(font&&io.Fonts->Build()){io.FontDefault=font;fontKind=2;}else{io.Fonts->Clear();font=nullptr;}
        }
        if(!font){font=io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(osmium_font_data),static_cast<int>(sizeof(osmium_font_data)),18.0f,&cfg);
            if(font&&io.Fonts->Build()){io.FontDefault=font;fontKind=1;}else{io.Fonts->Clear();io.FontDefault=io.Fonts->AddFontDefault();fontKind=0;}}

        backend=ImGui_ImplOpenGL3_Init("#version 300 es");if(!backend){broken=true;return;}
    }
    ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();
    io.DisplaySize={float(w),float(h)};io.DisplayFramebufferScale={1,1};io.DeltaTime=1.f/60.f;
    io.FontGlobalScale=std::clamp(h/450.f,0.85f,2.3f);
    {std::lock_guard lock(touchLock);
        for(auto e:events){io.AddMousePosEvent(e.x,e.y);if(e.action==0||e.action==1||e.action==3){if(e.action==3)io.AddMousePosEvent(-10000,-10000);io.AddMouseButtonEvent(0,e.action==0);}}
        events.clear();
    }
    ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
    bool panelDraw=!worldDebug&&opened.load();
    if(worldDebug){
        ImGui::SetNextWindowPos({w*.02f,h*.15f},ImGuiCond_Always);ImGui::SetNextWindowBgAlpha(.72f);
        ImGui::Begin("##cave-debug",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted("OSMIUM | CAVE DEBUG");
        static std::string summary;static long long lastSummary=0;auto now=ms();if(summary.empty()||now-lastSummary>=500){summary=terrain::debug_summary();lastSummary=now;}ImGui::TextUnformatted(summary.c_str());ImGui::End();
    }else if(opened)panel(float(w),float(h));else render_button(float(w),float(h),mode);
    ImGui::Render();
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));
    if(worldDebug){if(ImGui::GetDrawData()->TotalVtxCount>0)debugDrawFrames.fetch_add(1,std::memory_order_relaxed);else debugEmptyFrames.fetch_add(1,std::memory_order_relaxed);}
    else {drawnAt=ms();(panelDraw?panelFrames:pauseButtonFrames).fetch_add(1,std::memory_order_relaxed);}uiFrames.fetch_add(1,std::memory_order_relaxed);
}
void configure_path(const std::filesystem::path& root){
    if(root.empty())return;
    settingsPath=root/"options.cfg";
    osmium::phase::configure_native_options(root);
    // Deliberately start OFF in a test build; store the last applied choices as
    // a reproducible record rather than silently enabling experimental hooks.
    savedGeneration=0;settingsGeneration=0;settingsWriteFailed=false;
}
void persist_settings(){
    unsigned gen=settingsGeneration.load();if(gen==savedGeneration||settingsPath.empty())return;
    bool s=applied.load(),c=appliedCaps.load(),b=balanced.load(),t=targeted.load(),d=fullCatalog.load(),r=singleDraw.load();
    if(gen!=settingsGeneration.load())return;
    std::error_code ec;std::filesystem::create_directories(settingsPath.parent_path(),ec);
    auto tmp=settingsPath;tmp+=".tmp";std::ofstream f(tmp,std::ios::trunc);
    if(!ec&&f){f<<"schema=23\nbetter_oreui="<<oreApplied.load()<<"\nhud_culling="<<hudApplied.load()<<"\ncave_preview="<<caveApplied.load()<<"\ncave_debug="<<debugApplied.load()<<"\nchunk_query_cache="<<queryApplied.load()<<"\nfast_leaves="<<osmium::phase::native_leaves_requested()<<"\ncave_culling_native="<<osmium::phase::native_cave_requested()<<"\nstate="<<s<<"\ncapabilities="<<c<<"\nbalanced="<<b<<"\nselective="<<t<<"\nfull_catalog="<<d<<"\nsingle_draw="<<r<<"\n";f.close();if(f)std::filesystem::rename(tmp,settingsPath,ec);else ec=std::make_error_code(std::errc::io_error);}
    else ec=std::make_error_code(std::errc::io_error);
    settingsWriteFailed=bool(ec);if(!ec)savedGeneration=gen;
}
std::string diagnostics(){
    std::ostringstream s;s<<" screen="<<screen.load()<<" input="<<inputReady.load()<<" ui_drawn="<<(ms()-drawnAt.load()<500)
    <<" screen_flags="<<screenFlags.load()<<" screen_changes="<<screenChanges.load()<<" ui_frames="<<uiFrames.load()<<" apply_events="<<applyChanges.load()
    <<" settings_applied="<<applied.load()<<" capability_applied="<<appliedCaps.load()<<" balanced_audit="<<balanced.load()<<" targeted="<<targeted.load()<<" full_catalog="<<fullCatalog.load()<<" single_draw_requested="<<singleDraw.load()<<" current_cohort="<<cohort_id()<<" requested_state_mask="<<requested_mask()<<" state_frame_publishes="<<stateFramePublishes.load()<<" render_tid="<<ownerTid.load()<<" state_hooks="<<installedMask.load()<<" verified_hooks="<<verifiedMask.load()
    <<" state_forwarded="<<forwarded.load()<<" state_skipped="<<skipped.load()<<" state_audit_mismatch="<<mismatches.load()
    <<" world_frames="<<worldFrames.load()<<" quarantine_mask="<<quarantined.load()<<" live_optimizations="<<(screen==World&&((requested_mask()&verifiedMask.load()&~quarantined.load())!=0||(singleDraw&&routeVerified)));
    s<<" settings_saved="<<savedGeneration<<" settings_generation="<<settingsGeneration.load()<<" settings_write_failed="<<settingsWriteFailed.load();
    s<<" off_state_counts_enabled=0 workload_sampling_period="<<(fullCatalog?1:0);s<<metric_report()<<catalog_report()<<benchmark_report()<<terrain::diagnostics()<<uiopt::diagnostics()<<osmium::phase::diagnostics()<<osmium::rendercapture::diagnostics()<<osmium::renderer::live::report()<<" menu_font_kind="<<fontKind.load()<<validation_segments();
    using osmium::evidence::state;
    s<<" debug_draw_frames="<<debugDrawFrames.load()<<" debug_blocked_frames="<<debugBlockedFrames.load()<<" debug_empty_frames="<<debugEmptyFrames.load()<<" osmium_panel_frames="<<panelFrames.load()<<" osmium_entry_frames="<<pauseButtonFrames.load()
     <<" feature_free_debug="<<state(true,inputReady.load(),debugApplied.load(),worldFrames.load(),debugDrawFrames.load(),debugDrawFrames.load())
     <<" feature_gl_state_reuse="<<state(true,(verifiedMask.load()&15u)!=0,applied.load(),slotStats[0].on.load()+slotStats[1].on.load()+slotStats[2].on.load()+slotStats[3].on.load(),slotStats[0].on.load()+slotStats[1].on.load()+slotStats[2].on.load()+slotStats[3].on.load(),slotStats[0].skip.load()+slotStats[1].skip.load()+slotStats[2].skip.load()+slotStats[3].skip.load())
     <<" feature_capability_reuse="<<state(true,(verifiedMask.load()&0x1f0u)!=0,appliedCaps.load(),slotStats[4].on.load()+slotStats[5].on.load()+slotStats[6].on.load()+slotStats[7].on.load()+slotStats[8].on.load(),slotStats[4].on.load()+slotStats[5].on.load()+slotStats[6].on.load()+slotStats[7].on.load()+slotStats[8].on.load(),slotStats[4].skip.load()+slotStats[5].skip.load()+slotStats[6].skip.load()+slotStats[7].skip.load()+slotStats[8].skip.load())
     <<" feature_single_draw="<<state(true,routeVerified.load(),singleDraw.load(),routedDraws.load(),routedDraws.load(),routedDraws.load())
     <<" feature_main_oreui_button=not_integrated feature_face_planner_native=not_integrated";
    for(unsigned i=0;i<slotStats.size();++i){auto& x=slotStats[i];s<<" "<<slotNames[i]<<"_off="<<x.off.load()<<" "<<slotNames[i]<<"_on="<<x.on.load()<<" "<<slotNames[i]<<"_forward="<<x.pass.load()<<" "<<slotNames[i]<<"_skip="<<x.skip.load()<<" "<<slotNames[i]<<"_audit="<<x.audit.load()<<" "<<slotNames[i]<<"_mismatch="<<x.bad.load();}
    return s.str();
}
}
