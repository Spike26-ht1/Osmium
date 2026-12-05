#include "native_phase.h"
#include "native_options_policy.h"
#include <fstream>
#include <system_error>
#include <algorithm>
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
using SelectCuller=void(*)(void*,uint8_t);
using ParseBool=void(*)(void*,const void*);
std::array<SelectCuller,2> origSelect{};
std::atomic<unsigned> cullerHookMask{0},cullerRoleProof{0};
std::array<std::atomic<uint64_t>,2> roleCalls{},roleRoutes{},roleVerified{};
std::atomic<bool> leafRestorePending{false},leafJournalFailed{false},leafMigrated{false};
std::atomic<uint64_t> leafRestored{0},leafRestoreAttempts{0},leafRestoreRejected{0};
ParseBool origParse=nullptr;
std::atomic<bool> nativeOptionActive{false},leafRequest{false},caveRequest{false},leafHook{false},caveHook{false},optionSaveFailed{false};
std::atomic<unsigned> selectorMatches{0},factoryProof{0},boolTableProof{0};
std::atomic<uint64_t> cullerCalls{0},cullerRequestedCalls{0},cullerRouted{0},cullerAlready{0},cullerPreserved{0},cullerPerspectiveVerified{0},cullerRoutedVerified{0},cullerAlreadyVerified{0},cullerResultRejected{0},leafParseCalls{0},leafMatched{0},leafReplaced{0},leafApplied{0},leafAlreadyOpaque{0},leafRejected{0};
std::array<std::atomic<uint64_t>,6> cullerModes{};
std::atomic<int> lastNativeMode{-1},lastRequestedMode{-1},lastActualMode{-1},lastLeafValue{-1};
std::atomic<bool> cullerQuarantine{false},leafQuarantine{false};
uintptr_t perspectiveTable=0,manhattanTable=0,boolTable=0;
std::mutex optionLock;
std::filesystem::path optionPath;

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
// No direct writes to native objects. The selector owns construction,
// destruction, synchronization, stored mode and visibility rebuilds.
template<unsigned I>void select_culler(void* self,uint8_t mode){
    auto original=origSelect[I];if(!original)return;
    if(!nativeOptionActive.load(std::memory_order_relaxed)){original(self,mode);return;}
    ++roleCalls[I];
    cullerCalls++;if(mode<cullerModes.size())cullerModes[mode]++;
    lastNativeMode=mode;
    bool requested=caveRequest.load(std::memory_order_relaxed);
    if(requested)cullerRequestedCalls++;
    auto effective=culler_mode(mode,requested,caveHook.load(std::memory_order_relaxed)&&!cullerQuarantine.load(std::memory_order_relaxed)&&self);
    if(requested&&mode==1)cullerAlready++;
    if(requested&&mode!=1&&effective==mode)cullerPreserved++;
    if(effective!=mode){cullerRouted++;roleRoutes[I]++;}
    lastRequestedMode=effective;
    original(self,effective);
    uint8_t actual=255;void* object=nullptr;uintptr_t table=0;
    if(self&&read(self,0x990,actual)&&read(self,0x980,object)&&object&&read(object,0,table)){
        lastActualMode=actual;
        if(actual==1&&table==perspectiveTable){cullerPerspectiveVerified++;if(effective!=mode){cullerRoutedVerified++;roleVerified[I]++;}else if(requested&&mode==1)cullerAlreadyVerified++;}
        // Native engine may refuse a change while a task runs or honor
        // its own override. Do not force a second change.
        if(effective!=mode&&actual==effective&&table!=perspectiveTable){
            cullerResultRejected++;cullerQuarantine=true;
        }else if(effective!=mode&&actual!=effective)cullerResultRejected++;
    }else if(effective!=mode)cullerResultRejected++;
}
bool short_string(const void* p,std::array<char,24>& out,std::size_t& n){
    std::array<unsigned char,24> b{};if(!read(p,0,b)||(b[0]&1))return false;
    n=b[0]>>1;if(n>22||b[n+1])return false;
    std::memcpy(out.data(),b.data()+1,n);return true;
}
bool local_string_abi(){
    static const bool verified=[](){
        if(sizeof(std::string)!=24)return false;
        std::string x="0";std::array<unsigned char,24> b{};
        std::memcpy(b.data(),&x,24);return b[0]==2&&b[1]=='0'&&!b[2];
    }();return verified;
}
// Store the pre-override preference BEFORE the original parser can change it.
// All persistent state is in the mod's own file, never a game pointer.
bool save_options_locked(bool leaves,bool cave,bool restore){
    if(optionPath.empty()){optionSaveFailed=true;return false;}
    std::error_code ec;std::filesystem::create_directories(optionPath.parent_path(),ec);
    auto tmp=optionPath;tmp+=".tmp";std::ofstream f(tmp,std::ios::trunc);
    if(ec||!f){optionSaveFailed=true;return false;}
    f<<"schema=2\nfast_leaves="<<leaves<<"\ncave_culling="<<cave<<"\nrestore_transparent_leaves="<<restore<<"\n";f.close();
    if(!f){optionSaveFailed=true;return false;}
    std::filesystem::rename(tmp,optionPath,ec);
    if(ec){optionSaveFailed=true;return false;}
    leafRequest=leaves;caveRequest=cave;leafRestorePending=restore;optionSaveFailed=false;return true;
}
void parse_leaf(void* option,const void* value){
    if(!origParse)return;
    if(!nativeOptionActive.load(std::memory_order_relaxed)||!option||!value){origParse(option,value);return;}
    leafParseCalls++;
    uintptr_t vt=0;void* data=nullptr;uint32_t id=0;std::array<char,24> key{};size_t n=0;
    bool match=read(option,0,vt)&&vt==boolTable&&read(option,8,data)&&data&&read(data,0x144,id)&&id==40&&
        short_string(reinterpret_cast<const void*>(reinterpret_cast<uintptr_t>(data)+0x110),key,n)&&leaf_identity(id,std::string_view(key.data(),n));
    if(!match){origParse(option,value);return;}
    leafMatched++;
    std::array<char,24> input{};size_t len=0;
    bool valid=short_string(value,input,len);
    auto v=std::string_view(input.data(),len);
    const bool isTrue=valid&&true_option(v),isFalse=valid&&false_option(v);
    bool force=false,restore=false,clearIfTrue=false;
    {
        std::lock_guard lock(optionLock);
        bool request=leafRequest.load(),pending=leafRestorePending.load();
        auto action=leaf_action(request,pending,isTrue||isFalse,isTrue,!leafQuarantine.load()&&local_string_abi());
        if(action==LeafAction::ForceOpaque){
            // If the journal cannot be committed, leave the game unchanged.
            force=pending||save_options_locked(request,caveRequest.load(),true);
            if(!force)leafJournalFailed=true;
        }else if(action==LeafAction::RestoreOriginal)restore=true;
        else if(!request&&pending&&isTrue)clearIfTrue=true;
    }
    if(force){const std::string opaque("0");++leafReplaced;origParse(option,&opaque);}
    else if(restore){const std::string transparent("1");++leafRestoreAttempts;origParse(option,&transparent);}
    else{if(leafRequest&&isFalse)++leafAlreadyOpaque;origParse(option,value);}
    uint8_t actual=255;
    if(read(option,0x10,actual)&&actual<=1){
        lastLeafValue=actual;
        if(force&&actual==0)++leafApplied;
        if(force&&actual!=0)++leafRejected;
        if((restore||clearIfTrue)&&actual==1){
            std::lock_guard lock(optionLock);
            if(!leafRequest.load()&&leafRestorePending.load()){
                if(save_options_locked(false,caveRequest.load(),false)){++leafRestored;leafJournalFailed=false;}
                else leafJournalFailed=true;
            }
        }else if(restore)++leafRestoreRejected;
    }else if(force||restore){if(force)++leafRejected;if(restore)++leafRestoreRejected;leafQuarantine=true;}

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
// Resolve primary vtable address points from unique live RTTI names.
uintptr_t primary_table(const Image& im,const char* name){
    unsigned count=0;auto n=unique_string(im,name,count);if(!n||im.relro.n<24)return 0;
    uintptr_t type=0,table=0;unsigned types=0,tables=0;
    for(size_t k=8;k+8<=im.relro.n;k+=8)if(word(im.relro,k)==n&&word(im.relro,k-8)){type=im.relro.a+k-8;++types;}
    if(types!=1)return 0;
    for(size_t k=8;k+16<=im.relro.n;k+=8)if(word(im.relro,k)==type&&word(im.relro,k-8)==0&&im.executable(word(im.relro,k+8))){
        table=im.relro.a+k+8;++tables;
    }
    return tables==1?table:0;
}
uint32_t instruction(uintptr_t addr){uint32_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(addr),4);return v;}
template<size_t N>bool exact_words(const Image& im,uintptr_t a,const std::array<uint32_t,N>& words){
    if(!im.executable(a,N*4))return false;
    for(size_t i=0;i<N;++i)if(instruction(a+4*i)!=words[i])return false;
    return true;
}
std::array<uintptr_t,2> resolve_culler(const Image& im){
    // Archived 26.60-series ELF selector prologue at 0xb7b843c.
    // Match the whole structural contract in the *current* image, not an RVA.
    constexpr std::array<uint32_t,8> selector={0xd101c3ff,0xa9037bfd,0xf90023f7,0xa90557f6,0xa9064ff4,0x9100c3fd,0xd53bd057,0xaa0003f3};
    constexpr std::array<uint32_t,22> factory={0xd101c3ff,0xa9027bfd,0xa90367fa,0xa9045ff8,0xa90557f6,0xa9064ff4,0x910083fd,0xd53bd05a,0x12001c28,0xaa0403f6,0xf9401749,0xaa0303f5,0xaa0203f8,0xaa0003f3,0x7100091f,0xf81f83a9,0x5400038c,0x34000688,0x7100051f,0x54000d00,0x7100091f,0x54000c01};
    perspectiveTable=primary_table(im,"35LevelCullerDistanceFieldPerspective");
    manhattanTable=primary_table(im,"20LevelCullerManhattan");
    if(!perspectiveTable||!manhattanTable||perspectiveTable==manhattanTable)return {};
    std::array<uintptr_t,2> resolved{},factories{};std::array<unsigned,2> roles{};unsigned matches=0,proven=0;
    for(auto x:im.exec){
        if(x.n<32)continue;
        for(size_t off=0;off+32<=x.n;off+=4){
            auto a=x.a+off;
            if(instruction(a)!=selector[0]||!exact_words(im,a,selector))continue;
            ++matches;
            if(!im.executable(a,0x1bc))continue;
            // Mode comparison, original factory ABI, and coordinator stored mode.
            if(instruction(a+0xd4)!=0x39664268||instruction(a+0xd8)!=0x6b34011f||
               instruction(a+0x118)!=0x91140104||instruction(a+0x11c)!=0x2a1403e1||
               instruction(a+0x120)!=0xaa1603e2||instruction(a+0x124)!=0xaa1503e3||
               instruction(a+0x1a4)!=0x39264274)continue;
            auto f=branch_target(a+0x128,instruction(a+0x128));
            if(!f||!exact_words(im,f,factory)||!im.executable(f,0x588))continue;
            // Exact switch for 3,4,5 and vtable stores for cases 1 and 3.
            if(instruction(f+0xb0)!=0x71000d1f||instruction(f+0xb4)!=0x540006a0||
               instruction(f+0x580+4)!=0xf90002e8)continue;
            auto v1=address_pair(f+0x57c,instruction(f+0x57c),instruction(f+0x580));
            auto v3=address_pair(f+0x2cc,instruction(f+0x2cc),instruction(f+0x2d0));
            if(v1!=perspectiveTable||v3!=manhattanTable)continue;
            ++proven;
            const auto role=selector_role(instruction(a+0x7c),instruction(a+0x110));
            if(role<0||instruction(a+0x138)!=0x3d826260||instruction(a+0x1a8)!=0xaa1303e0||!im.executable(branch_target(a+0x1ac,instruction(a+0x1ac)))||instruction(a+0x1b4)!=0x52800028||instruction(a+0x1b8)!=0x39264668)continue;
            resolved[role]=a;factories[role]=f;++roles[role];
        }
    }
    selectorMatches=matches;factoryProof=proven;
    unsigned mask=(roles[0]==1?1u:0u)|(roles[1]==1?2u:0u);cullerRoleProof=mask;
    // Require both known variants, exactly one of each, sharing a factory.
    // Reject unknown or duplicate candidates rather than guessing.
    if(proven!=2||mask!=3||factories[0]!=factories[1]||resolved[0]==resolved[1])return {};
    return resolved;
}
uintptr_t resolve_bool_parser(const Image& im){
    boolTable=primary_table(im,"10BoolOption");
    unsigned keyCount=0;auto key=unique_string(im,"gfx_transparentleaves",keyCount);
    if(!key||!boolTable||!contains(im.relro,boolTable,6*8))return 0;
    uintptr_t parser=word(im.relro,boolTable-im.relro.a+3*8);
    uintptr_t loader=word(im.relro,boolTable-im.relro.a+4*8);
    constexpr std::array<uint32_t,11> parseHead={0xd100c3ff,0xa9017bfd,0xa9024ff4,0x910043fd,0xd53bd054,0xaa0103e8,0xaa0003f3,0xf9401689,0x910003e1,0xaa0803e0,0xf90007e9};
    constexpr std::array<uint32_t,7> loaderHead={0xa9be7bfd,0xa9014ff4,0x910003fd,0xf9400408,0x39444109,0xf9408d0a,0xd341fd2b};
    if(!exact_words(im,parser,parseHead)||!exact_words(im,loader,loaderHead)||!im.executable(parser,0x74)||!im.executable(loader,0x68))return 0;
    // The loader fetches slot 3 after looking up the actual option name.
    // Parser stores the bool at +0x10 and calls the native notification path.
    if(instruction(loader+0x30)!=0x91044101||instruction(loader+0x50)!=0xf9400d02||
       instruction(parser+0x38)!=0x39404269||instruction(parser+0x6c)!=0x39004268||
       (instruction(parser+0x70)&0xfc000000u)!=0x94000000u)return 0;
    boolTableProof=1;return parser;
}
template<class F>bool attach(Hook h,uintptr_t addr,F detour,F& orig){
    return addr&&h(reinterpret_cast<void*>(addr),reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),200)==0&&orig;
}
}
void install(Hook h,const std::string& build){
    if(!h||build!="e96ddd68541814923c35460f8b99f27a66c51232"||attempted.exchange(true))return;
    Image im;dl_iterate_phdr(inspect,&im);if(!im.base)return;
    // Install the option hooks before the longer terrain scan.
    auto selectors=resolve_culler(im);auto parser=resolve_bool_parser(im);
    unsigned maskCuller=0;
    if(selectors[0]&&attach(h,selectors[0],select_culler<0>,origSelect[0]))maskCuller|=1;
    if(selectors[1]&&attach(h,selectors[1],select_culler<1>,origSelect[1]))maskCuller|=2;
    cullerHookMask=maskCuller;caveHook=maskCuller==3;
    if(parser&&parser!=selectors[0]&&parser!=selectors[1])leafHook=attach(h,parser,parse_leaf,origParse);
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
void disable(){active=false;nativeOptionActive=false;invalidate();std::lock_guard lock(frameMu);recent={};}
// Migration: Schema 14 recorded a successful true -> false replacement
// but did not journal the original. Recover only positive evidence from
// the immediately preceding log, rotated by Osmium at process startup.
bool previous_leaf_override(const std::filesystem::path& root){
    auto path=root/"logs"/"previous.log";std::error_code ec;
    auto size=std::filesystem::file_size(path,ec);if(ec||size>16*1024*1024)return false;
    std::ifstream f(path);std::string line;bool old=false;
    auto field=[](std::string_view line,std::string_view key,std::string_view value){
        std::string token=" "+std::string(key)+"="+std::string(value);
        auto i=line.find(token);return i!=std::string_view::npos&&(i+token.size()==line.size()||line[i+token.size()]==' ');
    };
    while(std::getline(f,line)){
        if(field(line,"log_schema","14"))old=true;
        if(old&&field(line,"build_id","e96ddd68541814923c35460f8b99f27a66c51232")&&field(line,"feature_fast_leaves","native_option_applied")&&field(line,"native_fast_leaves_applied","1")&&field(line,"native_fast_leaves_replaced","1")&&field(line,"native_fast_leaves_value","0"))return true;
    }
    return false;
}
void configure_native_options(const std::filesystem::path& root){
    std::lock_guard lock(optionLock);
    optionPath=root/"native_options.cfg";
    leafRequest=false;caveRequest=false;optionSaveFailed=false;leafRestorePending=false;leafJournalFailed=false;
    std::error_code ec;auto n=std::filesystem::file_size(optionPath,ec);bool old=false;
    if(!ec&&n<=256){std::ifstream in(optionPath);std::string line;
        while(std::getline(in,line)){
            if(line=="schema=1")old=true;
            if(line=="fast_leaves=1")leafRequest=true;if(line=="cave_culling=1")caveRequest=true;
            if(line=="restore_transparent_leaves=1")leafRestorePending=true;
        }
    }
    if(old&&previous_leaf_override(root)){
        if(save_options_locked(leafRequest.load(),caveRequest.load(),true))leafMigrated=true;
        else leafJournalFailed=true;
    }
    nativeOptionActive=true;
}
bool request_native_options(bool leaves,bool cave){
    std::lock_guard lock(optionLock);
    if(leaves==leafRequest.load()&&cave==caveRequest.load()&&!optionSaveFailed.load())return true;
    return save_options_locked(leaves,cave,leafRestorePending.load());
}
bool native_leaves_available(){return leafHook.load()&&!leafQuarantine.load();}
bool native_cave_available(){return caveHook.load()&&!cullerQuarantine.load();}
bool native_leaves_requested(){return leafRequest.load();}
bool native_cave_requested(){return caveRequest.load();}
std::string native_options_summary(){
    std::ostringstream o;o<<"Native leaves: "<<(leafHook?"ready":"unresolved")<<" | value: "<<lastLeafValue.load()<<" | applied: "<<leafApplied.load()
    <<"\nNative cave selector: "<<(caveHook?"ready":"unresolved")<<" | selected: "<<lastActualMode.load()<<" | routes: "<<cullerRouted.load()
    <<"\nLeaf restore: "<<(leafRestorePending?"saved original: transparent":"no pending restore")<<" | restored: "<<leafRestored.load()
    <<"\n"<<(optionSaveFailed?"Settings write failed":"Changes apply at native reload");return o.str();
}
unsigned scene_mask(){return sceneHooks.load(std::memory_order_relaxed);}
Scene scene(){return current;}
Camera camera(){std::lock_guard lock(cameraLock);auto c=copied;if(!c.valid||Clock::now()-captured>std::chrono::milliseconds(250))c.valid=false;return c;}
std::string diagnostics(){
    std::ostringstream o;o<<" native_world_hooks="<<worldHooks.load()<<" native_scene_hooks="<<sceneHooks.load()
       <<" native_client_updates="<<updates.load()<<" native_camera_samples="<<cameraGood.load()<<" native_camera_rejected="<<cameraBad.load()<<" native_camera_fresh="<<camera().valid<<" native_world_generations="<<worldChanges.load()
       <<" native_frame_tokens="<<frameTokens.load()<<" native_frame_stage_ui_matches="<<frameSharedStageUi.load()<<" native_frame_level_ui_matches="<<frameSharedLevelUi.load()<<" native_frame_ore_json_matches="<<frameSharedOreJson.load()<<" native_frame_token_busy="<<frameTokenBusy.load()<<" native_stage_calls="<<stageCalls.load()<<" native_stage_egl="<<stageEgl.load()<<" native_level_calls="<<levelCalls.load()<<" native_level_egl="<<levelEgl.load();
    for(unsigned i=0;i<2;++i){auto p=i?"json_scene":"ore_scene";o<<" "<<p<<"_name_matches="<<nameHits[i].load()<<" "<<p<<"_type_matches="<<typeHits[i].load()<<" "<<p<<"_table_matches="<<tableHits[i].load()<<" "<<p<<"_method_matches="<<methodHits[i].load()<<" "<<p<<"_proof="<<proofHits[i].load()<<" "<<p<<"_calls="<<sceneCalls[i].load()<<" "<<p<<"_egl="<<sceneEgl[i].load()<<" "<<p<<"_cpu_ms="<<sceneNs[i].load()/1000000.0;}
    o<<" native_option_save_failed="<<optionSaveFailed.load()<<" native_cave_requested="<<caveRequest.load()<<" native_cave_hook="<<caveHook.load()<<" native_culler_selector_matches="<<selectorMatches.load()<<" native_culler_factory_proof="<<factoryProof.load()<<" native_culler_role_proof="<<cullerRoleProof.load()<<" native_culler_hook_mask="<<cullerHookMask.load()
      <<" native_culler_calls="<<cullerCalls.load()<<" native_culler_requested_calls="<<cullerRequestedCalls.load()<<" native_culler_routed="<<cullerRouted.load()<<" native_culler_already_perspective="<<cullerAlready.load()<<" native_culler_preserved_modes="<<cullerPreserved.load()<<" native_culler_perspective_verified="<<cullerPerspectiveVerified.load()<<" native_culler_routed_verified="<<cullerRoutedVerified.load()<<" native_culler_already_verified="<<cullerAlreadyVerified.load()<<" native_culler_result_rejected="<<cullerResultRejected.load()<<" native_culler_quarantine="<<cullerQuarantine.load()<<" native_culler_last_input="<<lastNativeMode.load()<<" native_culler_last_effective="<<lastRequestedMode.load()<<" native_culler_last_actual="<<lastActualMode.load();
    for(unsigned i=0;i<2;++i)o<<" native_culler_role"<<i<<"_calls="<<roleCalls[i].load()<<" native_culler_role"<<i<<"_routed="<<roleRoutes[i].load()<<" native_culler_role"<<i<<"_verified="<<roleVerified[i].load();
    for(unsigned i=0;i<6;++i)o<<" native_culler_mode"<<i<<"_calls="<<cullerModes[i].load();
    o<<" native_fast_leaves_requested="<<leafRequest.load()<<" native_fast_leaves_hook="<<leafHook.load()<<" native_fast_leaves_parser_proof="<<boolTableProof.load()<<" native_fast_leaves_raw="<<leafParseCalls.load()<<" native_fast_leaves_matched="<<leafMatched.load()<<" native_fast_leaves_replaced="<<leafReplaced.load()<<" native_fast_leaves_applied="<<leafApplied.load()<<" native_fast_leaves_already_opaque="<<leafAlreadyOpaque.load()<<" native_fast_leaves_rejected="<<leafRejected.load()<<" native_fast_leaves_value="<<lastLeafValue.load()<<" native_fast_leaves_quarantine="<<leafQuarantine.load()<<" native_leaf_restore_pending="<<leafRestorePending.load()<<" native_leaf_restore_attempts="<<leafRestoreAttempts.load()<<" native_leaf_restored="<<leafRestored.load()<<" native_leaf_restore_rejected="<<leafRestoreRejected.load()<<" native_leaf_journal_failed="<<leafJournalFailed.load()<<" native_leaf_migrated="<<leafMigrated.load();
    o<<" feature_fast_leaves="<<(!leafHook?"unavailable":leafQuarantine?"quarantined":!leafRequest?(leafRestorePending?"awaiting_restore":leafRestored?"native_original_restored":"off"):leafApplied?"native_option_applied":leafAlreadyOpaque?"native_already_opaque":leafMatched?"no_effect":"awaiting_native_load")
      <<" feature_cave_culling="<<(!caveHook?"unavailable":cullerQuarantine?"quarantined":!caveRequest?"off":cullerRoutedVerified?"native_perspective_selected":cullerAlreadyVerified?"native_already_perspective":cullerRequestedCalls?"native_mode_preserved":"awaiting_native_selection");
    return o.str();
}
}
