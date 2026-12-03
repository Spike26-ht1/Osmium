#include "menu.h"
#include "storage.h"
#include "osmium/engine.h"
#include "osmium/selftest.h"
#include <pl/ModMenu.hpp>
#include <pl/Input.hpp>
#include <pl/memory/Hook.hpp>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <android/log.h>
#include <sys/prctl.h>
#include <dlfcn.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>
// Optional runtime imports: absent APIs do not prevent the diagnostic mod loading.
namespace pl::modmenu {
[[gnu::weak]] bool registerModule(const ModuleInfo&);
[[gnu::weak]] void unregisterModule(std::string_view);
[[gnu::weak]] bool registerButton(const ButtonInfo&);
[[gnu::weak]] void unregisterButton(std::string_view);
}
namespace pl::input {
[[gnu::weak]] void registerTouchCallback(TouchCallback);
[[gnu::weak]] void registerKeyCallback(KeyCallback);
[[gnu::weak]] void registerTextInputCallback(TextInputCallback);
}
namespace pl::memory {
[[gnu::weak]] int hook(FuncPtr,FuncPtr,FuncPtr*,HookPriority);
[[gnu::weak]] bool unhook(FuncPtr,FuncPtr);
}
namespace osmium::android {
namespace {
using Clock=std::chrono::steady_clock;
long long tick(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
constexpr auto module="osmium.settings";
constexpr auto button="osmium.open";
std::atomic<bool> active=false,open=false,drawn=false;
std::atomic<long long> openTime=0,lastDraw=0;
std::atomic<uint32_t> requested=OSMIUM_ALL,budget=4*1024*1024;
std::atomic<bool> automatic=true;
std::mutex inputLock,drawLock,settingsLock;
std::filesystem::path root;
uint32_t testMask=0;
bool registered=false,registeredButton=false,callbacks=false;
struct Point{float x,y;int action;};
std::vector<Point> input;
int pointer=-1;
std::vector<int> gamePointers;
bool mouseDown=false;
using Swap=EGLBoolean(*)(EGLDisplay,EGLSurface);
using Damage=EGLBoolean(*)(EGLDisplay,EGLSurface,const EGLint*,EGLint);
Swap original=nullptr;Damage originalKhr=nullptr,originalExt=nullptr;
void* target=nullptr;void* targetKhr=nullptr;void* targetExt=nullptr;
bool hooked=false;
thread_local bool presenting=false;
ImGuiContext* gui=nullptr;
EGLContext owner=EGL_NO_CONTEXT;
long long largest=0,lastSurface=0;
bool broken=false;
void save(){
    std::lock_guard lock(settingsLock);
    if(root.empty())return;
    std::error_code ec;std::filesystem::create_directories(root,ec);if(ec)return;
    auto temp=root/"options.tmp";
    std::ofstream f(temp,std::ios::trunc);
    f<<requested.load()<<' '<<budget.load()<<' '<<automatic.load()<<'\n';
    f.close();if(f)std::filesystem::rename(temp,root/"options.cfg",ec);
}
void load(){
    std::lock_guard lock(settingsLock);
    std::ifstream f(root/"options.cfg");
    uint32_t mask=0,bytes=0;int autoMode=0;
    if(f>>mask>>bytes>>autoMode && !(mask&~uint32_t(OSMIUM_ALL)) && bytes<=64*1024*1024 && (autoMode==0||autoMode==1)){
        requested=mask;budget=bytes;automatic=autoMode!=0;
    }
}
void close(){open=false;drawn=false;}
void show(){
    if(!active||!hooked)return;
    {std::lock_guard l(inputLock);input.clear();pointer=-1;}
    drawn=false;openTime=tick();open=true;
}
bool touch(const pl::input::TouchEvent& e){
    if(!active)return false;
    if(open && ((!drawn&&tick()-openTime.load()>1800)||(drawn&&tick()-lastDraw.load()>1800)))close();
    std::lock_guard l(inputLock);
    const bool down=e.action==0||e.action==5,up=e.action==1||e.action==6||e.action==3;
    if(e.action==0)gamePointers.clear();
    auto it=std::find(gamePointers.begin(),gamePointers.end(),e.pointerId);
    if(it!=gamePointers.end()){if(up)gamePointers.erase(it);return false;}
    if(!open){
        if(e.pointerId==pointer){if(up)pointer=-1;return true;}
        if(down)gamePointers.push_back(e.pointerId);
        return false;
    }
    if(!drawn)return false;
    if(down&&pointer==-1){pointer=e.pointerId;if(input.size()<128)input.push_back({e.x,e.y,0});}
    else if(pointer==e.pointerId){
        if(input.size()<128)input.push_back({e.x,e.y,up?1:2});
        if(up)pointer=-1;
    }
    return true;
}
bool key(const pl::input::KeyEvent& e){
    if(!active)return false;
    if(e.keyCode==138){if(!e.isKeyDown){if(open)close();else show();}return true;}
    if(open&&(e.keyCode==4||e.keyCode==111)){if(!e.isKeyDown)close();return true;}
    return false;
}
void option(const char* label,uint32_t bit){
    bool on=(requested.load()&bit)!=0;
    if(ImGui::Checkbox(label,&on)){if(on)requested.fetch_or(bit);else requested.fetch_and(~bit);save();}
}
void panel(float w,float h){
    ImGui::SetNextWindowPos(ImVec2(w*.5f,h*.5f),ImGuiCond_Always,ImVec2(.5f,.5f));
    ImGui::SetNextWindowSize(ImVec2(w*.88f,h*.86f),ImGuiCond_Always);
    ImGui::Begin("OSMIUM  1.0  |  PERFORMANCE",nullptr,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);
    if(ImGui::BeginTabBar("osmium-tabs")){
        if(ImGui::BeginTabItem("Performance")){
            ImGui::TextDisabled("Requested options - game integration pending");
            option("Terrain visibility",OSMIUM_VISIBILITY);
            option("Memory reuse",OSMIUM_SCRATCH);
            option("Task priority",OSMIUM_PRIORITY);
            option("Frame profiling",OSMIUM_FRAME_PROFILE);
            bool a=automatic.load();
            if(ImGui::Checkbox("Automatic memory budget",&a)){automatic=a;save();}
            if(!a){int mib=int(budget.load()/(1024*1024));if(ImGui::SliderInt("Scratch MiB",&mib,1,64)){budget=uint32_t(mib)*1024*1024;save();}}
            if(ImGui::Button("Restore defaults")){requested=OSMIUM_ALL;automatic=true;budget=4*1024*1024;save();}
            ImGui::EndTabItem();
        }
        if(ImGui::BeginTabItem("Diagnostics")){
            ImGui::Text("Self-test mask: %u / 15",testMask);
            ImGui::Text("Requested: 0x%X | Live: 0x0",requested.load());
            ImGui::TextUnformatted("GLES menu: active");
            ImGui::TextUnformatted("RenderDragon optimization hooks: not active");
            if(ImGui::Button("Run engine self-tests")){testMask=osmium_selftest();log_line(root, testMask==15?"menu selftest=15":"menu selftest failed");}
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::Separator();
    if(ImGui::Button("Done",ImVec2(ImGui::GetContentRegionAvail().x,0)))close();
    ImGui::End();
}
void render(EGLDisplay d,EGLSurface s){
    if(!active||!open)return;
    char thread[16]{};prctl(PR_GET_NAME,thread,0,0,0);
    if(std::strcmp(thread,"RenderThread")==0)return;
    auto ctx=eglGetCurrentContext();
    if(ctx==EGL_NO_CONTEXT||eglGetCurrentSurface(EGL_DRAW)!=s)return;
    EGLint w=0,h=0;if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<320||h<240)return;
    std::lock_guard l(drawLock);
    if(!active||!open||broken)return;
    const auto area=static_cast<long long>(w)*h;
    if(tick()-lastSurface>1500)largest=0;
    if(area<largest*9/10)return;
    largest=std::max(largest,area);lastSurface=tick();
    auto prev=ImGui::GetCurrentContext();
    if(gui&&ctx!=owner){broken=true;close();log_line(root,"GLES context changed; menu disabled until restart");return;}
    if(!gui){
        auto gl=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if(!gl||std::strstr(gl,"OpenGL ES 3")==nullptr){close();log_line(root,"GLES3 context required");return;}
        gui=ImGui::CreateContext();owner=ctx;ImGui::SetCurrentContext(gui);
        auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;
        io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;
        ImGui::StyleColorsDark();
        auto& style=ImGui::GetStyle();style.WindowRounding=7;style.FrameRounding=4;
        style.Colors[ImGuiCol_CheckMark]=ImVec4(1,.55f,.15f,1);
        style.Colors[ImGuiCol_ButtonActive]=ImVec4(.85f,.32f,.08f,1);
        if(!ImGui_ImplOpenGL3_Init("#version 300 es")){
            ImGui::DestroyContext(gui);gui=nullptr;broken=true;close();ImGui::SetCurrentContext(prev);return;
        }
        log_line(root,"Osmium custom menu GLES3 initialized");
    }
    ImGui::SetCurrentContext(gui);
    auto& io=ImGui::GetIO();io.DisplaySize=ImVec2(float(w),float(h));io.DisplayFramebufferScale=ImVec2(1,1);
    io.DeltaTime=std::clamp(float(tick()-lastDraw.load())/1000.f,.001f,.1f);
    io.FontGlobalScale=std::clamp(float(h)/360.f,1.f,2.6f);
    {std::lock_guard q(inputLock);
        if(!drawn&&mouseDown){io.AddMouseButtonEvent(0,false);mouseDown=false;}
        for(auto& p:input){io.AddMousePosEvent(p.x,p.y);if(p.action==0||p.action==1){mouseDown=p.action==0;io.AddMouseButtonEvent(0,mouseDown);}}
        input.clear();
    }
    ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();panel(float(w),float(h));ImGui::Render();
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));
    ImGui::SetCurrentContext(prev);
    lastDraw=tick();drawn=open.load();
}
template<class F,class... A>EGLBoolean present(F fn,EGLDisplay d,EGLSurface s,A... a){
    if(!fn)return EGL_FALSE;
    if(presenting)return fn(d,s,a...);
    presenting=true;
    try{render(d,s);}catch(...){close();__android_log_print(ANDROID_LOG_ERROR,"Osmium","Menu draw failed");}
    auto result=fn(d,s,a...);presenting=false;return result;
}
EGLBoolean swap(EGLDisplay d,EGLSurface s){return present(original,d,s);}
EGLBoolean khr(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(originalKhr,d,s,r,n);}
EGLBoolean ext(EGLDisplay d,EGLSurface s,const EGLint* r,EGLint n){return present(originalExt,d,s,r,n);}
template<class F>bool install(void* lib,const char* sym,F detour,F& orig,void*& addr){
    addr=dlsym(lib,sym);if(!addr)return false;
    if(pl::memory::hook(addr,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),pl::memory::HookPriority::Normal)!=0||!orig){addr=nullptr;return false;}return true;
}
}
bool install_menu(const std::string& id,const std::filesystem::path& path,uint32_t tests){
    root=path;testMask=tests;load();save();active=true;
    if(!pl::modmenu::registerModule||!pl::modmenu::unregisterModule){
        log_line(root,"Preloader ModMenu runtime exports unavailable");return false;
    }
    if(!hooked&&pl::memory::hook&&pl::input::registerTouchCallback&&pl::input::registerKeyCallback){
        if(auto lib=dlopen("libEGL.so",RTLD_NOW|RTLD_NOLOAD)){
            bool basic=install(lib,"eglSwapBuffers",&swap,original,target);
            bool a=install(lib,"eglSwapBuffersWithDamageKHR",&khr,originalKhr,targetKhr);
            bool b=targetKhr!=dlsym(lib,"eglSwapBuffersWithDamageEXT")&&install(lib,"eglSwapBuffersWithDamageEXT",&ext,originalExt,targetExt);
            hooked=basic||a||b;dlclose(lib);
        }
        if(hooked&&!callbacks){pl::input::registerTouchCallback(touch);pl::input::registerKeyCallback(key);callbacks=true;}
    }
    pl::modmenu::ModuleInfo info{};
    info.moduleId=module;info.displayName="Osmium 1.0";info.description="Performance settings and diagnostics. Experimental; live optimizations disabled.";
    info.modId=id;info.defaultEnabled=true;
    using CT=pl::modmenu::ConfigType;
    info.configs={{"open","Open Osmium screen",CT::Toggle,"false","","",""},
        {"visibility","Terrain visibility",CT::Toggle,(requested&OSMIUM_VISIBILITY)?"true":"false","","",""},
        {"memory","Memory reuse",CT::Toggle,(requested&OSMIUM_SCRATCH)?"true":"false","","",""},
        {"priority","Task priority",CT::Toggle,(requested&OSMIUM_PRIORITY)?"true":"false","","",""},
        {"profile","Frame profiler",CT::Toggle,(requested&OSMIUM_FRAME_PROFILE)?"true":"false","","",""}};
    info.onToggle=[](std::string_view,bool enabled){if(!enabled)close();};
    info.onConfigChanged=[](std::string_view,std::string_view k,std::string_view v){
        if(!active)return;
        const bool yes=v=="true"||v=="1";
        if(k=="open"){if(yes)show();else close();return;}
        uint32_t bit=k=="visibility"?OSMIUM_VISIBILITY:k=="memory"?OSMIUM_SCRATCH:k=="priority"?OSMIUM_PRIORITY:k=="profile"?OSMIUM_FRAME_PROFILE:0u;
        if(bit){if(yes)requested.fetch_or(bit);else requested.fetch_and(~bit);save();}
    };
    registered=pl::modmenu::registerModule(info);
    // ButtonInfo grew in the launcher SDK revision used by OptLevi. Require
    // the newer input export as a conservative compatibility gate.
    if(registered&&hooked&&pl::modmenu::registerButton&&pl::modmenu::unregisterButton&&pl::input::registerTextInputCallback){
        pl::modmenu::ButtonInfo b{};b.buttonId=button;b.moduleId=module;b.modId=id;b.displayName="Osmium";b.label="OS";
        b.defaultVisible=false;b.behavior=pl::modmenu::ButtonBehavior::Click;
        b.onEvent=[](std::string_view,pl::modmenu::ButtonEvent ev,float){if(ev==pl::modmenu::ButtonEvent::Click){if(open)close();else show();}};
        registeredButton=pl::modmenu::registerButton(b);
    }
    std::ostringstream msg;msg<<"menu module="<<registered<<" egl_hook="<<hooked<<" optional_hud_button="<<registeredButton;
    log_line(root,msg.str().c_str());return registered;
}
void disable_menu(){
    active=false;close();
    if(registeredButton&&pl::modmenu::unregisterButton)pl::modmenu::unregisterButton(button);
    if(registered&&pl::modmenu::unregisterModule)pl::modmenu::unregisterModule(module);
    registeredButton=registered=false;
    // SDK input callbacks have no unregister. Keep process-lifetime hooks inert
    // while disabled, matching the loader's process-lifetime native library model.
}
}
