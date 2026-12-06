#include "osmium/terrain_scene.h"
#include "mesh.h"
#include "native_render_policy.h"
#include <map>
#include <memory>
#include <mutex>
#include <tuple>
#include <atomic>
#include <cmath>
namespace {
using Vertex=OsmiumTerrainVertexV1;
using Key=std::tuple<int32_t,int32_t,int32_t,int32_t>;
Key key(int32_t d,const int32_t* o){return {d,o[0],o[1],o[2]};}
struct Material{OsmiumTerrainMaterialV1 info{};std::vector<uint8_t> atlas,light;size_t bytes()const{return sizeof(*this)+atlas.capacity()+light.capacity();}};
struct Part{std::shared_ptr<const Material> material;std::vector<Vertex> vertices;std::vector<uint32_t> indices;};
struct Section{
    uint64_t gen=0;int32_t origin[3]{};int32_t dim=0;
    std::vector<Part> parts;float lo[3]{},hi[3]{};
    size_t bytes()const{size_t n=sizeof(*this)+parts.capacity()*sizeof(Part);for(auto& p:parts)n+=p.vertices.capacity()*sizeof(Vertex)+p.indices.capacity()*4;return n;}
};
struct Command{std::shared_ptr<const Section> section;unsigned part=0,first=0,count=0;double depth=0;};
bool finite(const float* p,unsigned n){for(unsigned i=0;i<n;++i)if(!std::isfinite(p[i]))return false;return true;}
bool texture_bytes(uint32_t w,uint32_t h,size_t n){return w&&h&&w<=4096&&h<=4096&&uint64_t(w)*h*4==n&&n<=32u*1024*1024;}
bool vertex_valid(const Vertex& v){return finite(v.position,3)&&finite(v.uv,2)&&finite(v.light_uv,2)&&
    std::all_of(v.position,v.position+3,[](float x){return x>=-32&&x<=48;})&&
    std::all_of(v.uv,v.uv+2,[](float x){return x>=-0.001f&&x<=1.001f;})&&
    std::all_of(v.light_uv,v.light_uv+2,[](float x){return x>=0&&x<=1;});}
bool visible(const Section& s,const OsmiumTerrainCameraV1& c){
    if(c.special)return true;
    double lo[3],hi[3],d2=0;for(unsigned i=0;i<3;++i){double base=double(s.origin[i])-c.relative_origin[i];lo[i]=base+s.lo[i];hi[i]=base+s.hi[i];
        double d=c.eye[i]<lo[i]?lo[i]-c.eye[i]:c.eye[i]>hi[i]?c.eye[i]-hi[i]:0;d2+=d*d;}
    if(c.distance>0&&d2>double(c.distance)*c.distance)return false;
    unsigned outside=63;
    for(unsigned k=0;k<8;++k){double p[]={k&1?hi[0]:lo[0],k&2?hi[1]:lo[1],k&4?hi[2]:lo[2],1.0},q[4]{};
        for(unsigned j=0;j<4;++j)for(unsigned i=0;i<4;++i)q[j]+=c.vp[i*4+j]*p[i];
        unsigned bits=0;for(unsigned i=0;i<3;++i){if(q[i]<-q[3])bits|=1u<<(2*i);if(q[i]>q[3])bits|=2u<<(2*i);}outside&=bits;}
    return !outside;
}
double depth(const Section& s,const Part& p,unsigned first,unsigned count,const OsmiumTerrainCameraV1& c){
    double value=0;
    for(unsigned k=0;k<3;++k){double local=0;
        if(count==3)for(unsigned i=0;i<3;++i)local+=p.vertices[p.indices[first+i]].position[k]/3.0;
        else local=(s.lo[k]+s.hi[k])*0.5;
        value+=(double(s.origin[k])-c.relative_origin[k]+local-c.eye[k])*c.forward[k];}
    return value;
}
std::atomic<uint64_t> serial{0};
}
struct OsmiumTerrainSceneV1{
    std::mutex mu;uint64_t identity=++serial,world=0,epoch=0,sequence=0,revision=0;
    size_t limit=0,bytes=0;uint32_t sectionLimit=0;
    std::map<uint32_t,std::shared_ptr<const Material>> materials;
    std::map<Key,std::shared_ptr<const Section>> sections;
    std::shared_ptr<std::atomic<unsigned>> leases=std::make_shared<std::atomic<unsigned>>(0);
};
struct OsmiumTerrainFrameV1{
    uint64_t owner=0,revision=0;OsmiumTerrainCameraV1 camera{};
    std::vector<Command> commands;
    std::map<uint32_t,std::shared_ptr<const Material>> materials;
    std::shared_ptr<std::atomic<unsigned>> lease;
    ~OsmiumTerrainFrameV1(){if(lease)lease->fetch_sub(1);}
};
extern "C" {
OsmiumTerrainSceneV1* osmium_terrain_scene_create(size_t limit,uint32_t count){
    if(limit<1024*1024||limit>256u*1024*1024||!count||count>4096)return nullptr;
    try{auto s=std::make_unique<OsmiumTerrainSceneV1>();s->limit=limit;s->sectionLimit=count;return s.release();}catch(...){return nullptr;}
}
void osmium_terrain_scene_destroy(OsmiumTerrainSceneV1* s){delete s;}
int osmium_terrain_scene_reset(OsmiumTerrainSceneV1* s,uint64_t world,uint64_t epoch){
    if(!s||!world||!epoch)return 0;std::lock_guard l(s->mu);
    if(world<s->world||(world==s->world&&epoch<=s->epoch))return 0;
    s->world=world;s->epoch=epoch;s->sequence=0;++s->revision;s->bytes=0;s->sections.clear();s->materials.clear();return 1;
}
static int register_material(OsmiumTerrainSceneV1* s,const OsmiumTerrainMaterialV1* m,uint64_t expectedWorld){
    if(!s||!m||m->struct_size!=sizeof(*m)||!m->id||m->pass>2||m->two_sided>1||m->linear_filter>1||
       !std::isfinite(m->alpha_cutoff)||m->alpha_cutoff<0||m->alpha_cutoff>1||!m->atlas_rgba||!m->light_rgba||
       !texture_bytes(m->atlas_width,m->atlas_height,m->atlas_bytes)||!texture_bytes(m->light_width,m->light_height,m->light_bytes))return 0;
    try{std::lock_guard l(s->mu);if(!s->world||(expectedWorld&&s->world!=expectedWorld)||s->epoch!=m->epoch||s->materials.size()>=256||s->materials.count(m->id)||m->atlas_bytes+m->light_bytes>s->limit-s->bytes)return 0;
        auto p=std::make_shared<Material>();p->info=*m;p->atlas.assign(m->atlas_rgba,m->atlas_rgba+m->atlas_bytes);p->light.assign(m->light_rgba,m->light_rgba+m->light_bytes);
        p->info.atlas_rgba=p->atlas.data();p->info.light_rgba=p->light.data();if(p->bytes()>s->limit-s->bytes)return 0;
        s->materials.emplace(m->id,p);s->bytes+=p->bytes();++s->revision;return 1;
    }catch(...){return 0;}
}
int osmium_terrain_scene_material(OsmiumTerrainSceneV1* s,const OsmiumTerrainMaterialV1* m){return register_material(s,m,0);}
int osmium_terrain_scene_publish(OsmiumTerrainSceneV1* s,const OsmiumTerrainPublicationV1* p){
    if(!s||!p||p->struct_size!=sizeof(*p)||!osmium::renderer::origin_valid(p->origin)||p->part_count>32||(!p->parts&&p->part_count))return 0;
    try{std::lock_guard l(s->mu);if(!s->world||s->world!=p->world||s->epoch!=p->material_epoch||p->generation<=s->sequence)return 0;
        auto k=key(p->dimension,p->origin);auto old=s->sections.find(k);if(old==s->sections.end()&&s->sections.size()>=s->sectionLimit)return 0;
        size_t prior=old==s->sections.end()?0:old->second->bytes(),room=s->limit-(s->bytes-prior);
        auto next=std::make_shared<Section>();next->gen=p->generation;next->dim=p->dimension;std::copy_n(p->origin,3,next->origin);
        std::fill_n(next->lo,3,48.f);std::fill_n(next->hi,3,-32.f);next->parts.reserve(p->part_count);
        for(unsigned i=0;i<p->part_count;++i){
            auto& x=p->parts[i];auto m=s->materials.find(x.material);
            if(m==s->materials.end()||!x.vertex_count||x.vertex_count>32768||!x.index_count||x.index_count%3||x.index_count>98304||!x.vertices||!x.indices)return 0;
            size_t cost=size_t(x.vertex_count)*sizeof(Vertex)+size_t(x.index_count)*4;
            if(next->bytes()>room||cost>room-next->bytes())return 0;
            Part q;q.material=m->second;q.vertices.assign(x.vertices,x.vertices+x.vertex_count);q.indices.assign(x.indices,x.indices+x.index_count);
            for(auto& v:q.vertices){if(!vertex_valid(v))return 0;for(unsigned j=0;j<3;++j){next->lo[j]=std::min(next->lo[j],v.position[j]);next->hi[j]=std::max(next->hi[j],v.position[j]);}}
            for(auto index:q.indices)if(index>=q.vertices.size())return 0;
            next->parts.push_back(std::move(q));
        }
        if(next->bytes()>room)return 0;
        s->sections.insert_or_assign(k,next);s->bytes=s->bytes-prior+next->bytes();s->sequence=p->generation;++s->revision;return 1;
    }catch(...){return 0;}
}
int osmium_terrain_scene_invalidate(OsmiumTerrainSceneV1* s,uint64_t world,uint64_t gen,int32_t dim,const int32_t* o){
    if(!s||!osmium::renderer::origin_valid(o))return 0;std::lock_guard l(s->mu);if(!world||s->world!=world||gen<=s->sequence)return 0;
    auto it=s->sections.find(key(dim,o));if(it!=s->sections.end()){s->bytes-=it->second->bytes();s->sections.erase(it);}s->sequence=gen;++s->revision;return 1;
}
OsmiumTerrainFrameV1* osmium_terrain_scene_frame(OsmiumTerrainSceneV1* s,const OsmiumTerrainCameraV1* c){
    if(!s||!c||c->struct_size!=sizeof(*c)||c->special>1||!finite(c->vp,16)||!finite(c->eye,3)||!finite(c->forward,3)||!std::isfinite(c->distance)||c->distance<0)return nullptr;
    double norm=0;for(float x:c->forward)norm+=double(x)*x;if(norm<0.99||norm>1.01)return nullptr;
    try{
        auto f=std::make_unique<OsmiumTerrainFrameV1>();f->camera=*c;std::vector<std::shared_ptr<const Section>> candidates;
        {std::lock_guard l(s->mu);if(!s->world||c->world!=s->world||c->material_epoch!=s->epoch)return nullptr;
            if(s->leases->load()>=2)return nullptr;
            f->lease=s->leases;f->lease->fetch_add(1);f->owner=s->identity;f->revision=s->revision;for(auto& [k,v]:s->sections)if(v->dim==c->dimension)candidates.push_back(v);}
        constexpr size_t maxCommands=131072;
        for(auto& sec:candidates){if(sec->parts.empty()||!visible(*sec,*c))continue;
            for(unsigned i=0;i<sec->parts.size();++i){auto& p=sec->parts[i];auto& m=p.material->info;f->materials.emplace(m.id,p.material);
                unsigned count=uint32_t(p.indices.size());unsigned step=m.pass==OSMIUM_TERRAIN_TRANSLUCENT?3:count;
                if(count/step>maxCommands-f->commands.size())return nullptr;
                for(unsigned at=0;at<count;at+=step)f->commands.push_back({sec,i,at,step,depth(*sec,p,at,step,*c)});
            }
        }
        std::stable_sort(f->commands.begin(),f->commands.end(),[](const Command& a,const Command& b){
            auto& x=a.section->parts[a.part].material->info;auto& y=b.section->parts[b.part].material->info;
            if(x.pass!=y.pass)return x.pass<y.pass;
            if(x.pass==OSMIUM_TERRAIN_TRANSLUCENT)return a.depth>b.depth;
            if(x.id!=y.id)return x.id<y.id;return a.depth<b.depth;
        });
        return f.release();
    }catch(...){return nullptr;}
}
int osmium_terrain_frame_camera(const OsmiumTerrainFrameV1* f,OsmiumTerrainCameraV1* c,uint64_t* owner,uint64_t* revision){
    if(!f||!c||c->struct_size!=sizeof(*c)||!owner||!revision)return 0;*c=f->camera;*owner=f->owner;*revision=f->revision;return 1;
}
uint32_t osmium_terrain_frame_count(const OsmiumTerrainFrameV1* f){return f?uint32_t(f->commands.size()):0;}
int osmium_terrain_frame_draw(const OsmiumTerrainFrameV1* f,uint32_t i,OsmiumTerrainDrawViewV1* v){
    if(!f||!v||v->struct_size!=sizeof(*v)||i>=f->commands.size())return 0;
    auto& c=f->commands[i];auto& p=c.section->parts[c.part];auto& m=p.material->info;
    *v={sizeof(*v),m.pass,m.id,uint32_t(p.vertices.size()),c.count,{c.section->origin[0],c.section->origin[1],c.section->origin[2]},p.vertices.data(),p.indices.data()+c.first};return 1;
}
int osmium_terrain_frame_material(const OsmiumTerrainFrameV1* f,uint32_t id,OsmiumTerrainMaterialV1* m){
    if(!f||!m||m->struct_size!=sizeof(*m))return 0;auto i=f->materials.find(id);if(i==f->materials.end())return 0;*m=i->second->info;return 1;
}
int osmium_terrain_frame_current(OsmiumTerrainSceneV1* s,const OsmiumTerrainFrameV1* f){
    if(!s||!f||s->identity!=f->owner)return 0;std::lock_guard l(s->mu);return s->revision==f->revision;
}
void osmium_terrain_frame_release(OsmiumTerrainFrameV1* f){delete f;}
int osmium_terrain_import_vertices(const OsmiumNativeDrawMeshViewV1* m,OsmiumTerrainVertexV1* out,uint32_t capacity){
    if(!m||m->struct_size!=sizeof(*m)||!m->world_generation||!m->serial||!m->vertices||!m->indices||!out||!m->vertex_count||m->vertex_count>32768||m->vertex_count>capacity||m->index_count!=m->draw.index_count||m->index_count%3||m->index_count>98304)return 0;
    for(unsigned i=0;i<m->index_count;++i)if(m->indices[i]>=m->vertex_count)return 0;
    // Validate all before writing, including packed atlas boundary values.
    auto convert=[](const OsmiumNativeVertexSampleV1& a,Vertex& v){
        std::copy_n(a.position,3,v.position);std::copy_n(a.atlas_uv,2,v.uv);std::copy_n(a.light_uv,2,v.light_uv);
        for(unsigned j=0;j<4;++j){if(!std::isfinite(a.color[j])||a.color[j]<0||a.color[j]>1)return false;v.color[j]=uint8_t(std::lround(a.color[j]*255));}
        return vertex_valid(v);
    };
    for(unsigned i=0;i<m->vertex_count;++i){Vertex v{};if(!convert(m->vertices[i],v))return 0;}
    for(unsigned i=0;i<m->vertex_count;++i)convert(m->vertices[i],out[i]);return 1;
}

int osmium_terrain_scene_publish_native(OsmiumTerrainSceneV1* s,const OsmiumTerrainNativePublicationV1* p){
    using namespace osmium::renderer::native;
    if(!s||!p||p->struct_size!=sizeof(*p)||!p->world||!p->generation||!p->material_epoch||p->part_count>32||(!p->parts&&p->part_count)||!osmium::renderer::origin_valid(p->origin))return 0;
    try{
        std::vector<std::vector<Vertex>> vertices(p->part_count);
        std::vector<OsmiumTerrainPartV1> parts;parts.reserve(p->part_count);
        size_t total=0;constexpr size_t limit=32u*1024*1024;
        for(unsigned i=0;i<p->part_count;++i){
            auto& item=p->parts[i];auto* m=item.draw;
            constexpr unsigned proof=OSMIUM_DRAW_MATERIAL|OSMIUM_DRAW_MODEL|OSMIUM_DRAW_GRID|OSMIUM_DRAW_TEXTURE_BINDINGS;
            if(!m||m->struct_size!=sizeof(*m)||m->world_generation!=p->world||(m->draw.flags&proof)!=proof||
               !m->serial||m->draw.instances!=1||!m->vertex_count||m->vertex_count>32768||m->index_count>98304)return 0;
            int32_t origin[3];if(!grid(m->draw.eye,m->draw.model,origin)||!std::equal(origin,origin+3,p->origin))return 0;
            for(unsigned j=0;j<i;++j)if(p->parts[j].draw->serial==m->serial)return 0;
            size_t bytes=size_t(m->vertex_count)*sizeof(Vertex)+size_t(m->index_count)*4;
            if(bytes>limit-total)return 0;total+=bytes;
            auto& v=vertices[i];v.resize(m->vertex_count);
            if(!osmium_terrain_import_vertices(m,v.data(),m->vertex_count))return 0;
            parts.push_back({item.material,m->vertex_count,m->index_count,v.data(),m->indices});
        }
        OsmiumTerrainPublicationV1 publication{sizeof(publication),p->part_count,p->world,p->generation,p->material_epoch,p->dimension,{p->origin[0],p->origin[1],p->origin[2]},parts.data()};
        return osmium_terrain_scene_publish(s,&publication);
    }catch(...){return 0;}
}
int osmium_terrain_import_material(OsmiumTerrainSceneV1* s,const OsmiumNativeDrawMeshViewV1* mesh,const OsmiumNativeTextureViewV1* atlas,const OsmiumNativeTextureViewV1* light,uint64_t epoch,uint32_t id,uint32_t pass,float cutoff,uint32_t two_sided){
    if(!s||!mesh||mesh->struct_size!=sizeof(*mesh)||!atlas||!light||atlas->struct_size!=sizeof(*atlas)||light->struct_size!=sizeof(*light)||
       !mesh->serial||!mesh->world_generation||atlas->serial!=mesh->serial||light->serial!=mesh->serial||
       atlas->world_generation!=mesh->world_generation||light->world_generation!=mesh->world_generation||
       atlas->source!=mesh->draw.atlas||light->source!=mesh->draw.lightmap||!atlas->source||!light->source||
       atlas->internal_format!=0x8058||light->internal_format!=0x8058||atlas->bytes>SIZE_MAX||light->bytes>SIZE_MAX)return 0;
    // Only level-zero non-mipmapped clamp materials with a single atlas
    // filter mode and linear clamp lightmap match the implemented shader.
    constexpr int nearest=0x2600,linear=0x2601,clamp=0x812f;
    if(atlas->min_filter!=atlas->mag_filter||(atlas->min_filter!=nearest&&atlas->min_filter!=linear)||
       atlas->wrap_s!=clamp||atlas->wrap_t!=clamp||light->min_filter!=linear||light->mag_filter!=linear||light->wrap_s!=clamp||light->wrap_t!=clamp)return 0;
    OsmiumTerrainMaterialV1 m{sizeof(m),id,pass,atlas->width,atlas->height,light->width,light->height,epoch,cutoff,two_sided,uint32_t(atlas->min_filter==linear),atlas->rgba,size_t(atlas->bytes),light->rgba,size_t(light->bytes)};
    return register_material(s,&m,mesh->world_generation);
}
}
