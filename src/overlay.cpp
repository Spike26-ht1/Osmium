#include "overlay.hpp"
#include "fox_asset.hpp"
#include "osmium_font_data.h"
#include <fstream>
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
bool draftL=false,draftD=true,draftF=false;
int draftCorner=0,draftCap=0;bool draftDetailed=false,draftStats=false;int draftPause=0,draftScale=100,draftDistance=0,draftMsaa=0,draftLeaves=-1;bool draftPacing=false,draftCuller=false,draftReuse=false;unsigned draftLive=0;int draftParticle=0,draftUpscale=0,draftEntity=0;float uiScale=1.f;std::string feedback,description;
bool isPause(){return pauseQuery&&pauseQuery(nullptr,nullptr);}
bool isWorld(){return hud&&hud(nullptr,nullptr)&&!isPause();}
void log(const char* s){osmium::android::log_line(root,s);}
void open(){draftV=overlay_vsync();draftA=overlay_anisotropy();draftL=overlay_lighter();draftD=overlay_diagnostics();draftF=overlay_fps();draftCorner=overlay_corner();pt=overlay_pt();draftCap=overlay_cap();draftDetailed=overlay_detailed();draftPause=overlay_pause_cap();draftStats=overlay_frame_stats();draftScale=overlay_ui_scale();draftPacing=overlay_pacing();draftDistance=overlay_native_distance();draftMsaa=overlay_native_msaa();draftLeaves=overlay_native_leaves();draftCuller=overlay_chunk_culler();draftParticle=overlay_particle_percent();draftUpscale=overlay_upscale_percent();draftEntity=overlay_entity_radius();draftReuse=overlay_buffer_reuse();draftLive=overlay_live_mask();feedback.clear();opened=true;}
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
void explain(const char* en,const char* br){if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)||ImGui::IsItemActivated())description=tr(en,br);}
void disabled(const char* name){ImGui::BeginDisabled();bool off=false;ImGui::Checkbox(name,&off);ImGui::EndDisabled();explain("Not implemented","Nao implementado");}
void style(float scale){
 ImGui::GetStyle()=ImGuiStyle();ImGui::StyleColorsDark();auto& s=ImGui::GetStyle();
 s.WindowRounding=24;s.ChildRounding=20;s.FrameRounding=16;s.PopupRounding=18;s.GrabRounding=15;s.WindowBorderSize=2;s.ChildBorderSize=0;s.FrameBorderSize=0;
 s.WindowPadding={14,14};s.FramePadding={12,9};s.ItemSpacing={10,9};s.ItemInnerSpacing={8,6};s.TouchExtraPadding={2,2};s.ScrollbarSize=12;
 s.Colors[ImGuiCol_WindowBg]={.065f,.06f,.08f,1};s.Colors[ImGuiCol_ChildBg]={.105f,.10f,.13f,1};s.Colors[ImGuiCol_Border]={.19f,.18f,.23f,1};
 s.Colors[ImGuiCol_Button]={.22f,.19f,.29f,1};s.Colors[ImGuiCol_ButtonHovered]={.31f,.26f,.40f,1};s.Colors[ImGuiCol_ButtonActive]={.39f,.32f,.50f,1};
 s.Colors[ImGuiCol_Header]={.29f,.24f,.40f,1};s.Colors[ImGuiCol_HeaderHovered]={.34f,.28f,.46f,1};s.Colors[ImGuiCol_HeaderActive]={.39f,.32f,.50f,1};
 s.Colors[ImGuiCol_CheckMark]={.82f,.74f,1.f,1};s.Colors[ImGuiCol_FrameBg]={.17f,.16f,.21f,1};s.Colors[ImGuiCol_Text]={.94f,.92f,.96f,1};
 s.ScaleAllSizes(scale);
}
void fox(float size){
 auto pos=ImGui::GetCursorScreenPos();auto* dl=ImGui::GetWindowDrawList();float cell=size/8;
 for(int y=0;y<8;++y)for(int x=0;x<8;++x){unsigned c=fox_pixels[y*8+x];dl->AddRectFilled({pos.x+x*cell,pos.y+y*cell},{pos.x+(x+1)*cell,pos.y+(y+1)*cell},IM_COL32((c>>16)&255,(c>>8)&255,c&255,255));}
 ImGui::Dummy({size,size});
}
void panel(float w,float h){
 ImGui::SetNextWindowPos({w*.025f,h*.035f},ImGuiCond_Always);ImGui::SetNextWindowSize({w*.95f,h*.93f},ImGuiCond_Always);
 ImGui::Begin("##Osmium",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);
 float avail=ImGui::GetContentRegionAvail().x;
 float side=avail*.25f;
 float body=std::max(50.f,ImGui::GetContentRegionAvail().y-ImGui::GetFrameHeightWithSpacing()*3.4f);
 ImGui::BeginChild("nav",{side,body},true);
 fox(36*uiScale);ImGui::SameLine();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Osmium");ImGui::TextDisabled("1.0 | Client Test 14");ImGui::Separator();
 const char* names[]={tr("General","Geral"),tr("Quality","Qualidade"),tr("Performance","Desempenho"),tr("Particles","Particulas"),tr("Advanced","Avancado"),tr("About","Sobre")};
 for(int i=0;i<6;++i){if(ImGui::Selectable(names[i],tab==i,0,{0,ImGui::GetFrameHeight()+2*uiScale})){tab=i;description.clear();}}
 if(ImGui::Button(pt?"EN":"PT")){pt=!pt;description.clear();}
 ImGui::EndChild();ImGui::SameLine();
 ImGui::BeginChild("options",{0,body},true);
 ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x*.48f);
 if(tab==0){
 const char* choices[]={tr("Native","Nativo"),"OFF","ON"};int v=draftV+1;
 ImGui::BeginDisabled(!(overlay_hook_mask()&2));if(ImGui::Combo("VSync",&v,choices,3))draftV=v-1;ImGui::EndDisabled();explain("Apply at next selected EGL presentation; driver limits apply. Native may require restart.","Aplica na proxima apresentacao EGL; limites do driver. Nativo pode exigir reinicio.");
 ImGui::Checkbox(tr("Show FPS","Mostrar FPS"),&draftF);explain("Successful swap rate, not displayed refresh rate.","Taxa de apresentacoes EGL, nao taxa de exibicao.");
 const char* positions[]={tr("Top left","Superior esquerdo"),tr("Top right","Superior direito"),tr("Bottom left","Inferior esquerdo"),tr("Bottom right","Inferior direito")};
 ImGui::Combo(tr("FPS position","Posicao do FPS"),&draftCorner,positions,4);explain("Choose HUD corner.","Escolha o canto do contador.");
 const char* limits[]={tr("Native","Nativo"),"30","45","60","90","120"};int caps[]={0,30,45,60,90,120};int ci=0;for(int i=0;i<6;++i)if(draftCap==caps[i])ci=i;
 if(ImGui::Combo(tr("FPS limit","Limite de FPS"),&ci,limits,6))draftCap=caps[ci];explain("Limits selected EGL presentation rate; may interact with VSync.","Limita a taxa de apresentacao EGL; pode interagir com VSync.");
 ImGui::Text("%s: %d",tr("Applied interval","Intervalo aplicado"),overlay_effective_interval());
 const char* sizes[]={"85%","100%","115%","130%"};int scales[]={85,100,115,130};int si=1;for(int i=0;i<4;++i)if(draftScale==scales[i])si=i;
 if(ImGui::Combo(tr("GUI scale","Escala da GUI"),&si,sizes,4))draftScale=scales[si];explain("Apply to resize the Osmium menu.","Aplique para redimensionar o menu.");
 const char* rd[]={tr("Keep game","Manter jogo"),"5","6","8","10","12"};int rv[]={0,5,6,8,10,12};int ri=0;for(int i=0;i<6;++i)if(rv[i]==draftDistance)ri=i;
 ImGui::BeginDisabled(!(overlay_native_mask()&1));if(ImGui::Combo(tr("Render distance","Distancia de renderizacao"),&ri,rd,6))draftDistance=rv[ri];ImGui::EndDisabled();
 explain("Live setter unresolved; blocked.","Setter em tempo real nao resolvido.");
 }else if(tab==1){
 const char* vals[]={tr("Native","Nativo"),"1x","2x","4x","8x","16x"};int caps[]={0,1,2,4,8,16};int idx=0;for(int i=0;i<6;++i)if(caps[i]==draftA)idx=i;
 ImGui::BeginDisabled(!(overlay_hook_mask()&1020));if(ImGui::Combo(tr("Anisotropy cap","Limite anisotropico"),&idx,vals,6))draftA=caps[idx];explain("Caps new texture and sampler requests; reload assets to test.","Limita novas chamadas de textura e sampler; recarregue os recursos.");
 ImGui::Checkbox(tr("Lighter mipmap filter","Filtro mipmap leve"),&draftL);explain("Replaces trilinear minification with bilinear nearest mip level on new requests.","Troca filtro trilinear por bilinear no nivel mip mais proximo em novas chamadas.");ImGui::EndDisabled();
 // The former blocked Render Scale row duplicated the native percentage control.
 const char* up[]={tr("Native","Nativo"),"75%","50%"};int uv[]={0,75,50};int ui=draftUpscale==75?1:draftUpscale==50?2:0;
 ImGui::BeginDisabled(!overlay_upscale_available());if(ImGui::Combo(tr("Render scale / Upscaling","Escala de renderizacao / Upscaling"),&ui,up,3))draftUpscale=uv[ui];ImGui::EndDisabled();explain("Experimental: caps supported native scale on the next game graphics option event. Does not force an unsupported mode.","Experimental: limita escala nativa suportada no proximo evento grafico do jogo. Nao forca modo incompativel.");ImGui::TextWrapped("%s",overlay_resolution_summary().c_str());
 ImGui::TextWrapped("%s: %d%% | %s",tr("Native forwarded scale","Escala encaminhada"),overlay_scale_effective(),overlay_scale_pending()?tr("Pending native event","Evento nativo pendente"):tr("Event received","Evento recebido"));
 const char* ma[]={tr("Keep game","Manter jogo"),"1x","2x","4x"};int mv[]={0,1,2,4};int mi=0;for(int i=0;i<4;++i)if(mv[i]==draftMsaa)mi=i;
 ImGui::BeginDisabled(!(overlay_native_mask()&2));if(ImGui::Combo("MSAA",&mi,ma,4))draftMsaa=mv[mi];ImGui::EndDisabled();explain("Live render target recreation unresolved.","Recriacao de render targets ainda nao resolvida.");
 }else if(tab==2){
 const char* pauses[]={tr("Native","Nativo"),"15","30","45"};int pv[]={0,15,30,45};int pi=0;for(int i=0;i<4;++i)if(draftPause==pv[i])pi=i;
 if(ImGui::Combo(tr("Pause FPS limit","FPS na pausa"),&pi,pauses,4))draftPause=pv[pi];explain("Reduces presentation frequency while paused; gameplay cap restored on resume.","Reduz apresentacoes durante a pausa; restaura o limite ao voltar.");
 ImGui::Text("%s: %d",tr("Active cap","Limite ativo"),overlay_active_cap());
 ImGui::Checkbox("Frame pacing",&draftPacing);explain("Experimental fixed cadence with the configured FPS cap; no effect without a cap.","Cadencia experimental com limite FPS; sem efeito sem limite.");
 const char* leaves[]={tr("Keep game","Manter jogo"),tr("Opaque","Opacas"),tr("Transparent","Transparentes")};int li=draftLeaves+1;
 ImGui::BeginDisabled(!(overlay_native_mask()&4));if(ImGui::Combo("Fast Leaves",&li,leaves,3))draftLeaves=li-1;ImGui::EndDisabled();explain("Live leaf rebuild unresolved; blocked.","Reconstrucao de folhas em tempo real nao resolvida.");const char* ec[]={tr("Native","Nativo"),"24 blocks","48 blocks"};int ev[]={0,24,48};int ei=draftEntity==24?1:draftEntity==48?2:0;ImGui::BeginDisabled(!overlay_entity_available());if(ImGui::Combo("Entity Culling",&ei,ec,3))draftEntity=ev[ei];ImGui::EndDisabled();explain("Experimental passive animal render-pass culling. Preserves actor state updates and special passes.","Descarte experimental de passes graficos de animais passivos. Preserva atualizacoes da entidade e passes especiais.");ImGui::BeginDisabled(!overlay_culler_available());ImGui::Checkbox("Native Chunk Culling",&draftCuller);ImGui::EndDisabled();explain("Native 26.70 perspective selector. Applies at next native selection; object verified.","Seletor nativo 26.70. Aplica na proxima selecao nativa; objeto verificado.");ImGui::BeginDisabled(!overlay_buffer_available());ImGui::Checkbox("Buffer Lifecycle Trace",&draftReuse);ImGui::EndDisabled();explain("Read-only upload and mapping telemetry. Reuse stays blocked.","Diagnostico de uploads e mapeamentos. Reuso permanece bloqueado.");disabled("Buffer Reuse");
 const char* labels[]={tr("Depth state cache","Cache de profundidade"),tr("Face state cache","Cache de faces"),tr("Capability cache","Cache de estados GL"),tr("Geometry: single-instance draw","Geometria: instancia unica"),tr("Viewport cache","Cache de viewport"),tr("Scissor cache","Cache de recorte"),tr("Color mask cache","Cache de mascara de cor"),tr("Blend function cache","Cache de mistura")};
 const char* descEn[]={"Suppresses redundant depth mask and depth function calls.","Suppresses redundant front and cull face mode calls.","Suppresses repeated depth/cull/stencil/dither/polygon offset toggles.","Routes indexed and non-indexed single-instance triangles to equivalent direct draws; experimental.","Checks and skips identical viewport state.","Checks and skips identical scissor box.","Checks identical color write masks, including indexed state.","Checks identical blend factors, including indexed state."};
 const char* descPt[]={"Evita chamadas repetidas de mascara e funcao de profundidade.","Evita chamadas repetidas de orientacao e descarte de faces.","Evita repeticoes de estados de profundidade, faces, stencil, dither e offset.","Roteia triangulos de uma instancia, indexados ou nao, para desenho direto; experimental.","Verifica e evita viewport identico.","Verifica e evita recorte identico.","Verifica mascaras de escrita de cor, inclusive indexadas.","Verifica fatores de mistura, inclusive indexados."};
 for(unsigned i=0;i<8;++i){unsigned bit=1u<<i;bool on=(draftLive&bit)!=0;ImGui::BeginDisabled(!(overlay_live_available()&bit));if(ImGui::Checkbox(labels[i],&on)){if(on)draftLive|=bit;else draftLive&=~bit;}ImGui::EndDisabled();explain(descEn[i],descPt[i]);}
 }
 else if(tab==3){const char* values[]={tr("Native","Nativo"),"25 blocks","50 blocks"};int v[]={0,25,50};int i=draftParticle==25?1:draftParticle==50?2:0;
 ImGui::BeginDisabled(!overlay_particles_available());if(ImGui::Combo(tr("Particle Distance","Distancia de particulas"),&i,values,3))draftParticle=v[i];ImGui::EndDisabled();explain("Legacy skips distant draws. Modern: omits verified distant quads when builder format is initialized, otherwise raster reduction.","Legado: descarta desenho distante. Moderno: omite quads validados quando formato iniciado, senao reduz rasterizacao.");}
 else if(tab==4){ImGui::Checkbox(tr("Frame-time statistics","Estatisticas de quadros"),&draftStats);explain("Measures swap intervals, P50/P95/P99, up to 240 recent samples.","Mede intervalos EGL P50/P95/P99, ate 240 amostras.");ImGui::Checkbox(tr("Detailed performance HUD","HUD de desempenho detalhado"),&draftDetailed);explain("Requires Show FPS enabled. RSS and threads sampled every 3 seconds.","Requer Mostrar FPS. RAM e threads medidas a cada 3 segundos.");ImGui::Checkbox(tr("Diagnostic logging","Registro de diagnostico"),&draftD);ImGui::Text("Swap rate: %.1f/s",rate.load());ImGui::TextWrapped("%s",root.c_str());static std::string info;static long long updated=0;if(ms()-updated>=1000){info=overlay_metrics();updated=ms();}ImGui::TextWrapped("%s",info.c_str());}
 else{ImGui::TextUnformatted("Osmium 1.0");ImGui::TextUnformatted("Android ARM64 / OpenGL ES");ImGui::TextUnformatted("by Spike26");ImGui::TextUnformatted("Qyocontage credit");ImGui::TextWrapped("%s",tr("Independent Bedrock performance mod. Sodium-inspired.","Mod independente para Bedrock. Inspirado no Sodium."));}
 ImGui::PopItemWidth();
 ImGui::Separator();ImGui::TextWrapped("%s",description.empty()?tr("Select an option for details.","Selecione uma opcao para detalhes."):description.c_str());
 ImGui::EndChild();
 float bw=std::min(avail*.27f,210.f*uiScale);float x=ImGui::GetWindowContentRegionMax().x-bw;
 ImGui::SetCursorPosX(x);
 if(ImGui::Button(tr("Refresh","Atualizar"),{bw,0})){if(overlay_refresh()){open();feedback=tr("Reloaded saved settings","Configuracoes recarregadas");}else feedback=tr("Read failed","Falha na leitura");}
 ImGui::SetCursorPosX(x);if(ImGui::Button(tr("Apply","Aplicar"),{bw,0})){bool ok=overlay_apply(draftV,draftA,draftL,draftD,draftF,draftCorner,pt,draftCap,draftDetailed,draftPause,draftStats,draftScale,draftPacing,draftDistance,draftMsaa,draftLeaves,draftCuller,draftParticle,draftReuse,draftLive,draftUpscale,draftEntity);feedback=ok?tr("Saved; native settings may await game events","Salvo; opcoes nativas podem aguardar eventos"):tr("Save failed","Falha ao salvar");}
 ImGui::SetCursorPosX(x);if(ImGui::Button(tr("Done","Concluir"),{bw,0}))opened=false;
 if(!feedback.empty()){ImGui::SetCursorPos({ImGui::GetStyle().WindowPadding.x,ImGui::GetWindowHeight()-ImGui::GetFrameHeight()*2});ImGui::PushTextWrapPos(x-ImGui::GetStyle().ItemSpacing.x);ImGui::TextWrapped("%s",feedback.c_str());ImGui::PopTextWrapPos();}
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
bool overlay_paused(){return enabled&&ready&&isPause();}
bool overlay_world(){return enabled&&ready&&!isPause()&&isWorld();}
void overlay_frame(EGLDisplay d,EGLSurface s){
 if(!enabled||!ready||broken)return;
 bool p=isPause();bool world=isWorld();if(!p){opened=false;open_requested=false;drawn=0;if(!world||!overlay_fps())return;}
 char thread[16]{};prctl(PR_GET_NAME,thread,0,0,0);if(!std::strcmp(thread,"RenderThread"))return;
 auto ctx=eglGetCurrentContext();if(ctx==EGL_NO_CONTEXT||eglGetCurrentSurface(EGL_DRAW)!=s)return;
 EGLint w=0,h=0;if(!eglQuerySurface(d,s,EGL_WIDTH,&w)||!eglQuerySurface(d,s,EGL_HEIGHT,&h)||w<320||h<240)return;
 std::lock_guard g(renderLock);
 auto prev=ImGui::GetCurrentContext();
 if(gui&&ctx!=owner){log("menu context changed; ignoring alternate context");return;}
 if(!gui){auto v=reinterpret_cast<const char*>(glGetString(GL_VERSION));if(!v||!std::strstr(v,"OpenGL ES 3"))return;
 gui=ImGui::CreateContext();owner=ctx;ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;
 ImFontConfig fontCfg;fontCfg.FontDataOwnedByAtlas=false;fontCfg.OversampleH=1;fontCfg.OversampleV=1;fontCfg.PixelSnapH=true;
 io.FontDefault=io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(osmium_font_data),sizeof(osmium_font_data),30.f,&fontCfg,io.Fonts->GetGlyphRangesDefault());
 if(!io.FontDefault)io.FontDefault=io.Fonts->AddFontDefault();
 log("Monocraft font configured");
 style(1.f);
 if(!ImGui_ImplOpenGL3_Init("#version 300 es")){broken=true;ImGui::SetCurrentContext(prev);log("menu GLES init failed");return;}log("menu GLES initialized");}
 ImGui::SetCurrentContext(gui);auto& io=ImGui::GetIO();io.DisplaySize={float(w),float(h)};io.DisplayFramebufferScale={1,1};io.DeltaTime=1.f/60.f;uiScale=std::clamp(h/720.f*overlay_ui_scale()/100.f,.55f,2.7f);io.FontGlobalScale=uiScale;style(uiScale);
 {std::lock_guard l(lock);for(auto e:events){io.AddMousePosEvent(e.x,e.y);if(e.action==3)io.AddMousePosEvent(-10000,-10000);if(e.action!=2)io.AddMouseButtonEvent(0,e.action==0);}events.clear();}
 ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
 if(p&&open_requested.exchange(false)){open();log("menu opened");}
 if(p&&opened)panel(w,h);
 else if(p){float u=uiScale;Rect r{w-220*u-18*u,h-64*u-18*u,220*u,64*u};ImGui::SetNextWindowPos({r.x,r.y});ImGui::SetNextWindowSize({r.w,r.h});ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});ImGui::Begin("##entry",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);ImGui::Button("Osmium",{r.w,r.h});ImGui::End();ImGui::PopStyleVar();{std::lock_guard l(lock);entry=r;}}
 else{int pos=overlay_corner();bool right=pos%2,bottom=pos>=2;ImGui::SetNextWindowPos({right?w-12.f:12.f,bottom?h-12.f:12.f},ImGuiCond_Always,{right?1.f:0.f,bottom?1.f:0.f});ImGui::Begin("##fps",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);ImGui::Text("%.1f FPS (swap)",rate.load());if(overlay_detailed()){
 double value=rate.load();if(value>0)ImGui::Text("%.1f ms (mean interval)",1000.0/value);
 auto rss=overlay_rss();auto threads=overlay_threads();
 if(rss>=0)ImGui::Text("RAM RSS: %.1f MiB",rss/1024.0);else ImGui::TextUnformatted("RAM RSS: --");
 if(threads>=0)ImGui::Text("Threads: %lld",threads);
 ImGui::Text("VSync interval: %d | Cap: %d",overlay_effective_interval(),overlay_cap());
 ImGui::Text("Hooks: 0x%X",overlay_hook_mask());
 if(overlay_frame_stats()){if(overlay_frame_samples()>0)ImGui::Text("P50 %.1f | P95 %.1f | P99 %.1f ms",overlay_p50(),overlay_p95(),overlay_p99());else ImGui::TextUnformatted("Frame statistics: collecting");}
 }ImGui::End();overlay_hud_draw();}
 ImGui::Render();GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));ImGui::SetCurrentContext(prev);
 if(p){if(!drawn.exchange(ms()))log("pause menu draw submitted");}
}
