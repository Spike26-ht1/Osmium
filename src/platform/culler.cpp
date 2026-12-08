// Native selector recovered from Osmium main/src/platform/native_phase.cpp.
#include "culler.h"
#include "phase_policy.h"
#include "native_options_policy.h"
#include <link.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <array>
#include <cstring>
#include <sstream>
#include <vector>
#include <string_view>
namespace osmium::phase {
namespace {
using SelectCuller=void(*)(void*,uint8_t);
std::array<SelectCuller,2> origSelect{};
std::atomic<unsigned> cullerHookMask{0},cullerRoleProof{0},selectorMatches{0},factoryProof{0};
std::array<std::atomic<uint64_t>,2> roleCalls{},roleRoutes{},roleVerified{};
std::atomic<bool> nativeOptionActive{false},caveRequest{false},caveHook{false},cullerQuarantine{false},attempted{false},build_match{false};
std::atomic<uint64_t> cullerCalls{0},cullerRequestedCalls{0},cullerRouted{0},cullerAlready{0},cullerPreserved{0},cullerPerspectiveVerified{0},cullerRoutedVerified{0},cullerAlreadyVerified{0},cullerResultRejected{0};
std::array<std::atomic<uint64_t>,6> cullerModes{};
std::atomic<int> lastNativeMode{-1},lastRequestedMode{-1},lastActualMode{-1};
uintptr_t perspectiveTable=0,manhattanTable=0;
std::atomic<unsigned> entity_identity_mask{0};std::atomic<uint64_t> culler_native_returns{0};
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

template<unsigned I>void select_culler(void* self,uint8_t mode){
    auto original=origSelect[I];if(!original)return;
    if(!nativeOptionActive.load(std::memory_order_relaxed)){original(self,mode);if(mode==3&&caveHook.load()){uint8_t actual=255;void* object=nullptr;uintptr_t table=0;if(self&&read(self,0x990,actual)&&actual==3&&read(self,0x980,object)&&object&&read(object,0,table)&&table==manhattanTable)++culler_native_returns;}return;}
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

template<class F>bool attach(Hook h,uintptr_t addr,F detour,F& orig){
    return addr&&h(reinterpret_cast<void*>(addr),reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig),PL_HOOK_PRIORITY_NORMAL)==0&&orig;
}

bool exact_build(){
 struct Result{bool match=false;};Result result;
 dl_iterate_phdr([](dl_phdr_info* i,size_t,void* ptr)->int{
 if(!i->dlpi_name)return 0;std::string_view n(i->dlpi_name);auto slash=n.find_last_of('/');
 if(n.substr(slash==std::string_view::npos?0:slash+1)!="libminecraftpe.so")return 0;
 constexpr unsigned char expected[]={0xe9,0x6d,0xdd,0x68,0x54,0x18,0x14,0x92,0x3c,0x35,0x46,0x0f,0x8b,0x99,0xf2,0x7a,0x66,0xc5,0x12,0x32};
 for(unsigned k=0;k<i->dlpi_phnum;++k){const auto& p=i->dlpi_phdr[k];if(p.p_type!=PT_NOTE||p.p_filesz>65536)continue;
 uintptr_t address=i->dlpi_addr+p.p_vaddr;bool readable=false;
 for(unsigned j=0;j<i->dlpi_phnum;++j){const auto& r=i->dlpi_phdr[j];if(r.p_type==PT_LOAD&&(r.p_flags&PF_R)&&contains({i->dlpi_addr+r.p_vaddr,size_t(r.p_memsz)},address,size_t(p.p_filesz)))readable=true;}
 if(!readable)continue;auto* base=reinterpret_cast<const unsigned char*>(address);size_t off=0,nbytes=p.p_filesz;
 while(off+12<=nbytes){uint32_t namesz,descsz,type;memcpy(&namesz,base+off,4);memcpy(&descsz,base+off+4,4);memcpy(&type,base+off+8,4);off+=12;
 if(namesz>nbytes-off)break;size_t na=(size_t(namesz)+3)&~size_t(3);if(na>nbytes-off)break;const auto* name=base+off;off+=na;
 if(descsz>nbytes-off)break;size_t da=(size_t(descsz)+3)&~size_t(3);if(da>nbytes-off)break;
 if(type==NT_GNU_BUILD_ID&&namesz==4&&!memcmp(name,"GNU",4)&&descsz==sizeof(expected)){static_cast<Result*>(ptr)->match=!memcmp(base+off,expected,sizeof(expected));return 1;}off+=da;
 }}return 1;},&result);
 return result.match;
}
}
void install_culler(Hook h){
 if(!h||attempted.exchange(true))return;build_match=exact_build();if(!build_match)return;
 Image im;dl_iterate_phdr(inspect,&im);if(!im.base)return;auto selectors=resolve_culler(im);unsigned m=0;
 // Read-only class identity discovery; no assumption about virtual slots or object layout.
 unsigned names=0;unsigned identities=0;if(unique_string(im,"21ActorRenderDispatcher",names))identities|=1;names=0;if(unique_string(im,"13ActorRenderer",names))identities|=2;names=0;if(unique_string(im,"22BaseActorRenderContext",names))identities|=4;entity_identity_mask=identities;
 if(selectors[0]&&attach(h,selectors[0],select_culler<0>,origSelect[0]))m|=1;
 if(selectors[1]&&attach(h,selectors[1],select_culler<1>,origSelect[1]))m|=2;
 cullerHookMask=m;caveHook=m==3;
}
void enable_culler(bool enabled){caveRequest=enabled;nativeOptionActive=enabled&&caveHook.load();}
bool culler_available(){return caveHook.load()&&!cullerQuarantine.load();}
std::string culler_metrics(){std::ostringstream o;o<<" culler_build_match="<<build_match.load()<<" culler_hook_mask="<<cullerHookMask.load()<<" culler_proof="<<factoryProof.load()<<" culler_calls="<<cullerCalls.load()<<" culler_routes="<<cullerRouted.load()<<" culler_verified="<<cullerRoutedVerified.load()<<" culler_already="<<cullerAlreadyVerified.load()<<" culler_rejected="<<cullerResultRejected.load()<<" culler_quarantine="<<cullerQuarantine.load()<<" culler_last_native="<<lastNativeMode.load()<<" culler_last_actual="<<lastActualMode.load()<<" culler_native_returns="<<culler_native_returns.load()<<" entity_identity_mask="<<entity_identity_mask.load()<<" entity_culling=not_integrated";return o.str();}
}
