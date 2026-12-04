#include "live.h"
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
namespace osmium::live {
namespace {
using Clock=std::chrono::steady_clock;
long long ms(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
enum Screen{Unknown,MainCandidate,Pause,World,Other};
using Query=jboolean(*)(JNIEnv*,jclass);
Query hud=nullptr,pause=nullptr,menu=nullptr;
std::atomic<bool> running{false},opened{false},applied{false},seenWorld{false},inputReady{false};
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
bool draft=false;
int tab=1;
int lastScreen=Unknown;
bool callbacks=false;
void* runtime=nullptr;
struct Entry{bool known=false;unsigned value=0;unsigned hits=0;};
struct Cache{EGLContext ctx=EGL_NO_CONTEXT;unsigned rev=0;std::array<Entry,4> e{};};
thread_local Cache cache;
thread_local bool ownDraw=false;
using DepthMask=void(*)(GLboolean);
using EnumFn=void(*)(GLenum);
DepthMask depthMaskOriginal=nullptr;
EnumFn depthFuncOriginal=nullptr,cullOriginal=nullptr,frontOriginal=nullptr;
std::array<void*,4> targets{};
constexpr std::array<const char*,4> names={"glDepthMask","glDepthFunc","glCullFace","glFrontFace"};
constexpr std::array<GLenum,4> queries={GL_DEPTH_WRITEMASK,GL_DEPTH_FUNC,GL_CULL_FACE_MODE,GL_FRONT_FACE};
void reset_cache(){cache=Cache{};}
bool valid(unsigned i,unsigned v){
    if(i==0)return v==GL_FALSE||v==GL_TRUE;
    if(i==1)return v>=GL_NEVER&&v<=GL_ALWAYS;
    if(i==2)return v==GL_FRONT||v==GL_BACK||v==GL_FRONT_AND_BACK;
    return v==GL_CW||v==GL_CCW;
}
template<class F,class V>void state_call(unsigned i,F original,V value){
    if(!original)return;
    const auto v=static_cast<unsigned>(value);
    if(ownDraw||!running.load(std::memory_order_relaxed)||!applied.load(std::memory_order_relaxed)||screen.load(std::memory_order_relaxed)!=World||!(verifiedMask.load(std::memory_order_relaxed)&(1u<<i))||!valid(i,v)){
        cache.e[i].known=false;original(value);return;
    }
    auto ctx=eglGetCurrentContext();
    if(ctx==EGL_NO_CONTEXT||ctx!=chosen.load(std::memory_order_relaxed)){cache.e[i].known=false;original(value);return;}
    auto r=revision.load(std::memory_order_relaxed);
    if(cache.ctx!=ctx||cache.rev!=r){reset_cache();cache.ctx=ctx;cache.rev=r;}
    auto& e=cache.e[i];
    if(e.known&&e.value==v){
        // Verify every first duplicate and periodically thereafter. If the
        // driver exposes another mutation path, permanently fall back.
        if((e.hits++&63u)==0){
            GLint actual=-1;glGetIntegerv(queries[i],&actual);
            if(actual!=static_cast<GLint>(v)){
                mismatches++;verifiedMask.fetch_and(~(1u<<i));e.known=false;
                forwarded++;original(value);return;
            }
        }
        skipped++;return;
    }
    original(value);forwarded++;e={true,v,0};
}
void depth_mask(GLboolean v){state_call(0,depthMaskOriginal,v);}
void depth_func(GLenum v){state_call(1,depthFuncOriginal,v);}
void cull_face(GLenum v){state_call(2,cullOriginal,v);}
void front_face(GLenum v){state_call(3,frontOriginal,v);}
template<class F>bool hook_state(Hook h,void* address,F detour,F& original){
    return address&&h(address,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&original),200)==0&&original;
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
    if(h)seenWorld=true;
    if(p)return Pause;
    if(h&&!m)return World;
    if(!h&&m&&!seenWorld.load())return MainCandidate;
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
        if(now!=Pause&&now!=MainCandidate){opened=false;return false;}
        if(!opened&&!buttonRect.contains(x,y))return false;
        captured=pointer;downOnButton=!opened;
        if(!downOnButton)events.push_back({x,y,0});
        return true;
    }
    if(pointer!=captured)return false;
    if(action==1||action==6||action==3){
        if(downOnButton){
            if(action!=3&&fresh&&buttonRect.contains(x,y)&&(get_screen()==Pause||get_screen()==MainCandidate)){opened=true;events.clear();}
        }else if(events.size()<128)events.push_back({x,y,action==3?3:1});
        captured=-1;downOnButton=false;return true;
    }
    if(!downOnButton&&action==2&&events.size()<120)events.push_back({x,y,2});
    return true;
}
bool key(int code,unsigned int,bool down){
    if(!running)return false;
    if(opened&&(code==4||code==111)){if(!down)opened=false;return true;}
    return false;
}
void color_style(){
    ImGui::StyleColorsDark();
    auto& s=ImGui::GetStyle();
    s.WindowRounding=10;s.ChildRounding=6;s.FrameRounding=5;s.WindowBorderSize=1;
    s.Colors[ImGuiCol_WindowBg]=ImVec4(.12,.14,.15,1);
    s.Colors[ImGuiCol_ChildBg]=ImVec4(.16,.18,.19,1);
    s.Colors[ImGuiCol_Button]=ImVec4(.22,.24,.25,1);
    s.Colors[ImGuiCol_ButtonHovered]=ImVec4(.28,.38,.37,1);
    s.Colors[ImGuiCol_ButtonActive]=ImVec4(.30,.43,.41,1);
    s.Colors[ImGuiCol_CheckMark]=ImVec4(.55,.85,.65,1);
    s.Colors[ImGuiCol_Header]=ImVec4(.27,.38,.37,1);
}
void change(bool v){applied=v;revision++;reset_cache();}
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
        ImGui::Checkbox("GL State Reuse (experimental)",&draft);
        row("Chunk Optimization","Pending");
        row("Occlusion Culling","Pending");
        row("Buffer Reuse","Pending");
        row("Memory Pool","Pending");
        row("Thread Scheduling","Pending");
        row("Frame Pacing","Monitor");
        row("Performance Profile","Vanilla+");
    }
    if(tab==2){row("Visual quality","Vanilla");ImGui::TextWrapped("No changes to textures, distance, lighting or world geometry.");}
    if(tab==3){ImGui::TextWrapped("State reuse is limited to verified GLES entry points, world HUD and selected EGL context.");row("Active state cache",applied?"Requested":"OFF");}
    if(tab==4){
        auto s=osmium_frame_stats();ImGui::Text("Frame mean: %.2f ms | p99: %.2f ms",s.mean_ms,s.p99_ms);
        ImGui::Text("State hooks: 0x%X | verified: 0x%X",installedMask.load(),verifiedMask.load());
        ImGui::Text("Forwarded: %llu",static_cast<unsigned long long>(forwarded.load()));
        ImGui::Text("Skipped: %llu",static_cast<unsigned long long>(skipped.load()));
        ImGui::Text("Audit mismatches: %llu",static_cast<unsigned long long>(mismatches.load()));
        ImGui::Text("World frames: %llu",static_cast<unsigned long long>(worldFrames.load()));
    }
    ImGui::EndChild();ImGui::Separator();
    float each=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
    if(ImGui::Button("Reset",{each,0}))draft=false;
    ImGui::SameLine();if(ImGui::Button("Apply",{each,0}))change(draft);
    ImGui::SameLine();if(ImGui::Button("Done",{each,0})){draft=applied;opened=false;}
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
    for(unsigned i=0;i<4;++i)targets[i]=dlsym(lib,names[i]);
    unsigned mask=0;
    if(hook_state(h,targets[0],&depth_mask,depthMaskOriginal))mask|=1;
    if(hook_state(h,targets[1],&depth_func,depthFuncOriginal))mask|=2;
    if(hook_state(h,targets[2],&cull_face,cullOriginal))mask|=4;
    if(hook_state(h,targets[3],&front_face,frontOriginal))mask|=8;
    installedMask=mask;dlclose(lib);
}
void enable(){running=true;opened=false;applied=false;draft=false;seenWorld=false;screen=Unknown;revision++;}
void disable(){running=false;opened=false;applied=false;screen=Unknown;revision++;}
void frame(EGLDisplay,EGLSurface,int w,int h){
    if(!running||w<320||h<240)return;
    auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT)return;
    auto old=chosen.exchange(ctx);
    if(old!=ctx){
        unsigned mask=0;
        for(unsigned i=0;i<4;++i)if((installedMask.load()&(1u<<i))&&reinterpret_cast<void*>(eglGetProcAddress(names[i]))==targets[i])mask|=1u<<i;
        verifiedMask=mask;revision++;
    }
    reset_cache();
    int mode=get_screen();screen=mode;
    if(mode!=lastScreen){lastScreen=mode;__android_log_print(ANDROID_LOG_INFO,"Osmium","screen=%d",mode);}
    if(mode==World){worldFrames++;opened=false;drawnAt=0;return;}
    if(mode!=Pause&&mode!=MainCandidate){opened=false;drawnAt=0;return;}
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
    io.FontGlobalScale=std::clamp(h/420.f,1.f,2.5f);
    {std::lock_guard lock(touchLock);
        for(auto e:events){io.AddMousePosEvent(e.x,e.y);if(e.action==0||e.action==1||e.action==3){if(e.action==3)io.AddMousePosEvent(-10000,-10000);io.AddMouseButtonEvent(0,e.action==0);}}
        events.clear();
    }
    ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
    if(opened)panel(float(w),float(h));else render_button(float(w),float(h),mode);
    ImGui::Render();
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));
    drawnAt=ms();
}
std::string diagnostics(){
    std::ostringstream s;s<<" screen="<<screen.load()<<" input="<<inputReady.load()<<" ui_drawn="<<(ms()-drawnAt.load()<500)
    <<" settings_applied="<<applied.load()<<" state_hooks="<<installedMask.load()<<" verified_hooks="<<verifiedMask.load()
    <<" state_forwarded="<<forwarded.load()<<" state_skipped="<<skipped.load()<<" state_audit_mismatch="<<mismatches.load()
    <<" world_frames="<<worldFrames.load()<<" live_optimizations="<<(applied&&screen==World&&verifiedMask!=0);
    return s.str();
}
}
