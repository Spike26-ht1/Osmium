#include "mesh.h"
#include "packed_snapshot.h"
#include <mutex>
#include <condition_variable>
#include <thread>
#include <memory>
#include <atomic>
using namespace osmium::renderer;
namespace {std::atomic<uint64_t> engineSerial{0};}
struct OsmiumMeshV1{Mesh mesh;uint64_t owner=0;};
struct OsmiumRendererV1{
    struct Slot{bool used=false,building=false;Key key{};uint64_t gen=0,runningGen=0;uint32_t priority=0;std::unique_ptr<PackedSnapshot> pending;std::unique_ptr<OsmiumMeshV1> ready;};
    std::array<Slot,16> slots{};
    std::mutex mu;std::condition_variable cv;std::vector<std::thread> threads;
    const uint64_t identity=++engineSerial;unsigned inFlight=0,workerCount=1,activeLimit=1;uint64_t inFlightBytes=0,compressed=0,raw=0;
    bool stop=false;uint64_t world=0,sequence=0,submitted=0,completed=0,obsolete=0,rejected=0;
    ~OsmiumRendererV1(){ {std::lock_guard l(mu);stop=true;cv.notify_all();}for(auto& t:threads)if(t.joinable())t.join();}
    Slot* find(Key k){for(auto& s:slots)if(s.used&&s.key==k)return &s;return nullptr;}
    void run(){
        for(;;){
            std::unique_ptr<PackedSnapshot> input;
            {std::unique_lock l(mu);cv.wait(l,[&]{if(stop)return true;if(inFlight>=activeLimit)return false;for(auto& s:slots)if(s.pending&&!s.building)return true;return false;});if(stop)return;
                Slot* next=nullptr;for(auto& s:slots)if(s.pending&&!s.building&&(!next||s.priority<next->priority||(s.priority==next->priority&&s.gen<next->gen)))next=&s;
                if(!next)continue;
                input=std::move(next->pending);next->building=true;next->runningGen=input->gen;++inFlight;inFlightBytes+=input->bytes()+sizeof(Snapshot);
            }
            const auto accounted=input->bytes()+sizeof(Snapshot);
            std::unique_ptr<OsmiumMeshV1> result;
            try{auto expanded=input->unpack();if(expanded){result=std::make_unique<OsmiumMeshV1>();result->mesh=build(*expanded);result->owner=identity;}}catch(...){}
            {std::lock_guard l(mu);--inFlight;inFlightBytes-=accounted;auto* s=find(input->key);
                if(s&&world==input->world&&s->building&&s->runningGen==input->gen){
                    s->building=false;
                    if(s->gen==input->gen&&result){s->ready=std::move(result);++completed;}else ++obsolete;
                }else ++obsolete;cv.notify_all();}
        }
    }
};
extern "C" {
uint32_t osmium_renderer_abi(){return OSMIUM_RENDERER_ABI;}
OsmiumRendererV1* osmium_renderer_create(uint32_t workers){
    if(workers<1||workers>2)return nullptr;
    try{auto r=std::make_unique<OsmiumRendererV1>();r->workerCount=r->activeLimit=workers;for(unsigned i=0;i<workers;++i)r->threads.emplace_back([p=r.get()]{p->run();});return r.release();}catch(...){return nullptr;}
}
void osmium_renderer_destroy(OsmiumRendererV1* r){delete r;}
int osmium_renderer_begin_world(OsmiumRendererV1* r,uint64_t gen){
    if(!r||!gen)return 0;
    std::lock_guard l(r->mu);if(gen<=r->world)return 0;
    for(auto& s:r->slots)s={};
    r->world=gen;r->sequence=0;r->cv.notify_all();return 1;
}
static int submit_impl(OsmiumRendererV1* r,const OsmiumSectionV1* p,const OsmiumFaceDetailV1* details,uint32_t priority){
    if(!r||!p||p->struct_size!=sizeof(*p)||p->flags!=OSMIUM_SNAPSHOT_CERTIFIED||!p->voxels||!origin_valid(p->origin)||!p->material_generation||!p->texture_layers||p->texture_layers>65536)return 0;
    try{auto in=std::make_unique<PackedSnapshot>();in->key={p->dimension,{p->origin[0],p->origin[1],p->origin[2]}};in->world=p->world_generation;in->gen=p->build_generation;in->material=p->material_generation;in->layers=p->texture_layers;
        in->copy_cells(p->voxels);if(details)in->details.assign(details,details+4096*6);
        std::lock_guard l(r->mu);if(!r->world||r->world!=in->world||in->gen<=r->sequence){++r->rejected;return 0;}
        auto* s=r->find(in->key);if(!s)for(auto& x:r->slots)if(!x.used){s=&x;break;}
        if(!s){++r->rejected;return 0;}
        if(s->pending||s->ready)++r->obsolete;
        s->used=true;s->key=in->key;s->gen=in->gen;s->priority=priority;s->ready.reset();if(in->packed())++r->compressed;else ++r->raw;s->pending=std::move(in);
        r->sequence=s->gen;++r->submitted;r->cv.notify_one();return 1;
    }catch(...){return 0;}
}
int osmium_renderer_submit(OsmiumRendererV1* r,const OsmiumSectionV1* p,uint32_t priority){return submit_impl(r,p,nullptr,priority);}
int osmium_renderer_submit_detailed(OsmiumRendererV1* r,const OsmiumSectionDetailedV1* p,uint32_t priority){
    if(!p||p->struct_size!=sizeof(*p)||!p->details)return 0;
    return submit_impl(r,&p->section,p->details,priority);
}
int osmium_renderer_invalidate_neighborhood(OsmiumRendererV1* r,uint64_t world,uint64_t gen,int32_t dim,const int32_t* origin){
    if(!r||!origin_valid(origin))return 0;
    std::lock_guard l(r->mu);if(r->world!=world||!world||gen<=r->sequence)return 0;
    for(auto& s:r->slots)if(s.used&&s.key.dimension==dim){bool near=true;
        for(unsigned i=0;i<3;++i)if(std::abs(int64_t(s.key.origin[i])-origin[i])>16)near=false;
        if(near){if(s.pending||s.ready)++r->obsolete;s={};}}
    r->sequence=gen;r->cv.notify_all();return 1;
}
int osmium_renderer_invalidate(OsmiumRendererV1* r,uint64_t world,uint64_t gen,int32_t dim,const int32_t* origin){
    if(!r||!origin_valid(origin))return 0;
    std::lock_guard l(r->mu);if(r->world!=world||!world||gen<=r->sequence)return 0;
    Key k{dim,{origin[0],origin[1],origin[2]}};if(auto* s=r->find(k)){if(s->pending||s->ready)++r->obsolete;*s={};}r->sequence=gen;return 1;
}
OsmiumMeshV1* osmium_renderer_take(OsmiumRendererV1* r){
    if(!r)return nullptr;
    std::lock_guard l(r->mu);OsmiumRendererV1::Slot* best=nullptr;for(auto& s:r->slots)if(s.ready&&(!best||s.priority<best->priority))best=&s;return best?best->ready.release():nullptr;
}
int osmium_renderer_mesh_view(const OsmiumMeshV1* h,OsmiumMeshViewV1* v){
    if(!h||!v||v->struct_size!=sizeof(*v))return 0;
    auto& m=h->mesh;
    *v={sizeof(*v),m.status,m.world,m.gen,m.material,m.key.dimension,{m.key.origin[0],m.key.origin[1],m.key.origin[2]},uint32_t(m.vertices.size()),uint32_t(m.indices.size()),m.opaque,m.cutout,m.visible,m.hidden,m.quads,uint32_t(m.haloComplete),m.vertices.data(),m.indices.data()};return 1;
}
void osmium_renderer_mesh_release(OsmiumMeshV1* h){delete h;}
uint64_t osmium_renderer_instance_id(const OsmiumRendererV1* r){return r?r->identity:0;}
int osmium_renderer_mesh_current(OsmiumRendererV1* r,const OsmiumMeshV1* h){
    if(!r||!h||h->owner!=r->identity)return 0;
    std::lock_guard l(r->mu);auto* s=r->find(h->mesh.key);
    return s&&r->world==h->mesh.world&&s->gen==h->mesh.gen;
}
int osmium_renderer_stats(OsmiumRendererV1* r,OsmiumRendererStatsV1* s){
    if(!r||!s||s->struct_size!=sizeof(*s))return 0;
    std::lock_guard l(r->mu);*s={sizeof(*s),0,0,r->inFlight,0,r->submitted,r->completed,r->obsolete,r->rejected,sizeof(*r)+r->inFlightBytes};
    for(auto& x:r->slots){s->slots+=x.used;s->pending+=bool(x.pending);s->ready+=bool(x.ready);if(x.pending)s->cpu_bytes+=x.pending->bytes();if(x.ready)s->cpu_bytes+=sizeof(OsmiumMeshV1)+x.ready->mesh.vertices.capacity()*sizeof(OsmiumVertexV1)+x.ready->mesh.indices.capacity()*sizeof(uint32_t);}return 1;
}
int osmium_renderer_set_worker_limit(OsmiumRendererV1* r,uint32_t limit){if(!r||!limit||limit>r->workerCount)return 0;std::lock_guard l(r->mu);r->activeLimit=limit;r->cv.notify_all();return 1;}
int osmium_renderer_reprioritize(OsmiumRendererV1* r,uint64_t world,int32_t dimension,const int32_t* origin,uint32_t priority){if(!r||!origin_valid(origin))return 0;std::lock_guard l(r->mu);if(!world||world!=r->world)return 0;auto* s=r->find({dimension,{origin[0],origin[1],origin[2]}});if(!s)return 0;s->priority=priority;r->cv.notify_all();return 1;}
int osmium_renderer_queue_stats(OsmiumRendererV1* r,OsmiumQueueStatsV1* out){if(!r||!out||out->struct_size!=sizeof(*out))return 0;std::lock_guard l(r->mu);*out={sizeof(*out),r->workerCount,r->activeLimit,r->compressed,r->raw,0,0};for(auto& s:r->slots)if(s.pending){out->queued_bytes+=s.pending->bytes();out->queued_raw_equivalent+=sizeof(Snapshot)+s.pending->details.capacity()*sizeof(OsmiumFaceDetailV1);}return 1;}
int osmium_renderer_replacement_ready(){return 0;}
}
