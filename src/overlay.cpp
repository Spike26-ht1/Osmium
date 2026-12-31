#include "overlay.hpp"
#include "fox_asset.hpp"
#include "about_assets.hpp"
#include "render_scale.hpp"
#include "osmium_font_data.h"
#include <fstream>
#include "platform/storage.h"
#include "platform/culler.h"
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
std::atomic<unsigned> observed_screens{0};
std::atomic<uint64_t> f1_events{0};
std::atomic<bool> enabled{false},opened{false},ready{false};
std::atomic<long long> drawn{0};
std::atomic<double> rate{0};
std::mutex lock,renderLock;
struct Rect{float x=0,y=0,w=0,h=0;bool contains(float a,float b)const{return a>=x&&a<=x+w&&b>=y&&b<=y+h;}};
Rect entry;
struct Touch{float x,y;int action;};
std::vector<Touch> events;
int captured=-1;bool entryTouch=false;
ImGuiContext* gui=nullptr;EGLContext owner=EGL_NO_CONTEXT;
bool broken=false,callbacks=false,showFps=false;
std::atomic<bool> open_requested{false};
std::atomic<unsigned> queuedNativeMask{0};
std::atomic<int> queuedRenderScale{0}, queuedEntityShadows{1}, queuedFastLeaves{0};
std::atomic<int> queuedVSync{-1}, queuedFpsCorner{0}, queuedFpsCap{0}, queuedGuiScale{100};
std::atomic<int> queuedAnisotropy{0}, queuedPauseCap{0}, queuedEntityDistance{0}, queuedBeaconRadius{0};
std::atomic<int> queuedShowFps{0}, queuedLighterMipmap{0}, queuedEntityOcclusion{0}, queuedCaveCulling{0};
int corner=0,tab=0,selected=0,draftV=-1,draftA=0;
bool draftL=false,draftD=false,draftF=false,draftFbo=false;
int draftCorner=0,draftCap=0;bool draftDetailed=false,draftStats=false;int draftPause=0,draftScale=100,draftDistance=0,draftMsaa=0,draftLeaves=-1;bool draftPacing=false,draftCuller=false,draftReuse=false;int draftBeacon=0;bool draftFastLeaves=false,draftMesh=false,draftHudPerf=false;unsigned draftLive=0;int draftParticle=0,draftUpscale=0,draftEntity=0,draftBlock=0;bool draftShadows=true,draftOcclusion=false;float uiScale=1.f;std::string feedback;
bool isPause(){return pauseQuery&&pauseQuery(nullptr,nullptr);}
thread_local bool framePause=false,frameWorld=false;
void open(){draftV=overlay_vsync();draftA=overlay_anisotropy();draftL=overlay_lighter();draftD=overlay_diagnostics();draftFbo=osmium::phase::fbo_cache_requested();draftF=overlay_fps();draftCorner=overlay_corner();draftCap=overlay_cap();draftDetailed=overlay_detailed();draftPause=overlay_pause_cap();draftStats=overlay_frame_stats();draftScale=overlay_ui_scale();draftPacing=overlay_pacing();draftDistance=overlay_native_distance();draftMsaa=overlay_native_msaa();draftLeaves=overlay_native_leaves();draftCuller=overlay_chunk_culler();draftBeacon=overlay_beacon_radius();draftFastLeaves=overlay_fast_leaves();draftMesh=false;draftHudPerf=false;draftParticle=overlay_particle_percent();draftUpscale=overlay_upscale_percent();draftEntity=overlay_entity_radius();draftBlock=overlay_block_radius();draftShadows=overlay_entity_shadows();draftOcclusion=overlay_entity_occlusion();draftReuse=overlay_buffer_reuse();draftLive=overlay_live_mask();feedback.clear();opened=true;}
bool touch(int action,int pointer,float x,float y){
 std::lock_guard guard(lock);
 if(!enabled.load(std::memory_order_acquire)||!ready.load(std::memory_order_acquire))return false;
 if(opened.load(std::memory_order_acquire)){
  if(action==0&&captured<0)captured=pointer;
  if(captured!=pointer)return false;
  if(events.size()<64)events.push_back({x,y,action});
  if(action==1||action==3)captured=-1;
  return true;
 }
 if(action==0){
  if(!entry.contains(x,y))return false;
  captured=pointer;entryTouch=true;return true;
 }
 if(entryTouch&&pointer==captured){
  if(action==1){entryTouch=false;captured=-1;open_requested.store(true,std::memory_order_release);}
  else if(action==3){entryTouch=false;captured=-1;}
  return true;
 }
 return false;
}
bool key(int code,unsigned int,bool down){
 if(!enabled)return false;
 // Android KEYCODE_F1, observe release without consuming the game input.
 if(code==131&&!down)f1_events.fetch_add(1,std::memory_order_relaxed);
 return false;
}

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
void about_icon(const std::array<uint8_t,560>& asset,float size){
 auto pos=ImGui::GetCursorScreenPos();auto* dl=ImGui::GetWindowDrawList();const float step=size/32.f;
 for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;){
  unsigned c=osmium::about::pixel(asset,x,y),end=x+1;while(end<32&&osmium::about::pixel(asset,end,y)==c)++end;
  if(asset[c*3]||asset[c*3+1]||asset[c*3+2])dl->AddRectFilled({pos.x+x*step,pos.y+y*step},{pos.x+end*step,pos.y+(y+1)*step},IM_COL32(asset[c*3],asset[c*3+1],asset[c*3+2],255));
  x=end;
 }
 ImGui::Dummy({size,size});
}
void about_link(const std::array<uint8_t,560>& asset,const char* label,const char* button,const char* url){
 about_icon(asset,64*uiScale);ImGui::SameLine();ImGui::BeginGroup();
 ImGui::TextUnformatted(label);
 if(ImGui::Button(button))feedback=overlay_open_url(url)?"Link opened":"Unable to open link";
 ImGui::EndGroup();
}
void panel(float w,float h){
 ImGui::SetNextWindowPos({w*.025f,h*.035f},ImGuiCond_Always);ImGui::SetNextWindowSize({w*.95f,h*.93f},ImGuiCond_Always);
 ImGui::Begin("##Osmium",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);
 float avail=ImGui::GetContentRegionAvail().x;
 float side=avail*.25f;
 float body=std::max(50.f,ImGui::GetContentRegionAvail().y-ImGui::GetFrameHeightWithSpacing()*3.4f);
 ImGui::BeginChild("nav",{side,body},true);
 fox(36*uiScale);ImGui::SameLine();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted("Osmium");ImGui::TextDisabled("1.1.0-rc2");ImGui::Separator();
 const char* names[]={"General","Quality","Performance","Advanced","About"};
 for(int i=0;i<5;++i){if(ImGui::Selectable(names[i],tab==i,0,{0,ImGui::GetFrameHeight()+2*uiScale})){tab=i;}}

 ImGui::EndChild();ImGui::SameLine();
 ImGui::BeginChild("options",{0,body},true);
 ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x*.48f);
 if(tab==0){
 if(overlay_hook_mask()&2){const char* choices[]={"Native","OFF","ON"};int v=draftV+1;if(ImGui::Combo("VSync",&v,choices,3))draftV=v-1;}
 ImGui::Checkbox("Show FPS",&draftF);
 if(osmium::phase::shadows_available())ImGui::Checkbox("Entity Shadows",&draftShadows);else draftShadows=true;
 const char* positions[]={"Top left","Top right","Bottom left","Bottom right"};
 ImGui::Combo("FPS position",&draftCorner,positions,4);
 const char* limits[]={"Native","30","45","60","90","120"};int caps[]={0,30,45,60,90,120};int ci=0;for(int i=0;i<6;++i)if(draftCap==caps[i])ci=i;
 if(ImGui::Combo("FPS limit",&ci,limits,6))draftCap=caps[ci];
 const char* sizes[]={"85%","100%","115%","130%"};int scales[]={85,100,115,130};int si=1;for(int i=0;i<4;++i)if(draftScale==scales[i])si=i;
 if(ImGui::Combo("GUI scale",&si,sizes,4))draftScale=scales[si];
 }else if(tab==1){
 if(overlay_hook_mask()&1020){
  const char* vals[]={"Native","1x","2x","4x","8x","16x"};int caps[]={0,1,2,4,8,16};int idx=0;for(int i=0;i<6;++i)if(caps[i]==draftA)idx=i;
  if(ImGui::Combo("Anisotropy cap",&idx,vals,6))draftA=caps[idx];
  ImGui::Checkbox("Lighter mipmap filter",&draftL);
 }
 if(overlay_upscale_available()){
  const char* up[]={"100%","75%","66%","55%","50%","45%"};int ui=0;
  for(int i=0;i<6;++i)if(draftUpscale==osmium::render_scale_values[i])ui=i;
  if(ImGui::Combo("Render Scale",&ui,up,6))draftUpscale=osmium::render_scale_values[ui];
  if(overlay_scale_pending())ImGui::TextDisabled("Awaiting surface confirmation");
  else if(overlay_scale_effective()>0)ImGui::TextDisabled("Surface scale: %d%%",overlay_scale_effective());
 }
 }else if(tab==2){
 const char* pauses[]={"Native","15","30","45"};int pv[]={0,15,30,45};int pi=0;for(int i=0;i<4;++i)if(draftPause==pv[i])pi=i;
 if(ImGui::Combo("Dynamic FPS (pause)",&pi,pauses,4))draftPause=pv[pi];
 draftPacing=false;
 if(overlay_entity_available()&&osmium::phase::block_available()){
  const char* options[]={"Vanilla","48 blocks","24 blocks"};int idx=draftEntity==48?1:draftEntity==24?2:0;
  if(ImGui::Combo("Entity View Distance",&idx,options,3))draftEntity=idx==1?48:idx==2?24:0;
  ImGui::TextDisabled("Entities and block entities");
 }else draftEntity=0;
 if(osmium::phase::occlusion_available())ImGui::Checkbox("Entity + Block Entity Occlusion",&draftOcclusion);
 if(osmium::phase::mesh_available()){
  ImGui::Checkbox("Fast Leaves",&draftFastLeaves);
  ImGui::TextDisabled("Experimental: newly built chunks");
 }
 draftMesh=false;
 if(overlay_culler_available()){ImGui::Checkbox("Cave Culling (experimental)",&draftCuller);ImGui::TextDisabled("Occlusion only; protected camera modes unchanged");}else draftCuller=false;
 draftHudPerf=false;
 }else if(tab==3){
 if(overlay_beacon_available()){
  const char* choices[]={"Vanilla","16 blocks","32 blocks","48 blocks"};
  const int radii[]={0,16,32,48};
  int idx=draftBeacon==16?1:draftBeacon==32?2:draftBeacon==48?3:0;
  if(ImGui::Combo("Beacon Beam Distance",&idx,choices,4))draftBeacon=radii[idx];
 }
 draftParticle=0;
 draftStats=false;draftDetailed=false;draftD=false;
 ImGui::Separator();
 ImGui::Text("Entity hooks: %s",overlay_entity_available()?"ready":"unavailable");
 ImGui::Text("Block entity hooks: %s",osmium::phase::block_available()?"ready":"unavailable");
 ImGui::Text("AABB occlusion proof: %s",osmium::phase::occlusion_available()?"ready":"unavailable");
 ImGui::TextWrapped("%s","Async DDA: not connected. Native voxel snapshots and their cross-thread lifetime are not yet proven.");
 ImGui::TextWrapped("%s","Baked block entity batching: not implemented. Render buffers, materials and lighting invalidation still require native proof.");
 ImGui::TextWrapped("%s","Visual tick culling: not enabled. Physics and world simulation are never skipped.");
 ImGui::TextWrapped("%s","Release build: detailed diagnostics are disabled.");
 draftFbo=false;
 }else{
 ImGui::TextUnformatted("Osmium 1.1.0-rc2");
 ImGui::TextUnformatted("Minecraft Bedrock 26.71 / ARM64 / GLES");
 ImGui::TextUnformatted("MIT License");
 ImGui::Separator();
 about_link(osmium::about::spike,"Spike26 / @brspike26","TikTok",osmium::about::tiktok_url);
 about_link(osmium::about::community,"QYCottage","Discord",osmium::about::discord_url);

 }
 // Retired/unimplemented controls are not drawn or re-enabled on Apply.
 draftLive=0;draftReuse=false;draftDistance=0;draftMsaa=0;draftLeaves=-1;
 ImGui::PopItemWidth();
 ImGui::EndChild();
 float bw=std::min(avail*.27f,210.f*uiScale);float x=ImGui::GetWindowContentRegionMax().x-bw;
 ImGui::SetCursorPosX(x);
 if(ImGui::Button("Refresh",{bw,0})){if(overlay_refresh()){open();feedback="Reloaded saved settings";}else feedback="Read failed";}
 ImGui::SetCursorPosX(x);if(ImGui::Button("Apply",{bw,0})){bool ok=overlay_apply(draftV,draftA,draftL,draftD,draftF,draftCorner,false,draftCap,draftDetailed,draftPause,draftStats,draftScale,draftPacing,draftDistance,draftMsaa,draftLeaves,draftCuller,draftParticle,draftReuse,draftLive,draftUpscale,draftEntity,draftBeacon,draftShadows,draftOcclusion,draftFastLeaves,false,false );if(ok)osmium::phase::set_fbo_cache(draftFbo&&draftD);feedback=ok?"Saved":"Save failed";}
 ImGui::SetCursorPosX(x);if(ImGui::Button("Done",{bw,0}))opened=false;
 if(!feedback.empty()){ImGui::SetCursorPos({ImGui::GetStyle().WindowPadding.x,ImGui::GetWindowHeight()-ImGui::GetFrameHeight()*2});ImGui::PushTextWrapPos(x-ImGui::GetStyle().ItemSpacing.x);ImGui::TextWrapped("%s",feedback.c_str());ImGui::PopTextWrapPos();}
 ImGui::End();
}
}
void overlay_queue_native_option(unsigned option,int value) noexcept {
 auto set=[&](std::atomic<int>& target,unsigned bit){target.store(value,std::memory_order_release);queuedNativeMask.fetch_or(1u<<bit,std::memory_order_acq_rel);};
 switch(option){
 case 0: if(value!=0&&value!=75&&value!=66&&value!=55&&value!=50&&value!=45)return;set(queuedRenderScale,0);break;
 case 1: if(value!=0&&value!=1)return;set(queuedEntityShadows,1);break;
 case 2: if(value!=0&&value!=1)return;set(queuedFastLeaves,2);break;
 case 3: if(value < -1||value > 1)return;set(queuedVSync,3);break;
 case 4: if(value!=0&&value!=1)return;set(queuedShowFps,4);break;
 case 5: if(value<0||value>3)return;set(queuedFpsCorner,5);break;
 case 6: if(value!=0&&value!=30&&value!=45&&value!=60&&value!=90&&value!=120)return;set(queuedFpsCap,6);break;
 case 7: if(value!=85&&value!=100&&value!=115&&value!=130)return;set(queuedGuiScale,7);break;
 case 8: if(value!=0&&value!=1&&value!=2&&value!=4&&value!=8&&value!=16)return;set(queuedAnisotropy,8);break;
 case 9: if(value!=0&&value!=1)return;set(queuedLighterMipmap,9);break;
 case 10: if(value!=0&&value!=15&&value!=30&&value!=45)return;set(queuedPauseCap,10);break;
 case 11: if(value!=0&&value!=24&&value!=48)return;set(queuedEntityDistance,11);break;
 case 12: if(value!=0&&value!=1)return;set(queuedEntityOcclusion,12);break;
 case 13: if(value!=0&&value!=1)return;set(queuedCaveCulling,13);break;
 case 14: if(value!=0&&value!=16&&value!=32&&value!=48)return;set(queuedBeaconRadius,14);break;
 default: return;
 }
}
void overlay_install(void* runtime,const std::filesystem::path& path){
 (void)path;
 auto sym=[&](const char* name){auto p=dlsym(RTLD_DEFAULT,name);return p?p:(runtime?dlsym(runtime,name):nullptr);};
 hud=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsHudScreenOpen"));
 pauseQuery=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsPauseMenuOpen"));
 menu=reinterpret_cast<Query>(sym("Java_org_levimc_launcher_preloader_PreloaderInput_nativeIsShowingMenu"));
 auto input=reinterpret_cast<PreloaderInput_Interface*(*)()>(sym("GetPreloaderInput"));
 if(input&&!callbacks){auto p=input();if(p&&p->RegisterTouchCallback&&p->RegisterKeyEventCallback){p->RegisterTouchCallback(touch);p->RegisterKeyEventCallback(key);callbacks=true;}}
 {std::lock_guard guard(lock);if(events.capacity()<64)events.reserve(64);}
 ready=callbacks&&pauseQuery&&hud;
 if(ready)osmium::android::log_info("overlay initialized");
 else osmium::android::log_warn("overlay unavailable: required input or screen exports missing");
}
void overlay_enable(bool b){
 enabled.store(b,std::memory_order_release);
 if(!b){
  opened.store(false,std::memory_order_release);
  open_requested.store(false,std::memory_order_release);
  drawn.store(0,std::memory_order_relaxed);
  std::lock_guard guard(lock);
  events.clear();captured=-1;entryTouch=false;entry={};
 }
}
void overlay_rate(double r){rate=r;}
bool overlay_paused(){return enabled&&ready&&framePause;}
unsigned overlay_take_screens(){return observed_screens.exchange(0,std::memory_order_relaxed);}
bool overlay_world(){return enabled&&ready&&frameWorld;}
uint64_t overlay_f1_toggles(){return f1_events.load(std::memory_order_relaxed);}
void overlay_frame(EGLDisplay d,EGLSurface s){
 framePause=frameWorld=false;
 // Apply queued OreUI changes on the existing render-frame path.
 const unsigned pending=queuedNativeMask.exchange(0,std::memory_order_acq_rel);
 if(pending){
  const int vsync=(pending&(1u<<3))?queuedVSync.load(std::memory_order_acquire):overlay_vsync();
  const bool fps=(pending&(1u<<4))?queuedShowFps.load(std::memory_order_acquire)!=0:overlay_fps();
  const int corner=(pending&(1u<<5))?queuedFpsCorner.load(std::memory_order_acquire):overlay_corner();
  const int cap=(pending&(1u<<6))?queuedFpsCap.load(std::memory_order_acquire):overlay_cap();
  const int guiScale=(pending&(1u<<7))?queuedGuiScale.load(std::memory_order_acquire):overlay_ui_scale();
  const int anisotropy=(pending&(1u<<8))?queuedAnisotropy.load(std::memory_order_acquire):overlay_anisotropy();
  const bool lighter=(pending&(1u<<9))?queuedLighterMipmap.load(std::memory_order_acquire)!=0:overlay_lighter();
  const int pause=(pending&(1u<<10))?queuedPauseCap.load(std::memory_order_acquire):overlay_pause_cap();
  const int entity=(pending&(1u<<11))?queuedEntityDistance.load(std::memory_order_acquire):overlay_entity_radius();
  const bool occlusion=(pending&(1u<<12))?queuedEntityOcclusion.load(std::memory_order_acquire)!=0:overlay_entity_occlusion();
  const bool culler=(pending&(1u<<13))?queuedCaveCulling.load(std::memory_order_acquire)!=0:overlay_chunk_culler();
  const int beacon=(pending&(1u<<14))?queuedBeaconRadius.load(std::memory_order_acquire):overlay_beacon_radius();
  const int scale=(pending&(1u<<0))?queuedRenderScale.load(std::memory_order_acquire):overlay_upscale_percent();
  const bool shadows=(pending&(1u<<1))?queuedEntityShadows.load(std::memory_order_acquire)!=0:overlay_entity_shadows();
  const bool leaves=(pending&(1u<<2))?queuedFastLeaves.load(std::memory_order_acquire)!=0:overlay_fast_leaves();
  const bool saved=overlay_apply(vsync,anisotropy,lighter,overlay_diagnostics(),fps,corner,overlay_pt(),cap,
   overlay_detailed(),pause,overlay_frame_stats(),guiScale,overlay_pacing(),overlay_native_distance(),
   overlay_native_msaa(),overlay_native_leaves(),culler,overlay_particle_percent(),overlay_buffer_reuse(),
   overlay_live_mask(),scale,entity,beacon,shadows,occlusion,leaves,overlay_chunk_mesh(),overlay_hud_performance());
  osmium::android::log_info(saved?"native_settings_queue=applied":"native_settings_queue=save_failed");
 }
 if(!enabled.load(std::memory_order_acquire)||!ready.load(std::memory_order_acquire)||broken)return;
 const bool p=framePause=isPause();
 const bool world=frameWorld=!p&&hud&&hud(nullptr,nullptr);
 const unsigned seen=(p?2u:(world?1u:8u))|((p&&opened.load())?4u:0u);
 if((observed_screens.load(std::memory_order_relaxed)&seen)!=seen)observed_screens.fetch_or(seen,std::memory_order_relaxed);
 if(p){
  if(open_requested.exchange(false,std::memory_order_acq_rel))open();
 }else{
  // The test menu is intentionally available only from the pause screen.
  opened.store(false,std::memory_order_release);
  open_requested.store(false,std::memory_order_release);
  drawn=0;
 }
 if(!p&&(!world||!overlay_fps()))return;
 char thread[16]{};prctl(PR_GET_NAME,thread,0,0,0);
 if(!std::strcmp(thread,"RenderThread"))return;
 auto ctx=eglGetCurrentContext();
 if(ctx==EGL_NO_CONTEXT||eglGetCurrentSurface(EGL_DRAW)!=s)return;
 EGLint physical_w=0,physical_h=0;
 if(!eglQuerySurface(d,s,EGL_WIDTH,&physical_w)||!eglQuerySurface(d,s,EGL_HEIGHT,&physical_h)||
    physical_w<320||physical_h<240)return;
 std::lock_guard render_guard(renderLock);
 auto prev=ImGui::GetCurrentContext();
 if(gui&&ctx!=owner)return;
 if(!gui){
  const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
  if(!version||!std::strstr(version,"OpenGL ES 3"))return;
  gui=ImGui::CreateContext();owner=ctx;
  ImGui::SetCurrentContext(gui);
  auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;
  io.ConfigFlags|=ImGuiConfigFlags_IsTouchScreen;
  ImFontConfig fontCfg;fontCfg.FontDataOwnedByAtlas=false;fontCfg.OversampleH=1;
  fontCfg.OversampleV=1;fontCfg.PixelSnapH=true;
  io.FontDefault=io.Fonts->AddFontFromMemoryTTF(
   const_cast<unsigned char*>(osmium_font_data),sizeof(osmium_font_data),30.f,&fontCfg,
   io.Fonts->GetGlyphRangesDefault());
  if(!io.FontDefault)io.FontDefault=io.Fonts->AddFontDefault();
  style(1.f);
  if(!ImGui_ImplOpenGL3_Init("#version 300 es")){
   broken=true;ImGui::SetCurrentContext(prev);
   osmium::android::log_error("overlay GLES initialization failed");return;
  }
 }
 int logical_w=physical_w,logical_h=physical_h;
 osmium::phase::logical_ui_size(physical_w,physical_h,logical_w,logical_h);
 ImGui::SetCurrentContext(gui);
 auto& io=ImGui::GetIO();
 io.DisplaySize={float(logical_w),float(logical_h)};
 io.DisplayFramebufferScale={float(physical_w)/logical_w,float(physical_h)/logical_h};
 io.DeltaTime=1.f/60.f;
 uiScale=std::clamp(logical_h/720.f*overlay_ui_scale()/100.f,.55f,2.7f);
 io.FontGlobalScale=uiScale;
 static float last_style=-1.f;
 if(last_style!=uiScale){style(uiScale);last_style=uiScale;}
 {
  std::lock_guard input_guard(lock);
  for(const auto& e:events){
   io.AddMousePosEvent(e.action==3?-10000.f:e.x,e.action==3?-10000.f:e.y);
   if(e.action!=2)io.AddMouseButtonEvent(0,e.action==0);
  }
  events.clear();
 }
 ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
 if(p&&opened.load(std::memory_order_acquire))panel(logical_w,logical_h);
 else if(p){
  const float u=uiScale;
  Rect r{logical_w-220*u-18*u,logical_h-64*u-18*u,220*u,64*u};
  ImGui::SetNextWindowPos({r.x,r.y});ImGui::SetNextWindowSize({r.w,r.h});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
  ImGui::Begin("##entry",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|
   ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
  ImGui::Button("Osmium",{r.w,r.h});ImGui::End();ImGui::PopStyleVar();
  std::lock_guard input_guard(lock);entry=r;
 }else{
  const int position=overlay_corner();const bool right=position%2,bottom=position>=2;
  ImGui::SetNextWindowPos({right?logical_w-12.f:12.f,bottom?logical_h-12.f:12.f},
   ImGuiCond_Always,{right?1.f:0.f,bottom?1.f:0.f});
  ImGui::Begin("##fps",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|
   ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);
  ImGui::Text("%.1f FPS (swap)",rate.load());
  if(overlay_detailed()){
   const double value=rate.load();
   if(value>0)ImGui::Text("%.1f ms (mean interval)",1000.0/value);
   const auto rss=overlay_rss();const auto threads=overlay_threads();
   if(rss>=0)ImGui::Text("RAM RSS: %.1f MiB",rss/1024.0);
   else ImGui::TextUnformatted("RAM RSS: --");
   if(threads>=0)ImGui::Text("Threads: %lld",threads);
   ImGui::Text("VSync interval: %d | Cap: %d",overlay_effective_interval(),overlay_cap());
   ImGui::Text("Hooks: 0x%X",overlay_hook_mask());
   if(overlay_frame_stats()){
    if(overlay_frame_samples()>0)ImGui::Text("P50 %.1f | P95 %.1f | P99 %.1f ms",overlay_p50(),overlay_p95(),overlay_p99());
    else ImGui::TextUnformatted("Frame statistics: collecting");
   }
  }
  ImGui::End();overlay_hud_draw();
 }
 ImGui::Render();
 GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
 if(fbo!=0)glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
 ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
 if(fbo!=0)glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(fbo));
 ImGui::SetCurrentContext(prev);
 if(p)drawn=ms();
}
