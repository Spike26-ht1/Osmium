#include "visibility_runtime.h"
#include "native_phase.h"
#include <mutex>
#include <chrono>
#include <atomic>
#include <sstream>
#include <cmath>
namespace osmium::visibility {
namespace {
using Clock=std::chrono::steady_clock;
constexpr size_t limit=192;
constexpr auto expiry=std::chrono::seconds(12);
struct Entry{Section section{};Ticket ticket=0;Clock::time_point time{};};
std::mutex mu;
std::unordered_map<Pos,Entry,Hash> cache;
uint64_t generation=0,serial=0,revision=0;
Result latest{};
std::atomic<bool> enabled{false};
std::atomic<uint64_t> published{0},invalidated{0},stale{0},evicted{0},evaluations{0},cpuNs{0},noCamera{0};
void clear(){cache.clear();latest={};++revision;}
void sync_world(uint64_t g){if(g!=generation){clear();generation=g;}}
void trim(Clock::time_point now){
    for(auto i=cache.begin();i!=cache.end();){if(now-i->second.time>expiry){i=cache.erase(i);++evicted;++revision;}else ++i;}
}
}
void reset(){std::lock_guard lock(mu);enabled=false;clear();generation=0;}
void set_enabled(bool v){if(enabled.exchange(v)!=v){std::lock_guard lock(mu);clear();}}
Ticket begin_build(terrain::Pos origin,uint64_t g,bool sample){
    if(!enabled||!g||origin.x%16||origin.y%16||origin.z%16)return 0;
    std::lock_guard lock(mu);if(!enabled||g<generation)return 0;
    sync_world(g);auto now=Clock::now();trim(now);Pos key{origin.x/16,origin.y/16,origin.z/16};
    auto i=cache.find(key);
    if(i!=cache.end()){if(i->second.section.complete)++invalidated;cache.erase(i);++revision;}
    if(!sample)return 0;
    if(cache.size()>=limit){auto oldest=std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.second.time<b.second.time;});cache.erase(oldest);++evicted;}
    auto& x=cache[key];x.ticket=++serial;x.time=now;++revision;return x.ticket;
}
void publish(Ticket ticket,const terrain::CaveSection& s,uint64_t g){
    if(!enabled||!ticket||!g)return;
    auto result=Section::from(s);if(!result.complete)return;
    std::lock_guard lock(mu);
    if(!enabled||g!=generation){++stale;return;}
    auto i=cache.find(s.anchor);if(i==cache.end()||i->second.ticket!=ticket){++stale;return;}
    i->second.section=std::move(result);i->second.time=Clock::now();++revision;++published;
}
// Run on the diagnostic worker, not the render thread.
void tick(){
    if(!enabled)return;
    auto camera=osmium::phase::camera();auto now=Clock::now();
    std::vector<Section> snapshot;uint64_t rev=0;
    {
        std::lock_guard lock(mu);if(!enabled)return;
        if(!camera.valid){latest={};++noCamera;return;}
        sync_world(camera.generation);trim(now);rev=revision;
        Pos key{terrain::section(int32_t(std::floor(camera.eye[0]))),terrain::section(int32_t(std::floor(camera.eye[1]))),terrain::section(int32_t(std::floor(camera.eye[2])))};
        for(const auto& [p,x]:cache)if(x.section.complete&&std::abs(p.x-key.x)<=3&&std::abs(p.y-key.y)<=3&&std::abs(p.z-key.z)<=3)snapshot.push_back(x.section);
    }
    auto start=Clock::now();
    auto result=evaluate(snapshot,{int32_t(std::floor(camera.eye[0])),int32_t(std::floor(camera.eye[1])),int32_t(std::floor(camera.eye[2]))});
    cpuNs+=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    {std::lock_guard lock(mu);if(enabled&&generation==camera.generation&&revision==rev)latest=result;else latest={};}
    ++evaluations;
}
std::string diagnostics(){
    std::lock_guard lock(mu);std::ostringstream o;unsigned complete=0;for(auto& [k,x]:cache)complete+=x.section.complete;
    o<<" visibility_cache_entries="<<cache.size()<<" visibility_cached_complete="<<complete<<" visibility_snapshots_published="<<published.load()<<" visibility_rebuild_invalidated="<<invalidated.load()<<" visibility_stale_rejected="<<stale.load()<<" visibility_evictions="<<evicted.load()<<" visibility_evaluations="<<evaluations.load()<<" visibility_cpu_ms="<<cpuNs.load()/1000000.0<<" visibility_no_camera="<<noCamera.load()
    <<" visibility_camera_section_known="<<latest.cameraKnown<<" visibility_camera_open="<<latest.cameraOpen<<" visibility_graph_sections="<<latest.sections<<" visibility_graph_components="<<latest.components<<" visibility_graph_reachable="<<latest.reachable<<" visibility_isolated_components="<<latest.isolated<<" visibility_isolated_section_candidates="<<latest.isolatedSections<<" visibility_unknown_boundaries="<<latest.unknownEdges<<" visibility_matched_boundary_cells="<<latest.matchedCells<<" visibility_native_skips=0";
    return o.str();
}
std::string debug_line(){std::lock_guard lock(mu);std::ostringstream o;o<<"Graph: "<<latest.sections<<" sections | "<<latest.isolated<<" isolated components\nCamera: "<<(latest.cameraOpen?"open":latest.cameraKnown?"solid - bypass":"unknown - bypass")<<" | actual skips: 0";return o.str();}
}
