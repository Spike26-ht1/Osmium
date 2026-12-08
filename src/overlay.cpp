#include "overlay.hpp"
#include "platform/storage.h"
#include <pl/legacy/LegacyInput.h>
#include <GLES3/gl3.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <dlfcn.h>
#include <atomic>
#include <mutex>
#include <vector>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <sys/prctl.h>
namespace {
using Clock=std::chrono::steady_clock;
long long ms(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
using Query=jboolean(*)(JNIEnv*,jclass);
Query hud=nullptr,pauseQuery=nullptr,menu=nullptr;
std::atomic<bool> enabled{false},opened{false},ready{false};
std::atomic<long long> drawn{0};
std::atomic<double> rate{0};
std::mutex lock,renderLock;
std::filesystem::path root;
struct Rect{float x=0,y=0,w=0,h=0;bool contains(float a,float b)const{return a>=x&&a<=x+w&&b>=y&&b<=y+h;}};
Rect entry;
struct Touch{float x,y;int action;};
std::vector<Touch> events;
int captured=-1;bool entryTouch=false;
ImGuiContext* gui=nullptr;EGLContext owner=EGL_NO_CONTEXT;
bool broken=false,callbacks=false,pt=false,showFps=false;
std::atomic<bool> open_requested{false};
int corner=0,tab=0,selected=0,draftV=-1,draftA=0;
bool draftL=false,draftD=true;
bool isPause(){return pauseQuery&&pauseQuery(nullptr,nullptr);}
bool isWorld(){return hud&&hud(nullptr,nullptr)&&!isPause();}
void log(const char* s){osmium::android::log_line(root,s);}
void open(){draftV=overlay_vsync();draftA=overlay_anisotropy();draftL=overlay_lighter();draftD=overlay_diagnostics();opened=true;}
bool touch(int action,int pointer,float x,float y){
 if(!enabled)return false;
 std::lock_guard l(lock);
 bool fresh=ms()-drawn.load()<500;
 if(action==0||action==5){
 if(captured!=-1||!fresh||!isPause())return false;
 if(!opened&&!entry.contains(x,y))return false;
 captured=pointer;entryTouch=!opened;
 if(!entryTouch&&events.size()<120)events.push_back({x,y,0});
 return true;}
 if(pointer!=captured)return false;
 if(action==1||action==6||action==3){
 if(entryTouch){if(action!=3&&fresh&&isPause()&&entry.contains(x,y)){open_requested=true;events.clear();}}
 else if(events.size()<128)events.push_back({x,y,action==3?3:1});
 captured=-1;entryTouch=false;return true;}
 if(!entryTouch&&action==2&&events.size()<120)events.push_back({x,y,2});return true;
}
bool key(int code,unsigned int,bool down){
 if(!enabled)return false;
 if(code==138&&isPause()){if(!down){std::lock_guard l(lock);if(opened)opened=false;else open_requested=true;}return true;}
 if(opened&&(code==4||code==111)){if(!down)opened=false;return true;}return false;
}
const char* tr(const char* en,const char* br){return pt?br:en;}
void disabled(const char* name){ImGui::BeginDisabled();bool off=false;ImGui::Checkbox(name,&off);ImGui::EndDisabled();ImGui::SameLine();ImGui::TextDisabled("%s",tr("Unavailable","Indisponivel"));}
void panel(float w,float h){
 ImGui::SetNextWindowPos({w*.05f,h*.06f},ImGuiCond_Always);ImGui::SetNextWindowSize({w*.90f,h*.88f},ImGuiCond_Always);
 ImGui::Begin("OSMIUM 1.0",nullptr,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings);
 if(ImGui::Button(pt?"EN":"PT"))pt=!pt;
 ImGui::SameLine();ImGui::TextUnformatted(tr("Video settings","Configuracoes de video"));
 const char* names[]={tr("General","Geral"),tr("Quality","Qualidade"),tr("Performance","Desempenho"),tr("Advanced","Avancado")};
 for(int i=0;i<4;++i){if(i)ImGui::SameLine();if(ImGui::Button(names[i])){tab=i;selected=0;}}
 ImGui::Separator();ImGui::BeginChild("options",{0,-ImGui::GetFrameHeightWithSpacing()*3},true);
 if(tab==0){
 const char* choices[]={tr("Native","Nativo"),"OFF","ON"};int v=draftV+1;
 ImGui::BeginDisabled(!(overlay_hook_mask()&2));if(ImGui::Combo("VSync",&v,choices,3))draftV=v-1;ImGui::EndDisabled();
 ImGui::Checkbox(tr("Show FPS","Mostrar FPS"),&showFps);
 const char* positions[]={tr("Top left","Superior esquerdo"),tr("Top right","Superior direito"),tr("Bottom left","Inferior esquerdo"),tr("Bottom right","Inferior direito")};
 ImGui::Combo(tr("FPS position","Posicao do FPS"),&corner,positions,4);
 disabled(tr("Render distance","Distancia de renderizacao"));disabled(tr("FPS limit","Limite de FPS"));
 }else if(tab==1){
 const char* vals[]={"Native","1x","2x","4x","8x","16x"};int caps[]={0,1,2,4,8,16};int idx=0;for(int i=0;i<6;++i)if(caps[i]==draftA)idx=i;
 ImGui::BeginDisabled(!(overlay_hook_mask()&12));if(ImGui::Combo(tr("Anisotropy cap","Limite anisotropico"),&idx,vals,6))draftA=caps[idx];
 ImGui::Checkbox(tr("Lighter mipmap filter","Filtro mipmap leve"),&draftL);ImGui::EndDisabled();
 disabled(tr("Render scale","Escala de renderizacao"));disabled("Upscaling");disabled("MSAA");
 }else if(tab==2){disabled("Frame pacing");disabled("Fast Leaves");disabled("Entity Culling");disabled("Chunk Culling");disabled("Buffer Reuse");}
 else{ImGui::Checkbox(tr("Diagnostic logging","Registro de diagnostico"),&draftD);ImGui::Text("Swap rate: %.1f/s",rate.load());ImGui::TextWrapped("%s",root.c_str());auto info=overlay_metrics();ImGui::TextWrapped("%s",info.c_str());}
 ImGui::EndChild();
 ImGui::TextWrapped("%s",tab==0?tr("Swap interval depends on driver. FPS is measured swap rate.","VSync depende do driver. FPS mede apresentacoes."):tab==1?tr("Texture changes trade visual quality for possible lower cost.","Filtros podem reduzir qualidade e custo."):tab==2?tr("Locked: not implemented.","Bloqueado: nao implementado."):tr("Logs record measured events.","Logs registram eventos medidos."));
 if(ImGui::Button(tr("Apply","Aplicar"))){overlay_apply(draftV,draftA,draftL,draftD);log("menu apply");}
 ImGui::SameLine();if(ImGui::Button(tr("Done","Concluir")))opened=false;
 ImGui::End();
}
}
void overlay_install(void* runtime,const std::filesystem::path& path){
 root=path;
 auto sym=[&](const char* name){auto p=dlsym(RTLD_DEFAULT,name);return p?p:(runtime?dlsym(runtime,name):nullptr);};
 hud=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsHudScreenOpen"));
 pauseQuery=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsPauseMenuOpen"));
 menu=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsShowingMenu"));
 auto input=reinterpret_cast<PreloaderInput_Interface*(*)()>(sym("GetPreloaderInput"));
 if(input&&!callbacks){auto p=input();if(p&&p->RegisterTouchCallback&&p->RegisterKeyEventCallback){p->RegisterTouchCallback(touch);p->RegisterKeyEventCallback(key);callbacks=true;}}
 ready=callbacks&&pauseQuery&&hud;log(ready?"menu input and screen routes resolved":"menu unavailable: input or screen exports missing");
}
void overlay_enable(bool b){enabled=b;if(!b){opened=false;open_requested=false;drawn=0;}}
void overlay_rate(double r){rate=r;}
void overlay_frame(EGLDisplay d,EGLSurface s){
 if(!enabled||!ready||broken)return;
 bool p=isPause();bool world=isWorld();if(!p){opened=false;open_requested=false;drawn=0;if(!world||!showFps)return;}
 char thread[16]{};prctl(PR_GET_NAME,thread,0,0,0);if(!std::strcmp(thread,"RenderThread"))return;
 auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT||eglGetCurrentSurface(EGL_DRAW)!=s)return;
 EGLint w=0,h=0;if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<320||h<240)return;
 std::lock_guard g(renderLock);
 auto prev=ImGui::GetCurrentContext();
 if(gui&&ctx!=owner){log("menu context changed; ignoring alternate context");return;}
 if(!gui){auto v=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(!v||!std::strstr(v,"OpenGL ES 3"))return;
 gui=ImGui::CreateContext();owner=ctx;ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;ImGui::StyleColorsDark();
 if(!ImGui_ImplOpenGL3_Init("#version 300 es")){broken=true;ImGui::SetCurrentContext(prev);log("menu GLES init failed");return;}log("menu GLES initialized");}
 ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.DisplaySize={float(w),float(h)};io.DisplayFramebufferScale={1,1};io.DeltaTime=1.f/60.f;io.FontGlobalScale=std::clamp(h/450.f,.85f,2.3f);
 {std::lock_guard l(lock);for(auto e:events){io.AddMousePosEvent(e.x,e.y);if(e.action==3)io.AddMousePosEvent(-10000,-10000);if(e.action!=2)io.AddMouseButtonEvent(0,e.action==0);}events.clear();}
 ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
 if(p&&open_requested.exchange(false)){open();log("menu opened");}
 if(p&&opened)panel(w,h);
 else if(p){float u=std::clamp(h/720.f,.7f,2.f);Rect r{w-230*u-12*u,h-44*u-12*u,230*u,44*u};ImGui::SetNextWindowPos({r.x,r.y});ImGui::SetNextWindowSize({r.w,r.h});ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});ImGui::Begin("##entry",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);ImGui::Button("Osmium - Options",{r.w,r.h});ImGui::End();ImGui::PopStyleVar();{std::lock_guard l(lock);entry=r;}}
 else{bool right=corner%2,bottom=corner>=2;ImGui::SetNextWindowPos({right?w-12.f:12.f,bottom?h-12.f:12.f},ImGuiCond_Always,{right?1.f:0.f,bottom?1.f:0.f});ImGui::Begin("##fps",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);ImGui::Text("%.1f FPS (swap)",rate.load());ImGui::End();}
 ImGui::Render();GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));ImGui::SetCurrentContext(prev);
 if(p){if(!drawn.exchange(ms()))log("pause menu draw submitted");}
}
