#include "osmium/engine.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <new>
#include <vector>
namespace {
constexpr uint32_t max_scratch=64u*1024u*1024u;
constexpr size_t max_batch=1u<<20;
}
struct OsmiumEngine {
    OsmiumOptions options=osmium_default_options();
    uint32_t supported=0;
    OsmiumDiagnostics counters{};
    std::unique_ptr<std::byte[]> scratch;
    size_t capacity=0;
    uint32_t active() const {return options.features & supported;}
};
OsmiumEngine* osmium_engine_create(){return new(std::nothrow) OsmiumEngine{};}
void osmium_engine_destroy(OsmiumEngine* e){delete e;}
OsmiumOptions osmium_default_options(){return {OSMIUM_ALL,4u*1024u*1024u};}
OsmiumOptions osmium_auto_options(uint32_t mb){
    return {OSMIUM_ALL,mb<128 ? 1u*1024u*1024u : mb<512 ? 4u*1024u*1024u : 8u*1024u*1024u};
}
int osmium_engine_configure(OsmiumEngine* e,OsmiumOptions o){
    if(!e || (o.features & ~uint32_t(OSMIUM_ALL)) || o.scratch_limit_bytes>max_scratch) return 0;
    e->options=o;
    if(e->capacity>o.scratch_limit_bytes || !(o.features&OSMIUM_SCRATCH)){
        e->scratch.reset(); e->capacity=0;
    }
    return 1;
}
void osmium_engine_capabilities(OsmiumEngine* e,uint32_t s){
    if(!e)return;
    e->supported=s&OSMIUM_ALL;
    if(!(e->active()&OSMIUM_SCRATCH)){e->scratch.reset();e->capacity=0;}
}
OsmiumDiagnostics osmium_engine_diagnostics(const OsmiumEngine* e){
    if(!e)return {};
    auto d=e->counters;
    d.requested_features=e->options.features;d.effective_features=e->active();
    d.scratch_limit_bytes=e->options.scratch_limit_bytes;return d;
}
int osmium_engine_visibility(OsmiumEngine* e,const float* p,const OsmiumBox* b,size_t n,uint8_t* v){
    if(!e || n>max_batch || (n && (!b || !v)))return 0;
    for(size_t i=0;i<n;++i){
        if(!(e->active()&OSMIUM_VISIBILITY)){v[i]=1;continue;}
        v[i]=static_cast<uint8_t>(osmium_aabb_visible(p,b[i].min,b[i].max));
        ++e->counters.boxes_tested;
        if(!v[i])++e->counters.boxes_hidden;
    }
    return 1;
}
void* osmium_engine_scratch(OsmiumEngine* e,size_t n){
    if(!e || !(e->active()&OSMIUM_SCRATCH) || !n || n>e->options.scratch_limit_bytes)return nullptr;
    if(n<=e->capacity){++e->counters.scratch_reuses;return e->scratch.get();}
    size_t rounded=4096;
    while(rounded<n)rounded*=2;
    rounded=std::min<size_t>(rounded,e->options.scratch_limit_bytes);
    // Release old staging memory before allocating, so the budget bounds owned bytes.
    e->scratch.reset();e->capacity=0;
    e->scratch.reset(new(std::nothrow) std::byte[rounded]);
    if(!e->scratch)return nullptr;
    e->capacity=rounded;++e->counters.scratch_allocations;return e->scratch.get();
}
int osmium_engine_order_jobs(OsmiumEngine* e,OsmiumJob* jobs,size_t n){
    if(!e || n>max_batch || (n&&!jobs))return 0;
    if(!(e->active()&OSMIUM_PRIORITY) || n<2)return 1;
    for(size_t i=0;i<n;++i)if(!std::isfinite(jobs[i].distance_squared)||jobs[i].distance_squared<0)return 0;
    // Copy first: if allocation/sorting fails, preserve caller order.
    try{
        std::vector<OsmiumJob> tmp(jobs,jobs+n);
        std::stable_sort(tmp.begin(),tmp.end(),[](const auto& a,const auto& b){
            return a.urgency!=b.urgency ? a.urgency>b.urgency : a.distance_squared<b.distance_squared;
        });
        std::copy(tmp.begin(),tmp.end(),jobs);
    }catch(...){return 0;}
    ++e->counters.priority_batches;return 1;
}
int osmium_engine_record_frame(OsmiumEngine* e,double ms){
    return e && (e->active()&OSMIUM_FRAME_PROFILE) ? osmium_record_frame(ms) : 0;
}
