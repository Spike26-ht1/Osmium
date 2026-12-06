#include "visibility_runtime.h"
#include "native_phase.h"
#include "chunk_lifecycle.h"
#include <mutex>
#include <chrono>
#include <atomic>
#include <sstream>
#include <cmath>
namespace osmium::visibility {
namespace {
using Clock=std::chrono::steady_clock;
using Bridge=Lifecycle<192>;
constexpr uint64_t expiry=12000;
std::mutex mu;
Bridge bridge;
Result latest{};
uint64_t evaluatedRevision=0;
Pos evaluatedCell{};
bool evaluationValid=false;
std::atomic<bool> enabled{false};
std::atomic<uint64_t> graphReused{0},evaluations{0},cpuNs{0},noCamera{0},queueCpuNs{0},workerBudgetHits{0};
uint64_t now_ms(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());}
Pos cell(const osmium::phase::Camera& c){return {int32_t(std::floor(c.eye[0])),int32_t(std::floor(c.eye[1])),int32_t(std::floor(c.eye[2]))};}
Pos key(Pos p){return {terrain::section(p.x),terrain::section(p.y),terrain::section(p.z)};}
}
void reset(){std::lock_guard lock(mu);enabled=false;bridge.clear();latest={};evaluationValid=false;}
void set_enabled(bool v){std::lock_guard lock(mu);if(enabled.exchange(v)!=v){bridge.clear();latest={};evaluationValid=false;}}
Ticket begin_build(terrain::Pos origin,uint64_t g,bool sample){
    if(!enabled||!g||origin.x%16||origin.y%16||origin.z%16)return 0;
    std::lock_guard lock(mu);if(!enabled)return 0;
    auto now=now_ms();auto rev=bridge.revision;bridge.expire(now,expiry);
    auto ticket=bridge.begin(key(origin),g,sample,now);if(bridge.revision!=rev)latest={};return ticket;
}
void publish(Ticket ticket,const terrain::CaveSection& s,uint64_t g){
    if(!enabled||!ticket||!g)return;
    std::lock_guard lock(mu);if(enabled)bridge.enqueue(ticket,s,g,now_ms());
}
void abandon(Ticket ticket,uint64_t g){
    if(!ticket)return;
    std::lock_guard lock(mu);bridge.abandon(ticket,g);
}
// Existing Osmium diagnostic worker. No native objects or GL calls here.
// Bounded batch, nearest sections first, cancelled work never published.
void tick(){
    if(!enabled)return;
    auto camera=osmium::phase::camera();
    if(!camera.valid){std::lock_guard lock(mu);latest={};evaluationValid=false;bridge.clear(bridge.world);++noCamera;return;}
    const auto near=key(cell(camera));
    auto start=Clock::now();
    for(unsigned i=0;i<12;++i){
        if(Clock::now()-start>std::chrono::milliseconds(4)){++workerBudgetHits;break;}
        std::optional<Bridge::Work> work;
        {std::lock_guard lock(mu);if(!enabled||!bridge.sync(camera.generation))return;bridge.expire(now_ms(),expiry);work=bridge.take(near,now_ms());}
        if(!work)break;
        auto result=Section::from(work->snapshot);
        {std::lock_guard lock(mu);if(enabled)bridge.complete(work->key,std::move(result),now_ms());}
    }
    queueCpuNs+=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    // Reuse the worker-owned scratch vector across ticks.
    thread_local std::vector<Section> snapshot;snapshot.clear();uint64_t rev=0;
    {
        std::lock_guard lock(mu);if(!enabled||bridge.world!=camera.generation)return;
        bridge.expire(now_ms(),expiry);rev=bridge.revision;
        if(evaluationValid&&evaluatedRevision==rev&&evaluatedCell==cell(camera)){++graphReused;return;}
        for(const auto& x:bridge.slots)if(x.state==Bridge::State::Ready){auto p=x.key.section;
            if(std::abs(p.x-near.x)<=3&&std::abs(p.y-near.y)<=3&&std::abs(p.z-near.z)<=3)snapshot.push_back(x.section);}
    }
    start=Clock::now();auto result=evaluate(snapshot,cell(camera));
    cpuNs+=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    {std::lock_guard lock(mu);if(enabled&&bridge.world==camera.generation&&bridge.revision==rev){latest=result;evaluatedRevision=rev;evaluatedCell=cell(camera);evaluationValid=true;}else{latest={};evaluationValid=false;}}
    ++evaluations;
}
std::string diagnostics(){
    std::lock_guard lock(mu);std::ostringstream o;auto& st=bridge.stats;
    auto ready=bridge.count(Bridge::State::Ready),queued=bridge.count(Bridge::State::Queued);
    o<<" lifecycle_build_tickets="<<st.starts<<" lifecycle_cancelled="<<st.cancelled<<" lifecycle_queued="<<st.queued<<" lifecycle_coalesced="<<st.coalesced<<" lifecycle_completed="<<st.completed<<" lifecycle_rejected="<<st.rejected<<" lifecycle_overflow="<<st.overflow<<" lifecycle_slots_reused="<<st.reused<<" lifecycle_expired="<<st.expired<<" lifecycle_pending="<<queued<<" lifecycle_storage_bytes="<<sizeof(bridge)<<" lifecycle_worker_cpu_ms="<<queueCpuNs.load()/1000000.0<<" lifecycle_worker_budget_hits="<<workerBudgetHits.load()
    <<" lifecycle_native_publications=0 lifecycle_native_submissions=0 lifecycle_metadata_contract=unresolved lifecycle_framebuilder_contract=unresolved"
    <<" lifecycle_graph_reused="<<graphReused.load()<<" visibility_cache_entries="<<(192-bridge.count(Bridge::State::Free))<<" visibility_cached_complete="<<ready<<" visibility_snapshots_published="<<st.completed<<" visibility_rebuild_invalidated="<<st.cancelled<<" visibility_stale_rejected="<<st.rejected<<" visibility_evictions="<<st.expired<<" visibility_evaluations="<<evaluations.load()<<" visibility_cpu_ms="<<cpuNs.load()/1000000.0<<" visibility_no_camera="<<noCamera.load()
    <<" visibility_camera_section_known="<<latest.cameraKnown<<" visibility_camera_open="<<latest.cameraOpen<<" visibility_graph_sections="<<latest.sections<<" visibility_graph_components="<<latest.components<<" visibility_graph_reachable="<<latest.reachable<<" visibility_isolated_components="<<latest.isolated<<" visibility_isolated_section_candidates="<<latest.isolatedSections<<" visibility_unknown_boundaries="<<latest.unknownEdges<<" visibility_matched_boundary_cells="<<latest.matchedCells<<" visibility_native_skips=0";
    return o.str();
}
std::string debug_line(){std::lock_guard lock(mu);std::ostringstream o;o<<"Graph: "<<latest.sections<<" sections | "<<latest.isolated<<" isolated components\nSnapshots queued: "<<bridge.count(Bridge::State::Queued)<<" | ready: "<<bridge.count(Bridge::State::Ready)<<"\nCamera: "<<(latest.cameraOpen?"open":latest.cameraKnown?"solid - bypass":"unknown - bypass")<<" | actual skips: 0";return o.str();}
}
