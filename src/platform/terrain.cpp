#include "terrain.h"
#include "terrain_policy.h"
#include <link.h>
#include <android/log.h>
#include <atomic>
#include <array>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <span>
#include <sstream>
#include <mutex>
#include <algorithm>

namespace osmium::terrain {
namespace {
// ABI and three candidate signatures from BedrockTools 1.5.14,
// b1cc163d2dca781bb2044183d2c7a20e38d70cdf, MIT.
// See third_party/BedrockTools-LICENSE.txt and docs/TERRAIN-ENGINE.md.
// Signature agreement is a candidate check, NOT proof of object layout.
using BuilderFn=void(*)(void*,const void*,bool,int,bool,const void*);
BuilderFn original=nullptr;
constexpr int builderPattern[]={-1,-1,-1,252,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,-1,-1,-1,209,-1,-1,-1,185,72,208,59,213,243,3,5,170};
constexpr int tessellationPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,83,208,59,213,249,3,5,170};
constexpr int dirtyPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,72,208,59,213,244,3,2,42,243,3,0,170};
constexpr char targetId[]="e96ddd68541814923c35460f8b99f27a66c51232";
std::atomic<int> status{0}; // 0 not tried, 1 ID mismatch, 2 signatures not unique, 3 hooked, 4 hook failed
std::atomic<unsigned> builderMatches{0},tessellationMatches{0},dirtyMatches{0};
std::atomic<bool> active{false},requested{false};
std::mutex installLock;
std::atomic<uint64_t> exports{0},invalid{0},nested{0},inflight{0},peakInflight{0};
struct Stats {
    std::atomic<uint64_t> count{0},totalNs{0},maximumNs{0},slow5{0},slow20{0};
};
std::array<Stats,3> stats;
thread_local unsigned depth=0;
using Clock=std::chrono::steady_clock;
void update_max(std::atomic<uint64_t>& dst,uint64_t v){
    auto old=dst.load(std::memory_order_relaxed);
    while(old<v&&!dst.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
struct Scan {
    std::array<unsigned,3> matches{};
    std::array<uintptr_t,3> addresses{};
};
int scan_game(dl_phdr_info* info,size_t,void* data){
    if(!info->dlpi_name)return 0;
    const char* slash=std::strrchr(info->dlpi_name,'/');
    const char* basename=slash?slash+1:info->dlpi_name;
    if(std::strcmp(basename,"libminecraftpe.so"))return 0;
    auto& s=*static_cast<Scan*>(data);
    std::array<std::span<const int>,3> patterns={std::span<const int>(builderPattern),std::span<const int>(tessellationPattern),std::span<const int>(dirtyPattern)};
    for(unsigned i=0;i<info->dlpi_phnum;++i){
        const auto& p=info->dlpi_phdr[i];
        if(p.p_type!=PT_LOAD||(p.p_flags&(PF_R|PF_X))!=(PF_R|PF_X)||p.p_memsz==0)continue;
        uintptr_t start=info->dlpi_addr+p.p_vaddr;
        if(start%4||p.p_memsz>512ull*1024*1024)continue;
        auto bytes=std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(start),static_cast<size_t>(p.p_memsz));
        for(unsigned j=0;j<3;++j){
            if(s.matches[j]>1)continue;
            auto hit=find_matches(bytes,patterns[j]);
            if(hit.count){if(!s.matches[j])s.addresses[j]=start+hit.offset;s.matches[j]=std::min(2u,s.matches[j]+static_cast<unsigned>(hit.count));}
        }
    }
    return 1;
}
void build(void* builder,const void* geometry,bool transparentLeaves,int lighting,bool forExport,const void* capabilities){
    if(!original)return;
    if(!active.load(std::memory_order_relaxed)){
        original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;
    }
    if(depth){nested.fetch_add(1,std::memory_order_relaxed);original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;}
    if(forExport||!builder||!geometry){
        (forExport?exports:invalid).fetch_add(1,std::memory_order_relaxed);
        original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;
    }
    bool fast=requested.load(std::memory_order_relaxed);
    bool effective=effective_transparency(transparentLeaves,forExport,true,fast,true);
    unsigned cohort=transparentLeaves?(effective?0u:2u):1u;
    // No access to native object fields, no reads of block memory, and no
    // change to lighting, capabilities, chunk identity, order or export work.
    struct Scope{
        Scope(){++depth;auto n=inflight.fetch_add(1,std::memory_order_relaxed)+1;update_max(peakInflight,n);}
        ~Scope(){inflight.fetch_sub(1,std::memory_order_relaxed);--depth;}
    } scope;
    const auto start=Clock::now();
    original(builder,geometry,effective,lighting,forExport,capabilities);
    auto ns=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    auto& x=stats[cohort];
    x.totalNs.fetch_add(ns,std::memory_order_relaxed);x.count.fetch_add(1,std::memory_order_relaxed);
    update_max(x.maximumNs,ns);
    if(ns>5000000)x.slow5.fetch_add(1,std::memory_order_relaxed);
    if(ns>20000000)x.slow20.fetch_add(1,std::memory_order_relaxed);
}
}
void install(Hook hook,const std::string& buildId){
    std::lock_guard lock(installLock);
    if(status.load()==3||status.load()==4)return;
    if(buildId!=targetId||!hook){status=1;return;}
    Scan scan;dl_iterate_phdr(scan_game,&scan);
    builderMatches=scan.matches[0];tessellationMatches=scan.matches[1];dirtyMatches=scan.matches[2];
    if(scan.matches[0]!=1||scan.matches[1]!=1||scan.matches[2]!=1||
       scan.addresses[0]==scan.addresses[1]||scan.addresses[0]==scan.addresses[2]||scan.addresses[1]==scan.addresses[2]){
        status=2;return;
    }
    // The established execution adapter retains a process-lifetime self pin.
    // No guessed fixed addresses, and no forced rebuild / invalidation.
    auto rc=hook(reinterpret_cast<void*>(scan.addresses[0]),reinterpret_cast<void*>(&build),reinterpret_cast<void**>(&original),200);
    status=(rc==0&&original)?3:4;
    __android_log_print(ANDROID_LOG_INFO,"Osmium","Terrain builder hook status=%d",status.load());
}
void enable(){requested=false;active=true;}
void disable(){active=false;requested=false;}
bool available(){return status.load()==3;}
void set_fast_leaves(bool value){requested=value&&available();}
bool fast_leaves(){return requested.load();}
std::string diagnostics(){
    std::ostringstream o;o<<" terrain_hook_status="<<status.load()<<" terrain_builder_matches="<<builderMatches.load()
     <<" terrain_tessellation_matches="<<tessellationMatches.load()<<" terrain_dirty_matches="<<dirtyMatches.load()
     <<" terrain_fast_leaves="<<requested.load()<<" terrain_inflight="<<inflight.load()<<" terrain_peak_inflight="<<peakInflight.load()
     <<" terrain_export_passthrough="<<exports.load()<<" terrain_invalid_passthrough="<<invalid.load()<<" terrain_nested_passthrough="<<nested.load();
    constexpr const char* labels[]={"terrain_transparent","terrain_native_opaque","terrain_forced_opaque"};
    for(unsigned i=0;i<3;++i){
        auto& x=stats[i];auto n=x.count.load();auto total=x.totalNs.load();
        o<<" "<<labels[i]<<"_builds="<<n<<" "<<labels[i]<<"_total_ms="<<total/1000000.0
         <<" "<<labels[i]<<"_mean_ms="<<(n?total/1000000.0/n:0)
         <<" "<<labels[i]<<"_max_ms="<<x.maximumNs.load()/1000000.0
         <<" "<<labels[i]<<"_slow5="<<x.slow5.load()<<" "<<labels[i]<<"_slow20="<<x.slow20.load();
    }
    return o.str();
}
}
