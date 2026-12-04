#include "terrain.h"
#include "terrain_policy.h"
#include "cave_policy.h"
#include "feature_evidence.h"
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
constexpr int solidPattern[]={-1,-1,-1,249,-1,-1,-1,185,-1,-1,-1,41,-1,-1,-1,249,225,3,8,42,128,0,31,214,-1,-1,-1,209,-1,-1,-1,169};
constexpr int textPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,84,208,59,213,243,3,0,170,-1,-1,-1,249,-1,-1,-1,248,-1,-1,-1,169,-1,-1,-1,188};
constexpr int getBlockPattern[]={-1,-1,-1,113,-1,-1,-1,84,-1,-1,-1,53,-1,-1,-1,249,-1,-1,-1,249,64,0,31,214,-1,-1,-1,249,-1,-1,-1,249};
constexpr char targetId[]="e96ddd68541814923c35460f8b99f27a66c51232";
std::atomic<int> status{0}; // 0 not tried, 1 ID mismatch, 2 signatures not unique, 3 hooked, 4 hook failed
std::atomic<unsigned> builderMatches{0},tessellationMatches{0},dirtyMatches{0};
std::atomic<bool> active{false},requested{false},cacheRequested{false},caveRequested{false},debugRequested{false},hudRequested{false},hudScreen{false},cacheQuarantine{false};
std::atomic<unsigned> solidMatches{0},textMatches{0};
std::atomic<bool> solidInstalled{false},textInstalled{false},getBlockInstalled{false};
std::atomic<unsigned> getBlockMatches{0};
std::atomic<uint64_t> solidRaw{0},solidInside{0},solidOutside{0},solidScopeOff{0},solidInvalid{0},textRaw{0},textHud{0},textOther{0},textEmpty{0},textZeroAlpha{0},textEligible{0},getBlockRaw{0},getBlockInside{0},getBlockOutside{0},getBlockNull{0},queryBuildsWithHits{0},previewNoData{0},fastRequestedBuilds{0},fastEligibleBuilds{0};
thread_local unsigned depth=0;
using GetBlockFn=const void*(*)(void*,const Pos*,int32_t);
GetBlockFn originalGetBlock=nullptr;
const void* get_block(void* region,const Pos* pos,int32_t layer){
    if(!originalGetBlock)return nullptr;
    auto result=originalGetBlock(region,pos,layer);
    if(active.load(std::memory_order_relaxed)){
        getBlockRaw.fetch_add(1,std::memory_order_relaxed);
        (depth?getBlockInside:getBlockOutside).fetch_add(1,std::memory_order_relaxed);
        if(!result)getBlockNull.fetch_add(1,std::memory_order_relaxed);
    }
    return result;
}
using SolidFn=bool(*)(void*,const Pos*);
using TextFn=void(*)(void*,void*,const void*,const std::string&,const void*,uint8_t,float,const void*,const void*);
SolidFn originalSolid=nullptr;TextFn originalText=nullptr;
std::atomic<uint64_t> queryCalls{0},querySaved{0},queryAudits{0},queryMismatch{0},caveSections{0},caveKnown{0},caveSolid{0},caveSealed{0},caveConflicts{0},hudTextCalls{0},hudTextCulled{0},cacheBuilds{0},cacheBuildNs{0};
std::atomic<uint64_t> sampleSequence{0},plainBuilds{0},plainBuildNs{0},previewBuilds{0},previewBuildNs{0},previewAnalyzeNs{0};
thread_local QueryMemo memo;
thread_local CaveSection cave;
thread_local const void* caveRegion=nullptr;
thread_local bool queryScope=false,cacheScope=false,caveScope=false;
thread_local uint64_t qCalls=0,qSaved=0,qAudits=0,qMismatch=0;
bool solid(void* region,const Pos* pos){
    if(!originalSolid)return false;
    if(!active.load(std::memory_order_relaxed))return originalSolid(region,pos);
    solidRaw.fetch_add(1,std::memory_order_relaxed);
    (depth?solidInside:solidOutside).fetch_add(1,std::memory_order_relaxed);
    if(!region||!pos){solidInvalid.fetch_add(1,std::memory_order_relaxed);return originalSolid(region,pos);}
    if(!queryScope){solidScopeOff.fetch_add(1,std::memory_order_relaxed);return originalSolid(region,pos);}
    ++qCalls;bool v;
    if(cacheScope&&!cacheQuarantine.load(std::memory_order_relaxed)){
        auto& e=memo.slot(region,*pos);
        if(e.region==region&&e.p==*pos){
            if((e.hits++&15u)==0){
                ++qAudits;v=originalSolid(region,pos);
                if(v!=e.value){++qMismatch;cacheQuarantine=true;e.region=nullptr;}
            }else{v=e.value;++qSaved;}
        }else{v=originalSolid(region,pos);e={region,*pos,v,0};}
    }else v=originalSolid(region,pos);
    if(caveScope){if(!caveRegion)caveRegion=region;if(caveRegion==region)cave.observe(*pos,v);}
    return v;
}
void draw_text(void* context,void* font,const void* rect,const std::string& text,const void* color,uint8_t alignment,float alpha,const void* measure,const void* caret){
    if(!originalText)return;
    if(active.load(std::memory_order_relaxed)){
        textRaw.fetch_add(1,std::memory_order_relaxed);
        if(hudScreen.load(std::memory_order_relaxed)){
            textHud.fetch_add(1,std::memory_order_relaxed);
            if(text.empty())textEmpty.fetch_add(1,std::memory_order_relaxed);
            if(alpha==0.0f)textZeroAlpha.fetch_add(1,std::memory_order_relaxed);
            bool eligible=context&&font&&alpha==0.0f&&!measure&&!caret&&text.empty();
            if(eligible)textEligible.fetch_add(1,std::memory_order_relaxed);
            if(hudRequested.load(std::memory_order_relaxed)){
                hudTextCalls.fetch_add(1,std::memory_order_relaxed);
                if(eligible){hudTextCulled.fetch_add(1,std::memory_order_relaxed);return;}
            }
        }else textOther.fetch_add(1,std::memory_order_relaxed);
    }
    originalText(context,font,rect,text,color,alignment,alpha,measure,caret);
}
std::mutex installLock;
std::atomic<uint64_t> exports{0},invalid{0},nested{0},inflight{0},peakInflight{0};
struct Stats {
    std::atomic<uint64_t> count{0},totalNs{0},maximumNs{0},slow5{0},slow20{0};
};
std::array<Stats,3> stats;
using Clock=std::chrono::steady_clock;
void update_max(std::atomic<uint64_t>& dst,uint64_t v){
    auto old=dst.load(std::memory_order_relaxed);
    while(old<v&&!dst.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
struct Scan {
    std::array<unsigned,6> matches{};
    std::array<uintptr_t,6> addresses{};
};
int scan_game(dl_phdr_info* info,size_t,void* data){
    if(!info->dlpi_name)return 0;
    const char* slash=std::strrchr(info->dlpi_name,'/');
    const char* basename=slash?slash+1:info->dlpi_name;
    if(std::strcmp(basename,"libminecraftpe.so"))return 0;
    auto& s=*static_cast<Scan*>(data);
    std::array<std::span<const int>,6> patterns={std::span<const int>(builderPattern),std::span<const int>(tessellationPattern),std::span<const int>(dirtyPattern),std::span<const int>(solidPattern),std::span<const int>(textPattern),std::span<const int>(getBlockPattern)};
    for(unsigned i=0;i<info->dlpi_phnum;++i){
        const auto& p=info->dlpi_phdr[i];
        if(p.p_type!=PT_LOAD||(p.p_flags&(PF_R|PF_X))!=(PF_R|PF_X)||p.p_memsz==0)continue;
        uintptr_t start=info->dlpi_addr+p.p_vaddr;
        if(start%4||p.p_memsz>512ull*1024*1024)continue;
        auto bytes=std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(start),static_cast<size_t>(p.p_memsz));
        for(unsigned j=0;j<patterns.size();++j){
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
    if(depth){nested.fetch_add(1,std::memory_order_relaxed);struct Guard{bool prev=queryScope;Guard(){queryScope=false;}~Guard(){queryScope=prev;}} guard;original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;}
    if(forExport||!builder||!geometry){
        (forExport?exports:invalid).fetch_add(1,std::memory_order_relaxed);
        original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;
    }
    bool fast=requested.load(std::memory_order_relaxed);
    if(fast){fastRequestedBuilds.fetch_add(1,std::memory_order_relaxed);if(transparentLeaves)fastEligibleBuilds.fetch_add(1,std::memory_order_relaxed);}
    bool effective=effective_transparency(transparentLeaves,forExport,true,fast,true);
    unsigned cohort=transparentLeaves?(effective?0u:2u):1u;
    // No access to native object fields, no reads of block memory, and no
    // change to lighting, capabilities, chunk identity, order or export work.
    struct Scope{
        Scope(){++depth;auto n=inflight.fetch_add(1,std::memory_order_relaxed)+1;update_max(peakInflight,n);}
        ~Scope(){inflight.fetch_sub(1,std::memory_order_relaxed);--depth;}
    } scope;
    cacheScope=solidInstalled&&cacheRequested&&!cacheQuarantine;
    caveScope=solidInstalled&&(caveRequested||debugRequested)&&(sampleSequence.fetch_add(1,std::memory_order_relaxed)%8==0);
    queryScope=cacheScope||caveScope;
    if(cacheScope)memo={};if(caveScope){cave={};caveRegion=nullptr;}
    qCalls=qSaved=qAudits=qMismatch=0;
    const auto start=Clock::now();
    original(builder,geometry,effective,lighting,forExport,capabilities);
    queryScope=false;
    auto ns=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    if(cacheScope){cacheBuilds.fetch_add(1,std::memory_order_relaxed);cacheBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    else if(!caveScope){plainBuilds.fetch_add(1,std::memory_order_relaxed);plainBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    if(caveScope){previewBuilds.fetch_add(1,std::memory_order_relaxed);previewBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    if(qCalls)queryBuildsWithHits.fetch_add(1,std::memory_order_relaxed);
    if(caveScope&&!cave.started)previewNoData.fetch_add(1,std::memory_order_relaxed);
    queryCalls.fetch_add(qCalls,std::memory_order_relaxed);querySaved.fetch_add(qSaved,std::memory_order_relaxed);queryAudits.fetch_add(qAudits,std::memory_order_relaxed);queryMismatch.fetch_add(qMismatch,std::memory_order_relaxed);
    if(caveScope&&cave.started){auto t=Clock::now();auto r=cave.analyze();previewAnalyzeNs.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count()),std::memory_order_relaxed);caveSections.fetch_add(1,std::memory_order_relaxed);caveKnown.fetch_add(r.known,std::memory_order_relaxed);caveSolid.fetch_add(r.solid,std::memory_order_relaxed);caveSealed.fetch_add(r.sealedOpen,std::memory_order_relaxed);caveConflicts.fetch_add(r.conflicts,std::memory_order_relaxed);}
    cacheScope=caveScope=false;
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
    builderMatches=scan.matches[0];tessellationMatches=scan.matches[1];dirtyMatches=scan.matches[2];solidMatches=scan.matches[3];textMatches=scan.matches[4];getBlockMatches=scan.matches[5];
    if(scan.matches[0]!=1||scan.matches[1]!=1||scan.matches[2]!=1||
       scan.addresses[0]==scan.addresses[1]||scan.addresses[0]==scan.addresses[2]||scan.addresses[1]==scan.addresses[2]){
        status=2;return;
    }
    // The established execution adapter retains a process-lifetime self pin.
    // No guessed fixed addresses, and no forced rebuild / invalidation.
    auto rc=hook(reinterpret_cast<void*>(scan.addresses[0]),reinterpret_cast<void*>(&build),reinterpret_cast<void**>(&original),200);
    status=(rc==0&&original)?3:4;
    auto unique=[&](unsigned i){if(scan.matches[i]!=1)return false;for(unsigned j=0;j<scan.matches.size();++j)if(i!=j&&scan.matches[j]&&scan.addresses[j]==scan.addresses[i])return false;return true;};
    if(status==3&&unique(3))solidInstalled=hook(reinterpret_cast<void*>(scan.addresses[3]),reinterpret_cast<void*>(&solid),reinterpret_cast<void**>(&originalSolid),200)==0&&originalSolid;
    if(status==3&&unique(4))textInstalled=hook(reinterpret_cast<void*>(scan.addresses[4]),reinterpret_cast<void*>(&draw_text),reinterpret_cast<void**>(&originalText),200)==0&&originalText;
    if(status==3&&unique(5))getBlockInstalled=hook(reinterpret_cast<void*>(scan.addresses[5]),reinterpret_cast<void*>(&get_block),reinterpret_cast<void**>(&originalGetBlock),200)==0&&originalGetBlock;
    __android_log_print(ANDROID_LOG_INFO,"Osmium","Terrain builder hook status=%d",status.load());
}
void enable(){requested=false;cacheRequested=false;caveRequested=false;debugRequested=false;hudRequested=false;hudScreen=false;active=true;}
void disable(){active=false;requested=false;cacheRequested=false;caveRequested=false;debugRequested=false;hudRequested=false;hudScreen=false;}
bool available(){return status.load()==3;}
void set_fast_leaves(bool value){requested=value&&available();}
bool fast_leaves(){return requested.load();}
bool query_available(){return solidInstalled.load();}
bool hud_available(){return textInstalled.load();}
void set_options(bool cache,bool caveMode,bool debug,bool hud){cacheRequested=cache&&query_available()&&!cacheQuarantine;caveRequested=caveMode&&query_available();debugRequested=debug;hudRequested=hud&&hud_available();}
void set_hud_screen(bool v){hudScreen=v;}
std::string debug_summary(){std::ostringstream o;o<<"Chunk builds: "<<(stats[0].count.load()+stats[1].count.load()+stats[2].count.load())<<" | workers: "<<peakInflight.load()<<"\nCave preview: "<<caveSections.load()<<" samples | known cells: "<<caveKnown.load()<<"\nSealed open candidates: "<<caveSealed.load()<<" | actual chunk skips: 0\nQuery saved: "<<querySaved.load()<<" | mismatches: "<<queryMismatch.load();return o.str();}
std::string diagnostics(){
    std::ostringstream o;o<<" terrain_hook_status="<<status.load()<<" terrain_builder_matches="<<builderMatches.load()
     <<" terrain_tessellation_matches="<<tessellationMatches.load()<<" terrain_dirty_matches="<<dirtyMatches.load()
     <<" terrain_fast_leaves="<<requested.load()<<" terrain_inflight="<<inflight.load()<<" terrain_peak_inflight="<<peakInflight.load()
     <<" terrain_export_passthrough="<<exports.load()<<" terrain_invalid_passthrough="<<invalid.load()<<" terrain_nested_passthrough="<<nested.load();
    o<<" terrain_solid_matches="<<solidMatches.load()<<" terrain_solid_hook="<<solidInstalled.load()<<" terrain_query_cache="<<cacheRequested.load()<<" terrain_query_quarantine="<<cacheQuarantine.load()<<" terrain_query_calls="<<queryCalls.load()<<" terrain_query_saved="<<querySaved.load()<<" terrain_query_audits="<<queryAudits.load()<<" terrain_query_mismatch="<<queryMismatch.load()<<" terrain_cache_builds="<<cacheBuilds.load()<<" terrain_cache_build_ms="<<cacheBuildNs.load()/1000000.0<<" cave_preview="<<caveRequested.load()<<" cave_samples="<<caveSections.load()<<" cave_known_cells="<<caveKnown.load()<<" cave_solid_cells="<<caveSolid.load()<<" cave_sealed_open_candidates="<<caveSealed.load()<<" cave_conflicts="<<caveConflicts.load()<<" cave_actual_chunk_skips=0 hud_text_matches="<<textMatches.load()<<" hud_text_hook="<<textInstalled.load()<<" hud_culling="<<hudRequested.load()<<" hud_text_calls="<<hudTextCalls.load()<<" hud_text_culled="<<hudTextCulled.load()<<" cave_debug="<<debugRequested.load()<<" terrain_plain_builds="<<plainBuilds.load()<<" terrain_plain_build_ms="<<plainBuildNs.load()/1000000.0<<" cave_preview_builds="<<previewBuilds.load()<<" cave_preview_build_ms="<<previewBuildNs.load()/1000000.0<<" cave_preview_analysis_ms="<<previewAnalyzeNs.load()/1000000.0;
    o<<" terrain_solid_raw="<<solidRaw.load()<<" terrain_solid_inside_builder="<<solidInside.load()<<" terrain_solid_outside_builder="<<solidOutside.load()<<" terrain_solid_scope_off="<<solidScopeOff.load()<<" terrain_solid_invalid="<<solidInvalid.load()<<" terrain_query_builds_with_hits="<<queryBuildsWithHits.load()<<" terrain_getblock_matches="<<getBlockMatches.load()<<" terrain_getblock_hook="<<getBlockInstalled.load()<<" terrain_getblock_raw="<<getBlockRaw.load()<<" terrain_getblock_inside_builder="<<getBlockInside.load()<<" terrain_getblock_outside_builder="<<getBlockOutside.load()<<" terrain_getblock_null="<<getBlockNull.load()<<" cave_preview_no_data="<<previewNoData.load()<<" fast_leaves_requested_builds="<<fastRequestedBuilds.load()<<" fast_leaves_eligible_builds="<<fastEligibleBuilds.load()<<" hud_text_raw="<<textRaw.load()<<" hud_text_hud_framescope="<<textHud.load()<<" hud_text_other_framescope="<<textOther.load()<<" hud_text_empty="<<textEmpty.load()<<" hud_text_zero_alpha="<<textZeroAlpha.load()<<" hud_text_eligible="<<textEligible.load();
    using osmium::evidence::state;
    o<<" feature_fast_leaves="<<state(true,available(),requested.load(),fastRequestedBuilds.load(),fastEligibleBuilds.load(),stats[2].count.load())
     <<" feature_chunk_query_cache="<<state(true,solidInstalled.load(),cacheRequested.load(),solidRaw.load(),queryCalls.load(),querySaved.load(),cacheQuarantine.load())
     <<" feature_cave_preview="<<state(true,solidInstalled.load(),caveRequested.load()||debugRequested.load(),solidRaw.load(),previewBuilds.load(),caveSections.load(),false,true)
     <<" feature_hud_culling="<<state(true,textInstalled.load(),hudRequested.load(),textRaw.load(),hudTextCalls.load(),hudTextCulled.load())
     <<" feature_cave_culling=not_integrated feature_custom_chunk_mesh=not_integrated feature_chunk_occlusion=not_integrated feature_native_buffer_pool=not_integrated";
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
