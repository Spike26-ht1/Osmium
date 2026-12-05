#include "native_phase.h"
#include "ui_opt.h"
#include <EGL/egl.h>
#include <link.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <array>
#include <mutex>
#include <chrono>
#include <cstring>
#include <sstream>
#include <limits>
#include <string_view>
#include <vector>
namespace osmium::phase {
namespace {
using Clock=std::chrono::steady_clock;
using Render=void(*)(void*,void*,const void*);
using Update=bool(*)(void*,bool,bool);
using Player=void*(*)(void*);
using Removed=bool(*)(void*);
Render origOre=nullptr,origJson=nullptr,origStage=nullptr,origLevel=nullptr;
Update origUpdate=nullptr;Player player=nullptr;Removed removed=nullptr;
std::atomic<bool> active{false},attempted{false};
std::atomic<unsigned> sceneHooks{0},worldHooks{0};
std::array<std::atomic<unsigned>,2> nameHits{},typeHits{},tableHits{},methodHits{},proofHits{};
std::array<std::atomic<uint64_t>,2> sceneCalls{},sceneEgl{},sceneNs{};
std::atomic<uint64_t> stageCalls{0},stageEgl{0},levelCalls{0},levelEgl{0},updates{0},cameraGood{0},cameraBad{0},worldChanges{0};
thread_local Scene current=Scene::None;
struct FrameEvidence{uintptr_t token=0;unsigned mask=0;Clock::time_point at{};};
std::mutex frameMu;std::array<FrameEvidence,64> recent{};
std::atomic<uint64_t> frameTokens{0},frameSharedStageUi{0},frameSharedLevelUi{0},frameSharedOreJson{0},frameTokenBusy{0};
void observe_frame(const void* f,unsigned bit){
    if(!f)return;std::unique_lock lock(frameMu,std::try_to_lock);if(!lock.owns_lock()){++frameTokenBusy;return;}
    auto now=Clock::now();auto token=reinterpret_cast<uintptr_t>(f);auto& x=recent[(token>>4)&63u];
    if(x.token!=token||now-x.at>std::chrono::milliseconds(80)){x={token,0,now};++frameTokens;}
    unsigned prev=x.mask;x.mask|=bit;
    if((!(prev&1u)||!(prev&12u))&&(x.mask&1u)&&(x.mask&12u))++frameSharedStageUi;
    if((!(prev&2u)||!(prev&12u))&&(x.mask&2u)&&(x.mask&12u))++frameSharedLevelUi;
    if((prev&12u)!=12u&&(x.mask&12u)==12u)++frameSharedOreJson;
}
std::mutex cameraLock;
Camera copied{};Clock::time_point captured{};
uintptr_t lastLevel=0,lastDimension=0;
thread_local Clock::time_point lastAttempt{};
template<class T>bool read(const void* base,size_t off,T& out){
    uintptr_t a=reinterpret_cast<uintptr_t>(base)&0x00ffffffffffffffULL;
    if(!a||off>0x00ffffffffffffffULL-a||sizeof(T)>0x00ffffffffffffffULL-a-off)return false;
    iovec l{&out,sizeof(T)},r{reinterpret_cast<void*>(a+off),sizeof(T)};
#if defined(SYS_process_vm_readv)
    return syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)==static_cast<long>(sizeof(T));
#else
    return false;
#endif
}
void invalidate(){
    std::lock_guard lock(cameraLock);copied.valid=false;captured={};lastLevel=lastDimension=0;
}
bool update(void* client,bool a,bool b){
    if(!origUpdate)return false;
    bool result=origUpdate(client,a,b);
    if(!active.load(std::memory_order_relaxed))return result;
    updates.fetch_add(1,std::memory_order_relaxed);
    auto now=Clock::now();if(now-lastAttempt<std::chrono::milliseconds(100))return result;lastAttempt=now;
    // World camera ABI from the established OptLevi / Immersive Storms profile.
    // No native pointer is used outside this callback.
    void* p=client&&player?player(client):nullptr;
    void *level=nullptr,*dim=nullptr,*renderer=nullptr,*rp=nullptr,*rdim=nullptr,*state=nullptr;
    std::array<float,3> eye{},pos{};
    if(!p||!removed||removed(p)||!read(p,0x1f0,level)||!read(p,0x1e0,dim)||!level||!dim||
       !read(client,0x1b8,renderer)||!read(renderer,0x430,rp)||!read(rp,0x968,rdim)||rdim!=dim||
       !read(rp,0x614,eye)||!read(p,0x228,state)||!read(state,0,pos)||!valid_eye(eye,pos)){
        cameraBad.fetch_add(1,std::memory_order_relaxed);invalidate();return result;
    }
    {std::lock_guard lock(cameraLock);
        auto l=reinterpret_cast<uintptr_t>(level),d=reinterpret_cast<uintptr_t>(dim);
        if(l!=lastLevel||d!=lastDimension){++copied.generation;worldChanges++;lastLevel=l;lastDimension=d;}
        copied.eye=eye;copied.valid=true;captured=now;
    }
    cameraGood++;return result;
}
template<unsigned I>void render_scene(void* self,void* screen,const void* frame){
    auto f=I?origJson:origOre;if(!f)return;
    if(!active.load(std::memory_order_relaxed)){f(self,screen,frame);return;}
    auto previous=current;current=I?Scene::Json:Scene::Ore;observe_frame(frame,I?8u:4u);
    auto ctx=eglGetCurrentContext();sceneCalls[I]++;if(ctx!=EGL_NO_CONTEXT)sceneEgl[I]++;
    auto start=Clock::now();
    bool entered=uiopt::enter_scene(current,ctx);
    f(self,screen,frame);
    if(entered)uiopt::leave_scene(previous);
    current=previous;
    sceneNs[I].fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count()),std::memory_order_relaxed);
}
void stage(void* a,void* b,const void* c){
    if(!origStage)return;if(active){observe_frame(c,1u);stageCalls++;if(eglGetCurrentContext()!=EGL_NO_CONTEXT)stageEgl++;}origStage(a,b,c);
}
void level(void* a,void* b,const void* c){
    if(!origLevel)return;if(active){observe_frame(c,2u);levelCalls++;if(eglGetCurrentContext()!=EGL_NO_CONTEXT)levelEgl++;}origLevel(a,b,c);
}
struct Range {uintptr_t a=0;size_t n=0;};
bool contains(Range r,uintptr_t a,size_t n){return a>=r.a&&a-r.a<=r.n&&n<=r.n-(a-r.a);}
struct Image{
    uintptr_t base=0;std::vector<Range> ro,exec,readable;Range relro{};
    bool executable(uintptr_t a,size_t n=4)const{for(auto r:exec)if(contains(r,a,n))return true;return false;}
};
int inspect(dl_phdr_info* i,size_t,void* out){
    if(!i->dlpi_name)return 0;std::string_view name(i->dlpi_name);auto slash=name.find_last_of('/');
    if(name.substr(slash==std::string_view::npos?0:slash+1)!="libminecraftpe.so")return 0;
    auto& im=*static_cast<Image*>(out);im.base=i->dlpi_addr;
    for(unsigned k=0;k<i->dlpi_phnum;++k){
        const auto& p=i->dlpi_phdr[k];Range r{im.base+p.p_vaddr,size_t(p.p_filesz)};
        if(p.p_type==PT_GNU_RELRO)im.relro={r.a,size_t(p.p_memsz)};
        if(p.p_type!=PT_LOAD||!(p.p_flags&PF_R)||!r.n||r.n>512ull*1024*1024)continue;
        im.readable.push_back({r.a,size_t(p.p_memsz)});
        if(!(p.p_flags&PF_W))im.ro.push_back(r);
        if(p.p_flags&PF_X)im.exec.push_back(r);
    }
    bool ok=false;for(auto r:im.readable)if(contains(r,im.relro.a,im.relro.n))ok=true;
    if(!ok||im.relro.n>128ull*1024*1024||im.relro.a%8)im.relro={};
    return 1;
}
uintptr_t unique_string(const Image& im,const char* text,unsigned& count){
    uintptr_t result=0;size_t len=std::strlen(text)+1;
    for(auto r:im.ro){
        auto* p=reinterpret_cast<const char*>(r.a);size_t n=r.n;
        while(n>=len){
            auto* q=static_cast<const char*>(std::memchr(p,text[0],n-len+1));if(!q)break;
            if(!std::memcmp(q,text,len)){result=reinterpret_cast<uintptr_t>(q);if(++count>1)return 0;}
            size_t step=size_t(q-p)+1;p+=step;n-=step;
        }
    }
    return count==1?result:0;
}
uintptr_t word(Range r,size_t i){uintptr_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(r.a+i),8);return v;}
uintptr_t resolve_scene(const Image& im,unsigned id,const char* name,const char* method){
    unsigned names=0,methods=0,types=0,tables=0,proof=0;
    auto nameAt=unique_string(im,name,names),methodAt=unique_string(im,method,methods);
    nameHits[id]=names;methodHits[id]=methods;
    if(!nameAt||!methodAt||im.relro.n<8)return 0;
    // Archived 26.60-series ELF: both scene classes have render at primary
    // virtual slot 20. Require the method-name metadata reference in the
    // CURRENT executable as independent evidence; never copy its RVA.
    auto range=im.relro;uintptr_t type=0;std::vector<uintptr_t> metadata;
    for(size_t k=8;k+8<=range.n;k+=8){
        auto v=word(range,k);
        if(v==nameAt&&word(range,k-8)){type=range.a+k-8;++types;}
        if(v==methodAt&&metadata.size()<8)metadata.push_back(range.a+k-8);
    }
    typeHits[id]=types;
    if(types!=1||metadata.size()!=1)return 0;
    uintptr_t target=0;
    for(size_t k=8;k+22*8<=range.n;k+=8)if(word(range,k)==type&&word(range,k-8)==0){
        auto candidate=word(range,k+21*8);
        if(candidate%4||!im.executable(candidate,4))continue;
        ++tables;
        uint32_t first=0;std::memcpy(&first,reinterpret_cast<const void*>(candidate),4);
        if((first&0xffc003ffu)!=0xd10003ffu)continue;
        // Verified old render prologues begin with stack allocation, and the
        // logger's ADRP/ADD references the method metadata within 768 bytes.
        for(size_t j=0;j+8<=768&&im.executable(candidate+j,8);j+=4){
            uint32_t a=0,b=0;std::memcpy(&a,reinterpret_cast<const void*>(candidate+j),4);std::memcpy(&b,reinterpret_cast<const void*>(candidate+j+4),4);
            if(address_pair(candidate+j,a,b)==metadata[0]){++proof;target=candidate;break;}
        }
    }
    tableHits[id]=tables;proofHits[id]=proof;
    return tables==1&&proof==1?target:0;
}
template<class F>bool attach(Hook h,uintptr_t addr,F detour,F& orig){
    return addr&&h(reinterpret_cast<void*>(addr),reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),200)==0&&orig;
}
}
void install(Hook h,const std::string& build){
    if(!h||build!="e96ddd68541814923c35460f8b99f27a66c51232"||attempted.exchange(true))return;
    Image im;dl_iterate_phdr(inspect,&im);if(!im.base)return;
    auto at=[&](uintptr_t r){auto a=im.base+r;return im.executable(a)?a:uintptr_t(0);};
    // Exact target ID is the independently documented Gold Mine/OptLevi
    // 1.26.66.1 profile. The archived library is NOT used for these RVAs.
    unsigned wm=0;
    player=reinterpret_cast<Player>(at(0x09b7f7b0));removed=reinterpret_cast<Removed>(at(0x0fd9969c));
    if(player&&removed&&attach(h,at(0x09b7b418),update,origUpdate))wm|=1;
    if(attach(h,at(0x0ac18de8),stage,origStage))wm|=2;
    if(attach(h,at(0x0b7a3c80),level,origLevel))wm|=4;
    worldHooks=wm;
    auto a=resolve_scene(im,0,"N5OreUI5SceneE","virtual void OreUI::Scene::render(ScreenContext &, const FrameRenderObject &)");
    auto b=resolve_scene(im,1,"7UIScene","virtual void UIScene::render(ScreenContext &, const FrameRenderObject &)");
    unsigned mask=0;
    if(a&&a!=b&&a!=at(0x0ac18de8)&&a!=at(0x0b7a3c80)&&attach(h,a,render_scene<0>,origOre))mask|=1;
    if(b&&a!=b&&b!=at(0x0ac18de8)&&b!=at(0x0b7a3c80)&&attach(h,b,render_scene<1>,origJson))mask|=2;
    sceneHooks=mask;
}
void enable(){active=true;}
void disable(){active=false;invalidate();std::lock_guard lock(frameMu);recent={};}
unsigned scene_mask(){return sceneHooks.load(std::memory_order_relaxed);}
Scene scene(){return current;}
Camera camera(){std::lock_guard lock(cameraLock);auto c=copied;if(!c.valid||Clock::now()-captured>std::chrono::milliseconds(250))c.valid=false;return c;}
std::string diagnostics(){
    std::ostringstream o;o<<" native_world_hooks="<<worldHooks.load()<<" native_scene_hooks="<<sceneHooks.load()
       <<" native_client_updates="<<updates.load()<<" native_camera_samples="<<cameraGood.load()<<" native_camera_rejected="<<cameraBad.load()<<" native_camera_fresh="<<camera().valid<<" native_world_generations="<<worldChanges.load()
       <<" native_frame_tokens="<<frameTokens.load()<<" native_frame_stage_ui_matches="<<frameSharedStageUi.load()<<" native_frame_level_ui_matches="<<frameSharedLevelUi.load()<<" native_frame_ore_json_matches="<<frameSharedOreJson.load()<<" native_frame_token_busy="<<frameTokenBusy.load()<<" native_stage_calls="<<stageCalls.load()<<" native_stage_egl="<<stageEgl.load()<<" native_level_calls="<<levelCalls.load()<<" native_level_egl="<<levelEgl.load();
    for(unsigned i=0;i<2;++i){auto p=i?"json_scene":"ore_scene";o<<" "<<p<<"_name_matches="<<nameHits[i].load()<<" "<<p<<"_type_matches="<<typeHits[i].load()<<" "<<p<<"_table_matches="<<tableHits[i].load()<<" "<<p<<"_method_matches="<<methodHits[i].load()<<" "<<p<<"_proof="<<proofHits[i].load()<<" "<<p<<"_calls="<<sceneCalls[i].load()<<" "<<p<<"_egl="<<sceneEgl[i].load()<<" "<<p<<"_cpu_ms="<<sceneNs[i].load()/1000000.0;}
    return o.str();
}
}
