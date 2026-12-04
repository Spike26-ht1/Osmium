#include "live.h"
#include "audit_policy.h"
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
std::atomic<bool> balanced{false};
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
bool draft=false,draftCaps=false,draftBalanced=false;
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
    auto ctx=world_context_id();
    if(ctx==EGL_NO_CONTEXT||!valid(i,v)){cache.e[i].known=false;invoke();return;}
    auto& stat=slotStats[i];
    bool enabled=i<4?applied.load(std::memory_order_relaxed):appliedCaps.load(std::memory_order_relaxed);
    if(!enabled){stat.off.fetch_add(1,std::memory_order_relaxed);cache.e[i].known=false;invoke();return;}
    stat.on.fetch_add(1,std::memory_order_relaxed);
    if(!(verifiedMask.load(std::memory_order_relaxed)&(1u<<i))||(quarantined.load(std::memory_order_relaxed)&(1u<<i))){
        stat.pass.fetch_add(1,std::memory_order_relaxed);forwarded.fetch_add(1,std::memory_order_relaxed);cache.e[i].known=false;invoke();return;
    }
    auto r=revision.load(std::memory_order_relaxed);
    if(cache.ctx!=ctx||cache.rev!=r){reset_cache();cache.ctx=ctx;cache.rev=r;}
    auto& e=cache.e[i];
    if(e.known&&e.value==v){
        if(e.cadence.duplicate(balanced.load(std::memory_order_relaxed))){
            stat.audit.fetch_add(1,std::memory_order_relaxed);
            GLint actual=-1;
            if(i<4)glGetIntegerv(queries[i],&actual);
            else actual=glIsEnabled(caps[i-4])==GL_TRUE?1:0;
            if(actual!=static_cast<GLint>(v)){
                stat.bad.fetch_add(1,std::memory_order_relaxed);mismatches.fetch_add(1,std::memory_order_relaxed);
                quarantined.fetch_or(1u<<i,std::memory_order_relaxed);e.known=false;
                stat.pass.fetch_add(1,std::memory_order_relaxed);forwarded.fetch_add(1,std::memory_order_relaxed);invoke();return;
            }
        }
        stat.skip.fetch_add(1,std::memory_order_relaxed);skipped.fetch_add(1,std::memory_order_relaxed);return;
    }
    invoke();stat.pass.fetch_add(1,std::memory_order_relaxed);forwarded.fetch_add(1,std::memory_order_relaxed);
    e.known=true;e.value=v;e.cadence.changed();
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
thread_local bool catalogNested=false;
struct CatalogScope{bool outer;CatalogScope():outer(!catalogNested){catalogNested=true;}~CatalogScope(){if(outer)catalogNested=false;}};
std::atomic<uint64_t> indirectCalls{0},instances{0},arrayBufferBytes{0},elementBufferBytes{0},otherBufferBytes{0},orphanCalls{0};
bool catalog_count(unsigned i){observedAll[i].fetch_add(1,std::memory_order_relaxed);if(!world_context())return false;observedWorld[i].fetch_add(1,std::memory_order_relaxed);return true;}
std::atomic<uint64_t> drawA{0},drawE{0},vertices{0},indices{0},bufferD{0},bufferS{0},allocated{0},uploaded{0},nullData{0};
void draw_arrays(GLenum mode,GLint first,GLsizei n){
    CatalogScope scope;if(scope.outer&&catalog_count(0)){drawA.fetch_add(1,std::memory_order_relaxed);if(n>0)vertices.fetch_add(n,std::memory_order_relaxed);}
    if(origDrawA)origDrawA(mode,first,n);
}
void draw_elements(GLenum mode,GLsizei n,GLenum type,const void* ptr){
    CatalogScope scope;if(scope.outer&&catalog_count(1)){drawE.fetch_add(1,std::memory_order_relaxed);if(n>0)indices.fetch_add(n,std::memory_order_relaxed);}
    if(origDrawE)origDrawE(mode,n,type,ptr);
}
void buffer_data(GLenum target,GLsizeiptr n,const void* data,GLenum usage){
    CatalogScope scope;if(scope.outer&&catalog_count(2)){bufferD.fetch_add(1,std::memory_order_relaxed);if(n>0){auto bytes=static_cast<uint64_t>(n);allocated.fetch_add(bytes,std::memory_order_relaxed);(target==GL_ARRAY_BUFFER?arrayBufferBytes:target==GL_ELEMENT_ARRAY_BUFFER?elementBufferBytes:otherBufferBytes).fetch_add(bytes,std::memory_order_relaxed);if(data)uploaded.fetch_add(bytes,std::memory_order_relaxed);else{nullData.fetch_add(bytes,std::memory_order_relaxed);orphanCalls.fetch_add(1,std::memory_order_relaxed);}}}
    if(origBufferD)origBufferD(target,n,data,usage);
}
void buffer_sub(GLenum target,GLintptr off,GLsizeiptr n,const void* data){
    CatalogScope scope;if(scope.outer&&catalog_count(3)){bufferS.fetch_add(1,std::memory_order_relaxed);if(n>0&&data)uploaded.fetch_add(static_cast<uint64_t>(n),std::memory_order_relaxed);}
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
        (indexed?indices:vertices).fetch_add(uint64_t(n)*uint64_t(inst),std::memory_order_relaxed);
        if(i==4||i==5||i==10)instances.fetch_add(inst,std::memory_order_relaxed);
    }
}
void draw_ai(GLenum m,GLint f,GLsizei n,GLsizei i){CatalogScope s;if(s.outer)count_elements(4,n,i,false);if(origAI)origAI(m,f,n,i);}
void draw_ei(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i){CatalogScope s;if(s.outer)count_elements(5,n,i,true);if(origEI)origEI(m,n,t,p,i);}
void draw_range(GLenum m,GLuint a,GLuint b,GLsizei n,GLenum t,const void* p){CatalogScope s;if(s.outer)count_elements(6,n,1,true);if(origRange)origRange(m,a,b,n,t,p);}
void draw_ia(GLenum m,const void* p){CatalogScope s;if(s.outer&&catalog_count(7))indirectCalls.fetch_add(1,std::memory_order_relaxed);if(origIA)origIA(m,p);}
void draw_ie(GLenum m,GLenum t,const void* p){CatalogScope s;if(s.outer&&catalog_count(8))indirectCalls.fetch_add(1,std::memory_order_relaxed);if(origIE)origIE(m,t,p);}
void draw_base(GLenum m,GLsizei n,GLenum t,const void* p,GLint b){CatalogScope s;if(s.outer)count_elements(9,n,1,true);if(origBase)origBase(m,n,t,p,b);}
void draw_base_i(GLenum m,GLsizei n,GLenum t,const void* p,GLsizei i,GLint b){CatalogScope s;if(s.outer)count_elements(10,n,i,true);if(origBaseI)origBaseI(m,n,t,p,i,b);}
void draw_base_range(GLenum m,GLuint a,GLuint b,GLsizei n,GLenum t,const void* p,GLint v){CatalogScope s;if(s.outer)count_elements(11,n,1,true);if(origBaseRange)origBaseRange(m,a,b,n,t,p,v);}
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
}
std::string catalog_report(){
    std::ostringstream o;o<<" catalog_hooks="<<catalogMask.load()<<" catalog_proc_match="<<procMatchMask.load()<<" draw_arrays="<<drawA.load()<<" draw_elements="<<drawE.load()<<" submitted_vertices="<<vertices.load()<<" submitted_indices="<<indices.load()<<" submitted_instances="<<instances.load()<<" indirect_calls="<<indirectCalls.load()<<" buffer_data="<<bufferD.load()<<" buffer_sub_data="<<bufferS.load()<<" buffer_requested_bytes="<<allocated.load()<<" buffer_upload_argument_bytes="<<uploaded.load()<<" buffer_null_data_bytes="<<nullData.load()<<" buffer_null_data_calls="<<orphanCalls.load()<<" buffer_array_requested_bytes="<<arrayBufferBytes.load()<<" buffer_element_requested_bytes="<<elementBufferBytes.load()<<" buffer_other_requested_bytes="<<otherBufferBytes.load();
    for(unsigned i=0;i<catalogNames.size();++i)o<<" "<<catalogNames[i]<<"_all="<<observedAll[i].load()<<" "<<catalogNames[i]<<"_world="<<observedWorld[i].load();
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
std::array<Timing,8> timings{};
std::array<uint64_t,5> screenFrames{};
Clock::time_point previousFrame{};
int previousMode=Unknown;unsigned previousSetting=0;
EGLContext previousContext=EGL_NO_CONTEXT;
EGLSurface previousSurface=EGL_NO_SURFACE;
void reset_metrics(){
    std::lock_guard l(metricsLock);timings={};screenFrames={};previousFrame={};previousMode=Unknown;previousSetting=0;previousContext=EGL_NO_CONTEXT;previousSurface=EGL_NO_SURFACE;
}
void record_world(int mode,unsigned setting){
    auto now=Clock::now();auto ctx=eglGetCurrentContext();auto surface=eglGetCurrentSurface(EGL_DRAW);
    std::lock_guard l(metricsLock);
    if(mode>=0&&mode<5)screenFrames[mode]++;
    if(mode==World&&previousMode==World&&setting==previousSetting&&ctx==previousContext&&surface==previousSurface&&previousFrame!=Clock::time_point{})
        timings[setting].add(std::chrono::duration<double,std::milli>(now-previousFrame).count());
    previousFrame=now;previousMode=mode;previousSetting=setting;previousContext=ctx;previousSurface=surface;
}
std::string metric_report(){
    std::array<Timing,8> local;std::array<uint64_t,5> screens;
    {std::lock_guard l(metricsLock);local=timings;screens=screenFrames;}
    std::ostringstream o;
    for(size_t i=0;i<screens.size();++i)o<<" screen_"<<i<<"_frames="<<screens[i];
    for(size_t i=0;i<local.size();++i){
        auto& t=local[i];auto pre=" cohort"+std::to_string(i)+"_";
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
void change(bool v,bool c,bool fast){applied=v;appliedCaps=c;balanced=fast;applyChanges++;revision++;settingsGeneration++;reset_cache();}
void row(const char* title,const char* state){
    ImGui::TextUnformatted(title);ImGui::SameLine(ImGui::GetContentRegionAvail().x*.70f);
    ImGui::TextDisabled("%s",state);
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
    const char* tabs[]={"General","Performance","Quality","Advanced","Diagnostics"};
    for(int i=0;i<5;++i){
        if(tab==i)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.27,.38,.37,1));
        bool clicked=ImGui::Button(tabs[i],{-1,ImGui::GetFrameHeight()*1.3f});
        if(tab==i)ImGui::PopStyleColor();
        if(clicked)tab=i;
    }
    ImGui::EndChild();ImGui::SameLine();
    ImGui::BeginChild("options",{0,body},true);
    if(tab==0){ImGui::TextUnformatted("Osmium 1.0 - Experimental");ImGui::TextWrapped("Enable experimental state reuse in Performance, then Apply. No quality reduction.");}
    if(tab==1){
        ImGui::Checkbox("GL State Reuse (4 states)",&draft);
        ImGui::Checkbox("Capability Reuse (5 states)",&draftCaps);
        ImGui::Checkbox("Balanced audit (experimental)",&draftBalanced);
        ImGui::TextWrapped("Strict: verify first duplicate after each change. Balanced: first per frame + periodic checks.");
        ImGui::TextDisabled("Apply to activate in the world");
        row("Chunk Optimization","Pending");
        row("Occlusion Culling","Pending");
        row("Buffer Reuse","Pending");
        row("Memory Pool","Pending");
        row("Thread Scheduling","Pending");
        row("Frame Pacing","Monitor");
        row("Performance Profile","Vanilla+");
    }
    if(tab==2){row("Visual quality","Vanilla");ImGui::TextWrapped("No changes to textures, distance, lighting or world geometry.");}
    if(tab==3){ImGui::TextWrapped("State reuse is limited to verified GLES entry points, world HUD and selected EGL context.");row("State cache",applied?"Requested":"OFF");row("Capability cache",appliedCaps?"Requested":"OFF");}
    if(tab==4){
        {std::lock_guard l(metricsLock);unsigned i=(applied?1u:0u)|(appliedCaps?2u:0u)|((balanced&&(applied||appliedCaps))?4u:0u);const auto& t=timings[i];ImGui::Text("World cohort %u: %.2f FPS (%llu intervals)",i,t.sum>0?1000*t.n/t.sum:0,static_cast<unsigned long long>(t.n));}
        ImGui::Text("State hooks: 0x%X | verified: 0x%X",installedMask.load(),verifiedMask.load());
        ImGui::Text("Forwarded: %llu",static_cast<unsigned long long>(forwarded.load()));
        ImGui::Text("Skipped: %llu",static_cast<unsigned long long>(skipped.load()));
        ImGui::Text("Audit mismatches: %llu",static_cast<unsigned long long>(mismatches.load()));
        ImGui::Text("World frames: %llu",static_cast<unsigned long long>(worldFrames.load()));
    }
    ImGui::EndChild();ImGui::Separator();
    float each=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
    if(ImGui::Button("Reset",{each,0})){draft=false;draftCaps=false;draftBalanced=false;}
    ImGui::SameLine();if(ImGui::Button("Apply",{each,0}))change(draft,draftCaps,draftBalanced);
    ImGui::SameLine();if(ImGui::Button("Done",{each,0})){draft=applied;draftCaps=appliedCaps;draftBalanced=balanced;opened=false;manualOpen=false;}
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
void install(Hook h){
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
void enable(){opened=false;manualOpen=false;applied=false;appliedCaps=false;balanced=false;draft=false;draftCaps=false;draftBalanced=false;seenWorld=false;screen=Unknown;ownerTid=0;revision++;reset_metrics();running=true;}
void disable(){running=false;opened=false;manualOpen=false;screen=Unknown;ownerTid=0;revision++;}
void frame(EGLDisplay,EGLSurface,int w,int h){
    if(!running||w<320||h<240)return;
    auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT)return;
    auto old=chosen.exchange(ctx);
    if(old!=ctx){
        unsigned mask=0;
        for(unsigned i=0;i<4;++i)if((installedMask.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==targets[i])mask|=1u<<i;
        if((installedMask.load()&0x1F0u)&&reinterpret_cast<void*>(eglGetProcAddress("glEnable"))==targets[4]&&reinterpret_cast<void*>(eglGetProcAddress("glDisable"))==targets[5])mask|=0x1F0u;
        verifiedMask=mask;verify_catalog();revision++;
    }
    reset_cache();
    ownerTid=thisTid;
    int mode=get_screen();screen=mode;
    record_world(mode,(applied.load()?1u:0u)|(appliedCaps.load()?2u:0u)|((balanced.load()&&(applied.load()||appliedCaps.load()))?4u:0u));
    if(mode!=lastScreen){screenChanges++;lastScreen=mode;__android_log_print(ANDROID_LOG_INFO,"Osmium","screen=%d",mode);}
    if(mode==World){worldFrames++;opened=false;manualOpen=false;drawnAt=0;return;}
    if(mode!=Pause&&!manualOpen){opened=false;drawnAt=0;return;}
    if(mode==Unknown){opened=false;manualOpen=false;drawnAt=0;return;}
    if(!inputReady||broken)return;
    auto previous=ImGui::GetCurrentContext();
    struct Guard{ImGuiContext* prev;Guard(ImGuiContext* p):prev(p){ownDraw=true;}~Guard(){ImGui::SetCurrentContext(prev);ownDraw=false;reset_cache();}} guard(previous);
    if(gui&&guiOwner!=ctx){broken=true;opened=false;drawnAt=0;return;}
    if(!gui){
        auto ver=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(!ver||!std::strstr(ver,"OpenGL ES 3"))return;
        gui=ImGui::CreateContext();guiOwner=ctx;ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;color_style();
        backend=ImGui_ImplOpenGL3_Init("#version 300 es");if(!backend){broken=true;return;}
    }
    ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();
    io.DisplaySize={float(w),float(h)};io.DisplayFramebufferScale={1,1};io.DeltaTime=1.f/60.f;
    io.FontGlobalScale=std::clamp(h/320.f,1.f,2.8f);
    {std::lock_guard lock(touchLock);
        for(auto e:events){io.AddMousePosEvent(e.x,e.y);if(e.action==0||e.action==1||e.action==3){if(e.action==3)io.AddMousePosEvent(-10000,-10000);io.AddMouseButtonEvent(0,e.action==0);}}
        events.clear();
    }
    ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
    if(opened)panel(float(w),float(h));else render_button(float(w),float(h),mode);
    ImGui::Render();
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));
    drawnAt=ms();uiFrames.fetch_add(1,std::memory_order_relaxed);
}
void configure_path(const std::filesystem::path& root){
    if(root.empty())return;
    settingsPath=root/"options.cfg";
    // Deliberately start OFF in a test build; store the last applied choices as
    // a reproducible record rather than silently enabling experimental hooks.
    savedGeneration=0;settingsGeneration=0;settingsWriteFailed=false;
}
void persist_settings(){
    unsigned gen=settingsGeneration.load();if(gen==savedGeneration||settingsPath.empty())return;
    bool s=applied.load(),c=appliedCaps.load(),b=balanced.load();
    if(gen!=settingsGeneration.load())return;
    std::error_code ec;std::filesystem::create_directories(settingsPath.parent_path(),ec);
    auto tmp=settingsPath;tmp+=".tmp";std::ofstream f(tmp,std::ios::trunc);
    if(!ec&&f){f<<"schema=3\nstate="<<s<<"\ncapabilities="<<c<<"\nbalanced="<<b<<"\n";f.close();if(f)std::filesystem::rename(tmp,settingsPath,ec);else ec=std::make_error_code(std::errc::io_error);}
    else ec=std::make_error_code(std::errc::io_error);
    settingsWriteFailed=bool(ec);if(!ec)savedGeneration=gen;
}
std::string diagnostics(){
    std::ostringstream s;s<<" screen="<<screen.load()<<" input="<<inputReady.load()<<" ui_drawn="<<(ms()-drawnAt.load()<500)
    <<" screen_flags="<<screenFlags.load()<<" screen_changes="<<screenChanges.load()<<" ui_frames="<<uiFrames.load()<<" apply_events="<<applyChanges.load()
    <<" settings_applied="<<applied.load()<<" capability_applied="<<appliedCaps.load()<<" balanced_audit="<<balanced.load()<<" render_tid="<<ownerTid.load()<<" state_hooks="<<installedMask.load()<<" verified_hooks="<<verifiedMask.load()
    <<" state_forwarded="<<forwarded.load()<<" state_skipped="<<skipped.load()<<" state_audit_mismatch="<<mismatches.load()
    <<" world_frames="<<worldFrames.load()<<" quarantine_mask="<<quarantined.load()<<" live_optimizations="<<(screen==World&&(((applied?15u:0u)|(appliedCaps?0x1F0u:0u))&verifiedMask.load()&~quarantined.load())!=0);
    s<<" settings_saved="<<savedGeneration<<" settings_generation="<<settingsGeneration.load()<<" settings_write_failed="<<settingsWriteFailed.load();
    s<<metric_report()<<catalog_report();
    for(unsigned i=0;i<slotStats.size();++i){auto& x=slotStats[i];s<<" "<<slotNames[i]<<"_off="<<x.off.load()<<" "<<slotNames[i]<<"_on="<<x.on.load()<<" "<<slotNames[i]<<"_forward="<<x.pass.load()<<" "<<slotNames[i]<<"_skip="<<x.skip.load()<<" "<<slotNames[i]<<"_audit="<<x.audit.load()<<" "<<slotNames[i]<<"_mismatch="<<x.bad.load();}
    return s.str();
}
}
