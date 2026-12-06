#include "renderer/mesh.h"
#include "renderer/packed_snapshot.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <memory>
using namespace osmium::renderer;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    auto s=std::make_unique<Snapshot>();s->layers=2;s->world=s->gen=s->material=1;
    auto at=[&](int x,int y,int z)->OsmiumVoxelV1&{return s->cells[(x+1)+18*(y+1)+324*(z+1)];};
    for(auto& c:s->cells)c.kind=OSMIUM_AIR;
    auto empty=build(*s);CHECK(empty.status==0&&empty.indices.empty());
    for(int z=0;z<16;++z)for(int y=0;y<16;++y)for(int x=0;x<16;++x)fill_cube(at(x,y,z),OSMIUM_OPAQUE_CUBE,0,255,255,255);
    auto m=build(*s);CHECK(m.status==0&&m.quads==6&&m.visible==1536&&m.hidden==23040&&m.vertices.size()==24&&m.indices.size()==36);
    for(auto i:m.indices)CHECK(i<m.vertices.size());
    for(size_t i=0;i<m.indices.size();i+=3){auto a=m.vertices[m.indices[i]],b=m.vertices[m.indices[i+1]],c=m.vertices[m.indices[i+2]];
        int u[]={int(b.x)-a.x,int(b.y)-a.y,int(b.z)-a.z},v[]={int(c.x)-a.x,int(c.y)-a.y,int(c.z)-a.z};
        int n[]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};CHECK(n[a.face/2]*(a.face%2?1:-1)>0);}
    for(int y=0;y<16;++y)for(int z=0;z<16;++z)at(-1,y,z).kind=OSMIUM_OPAQUE_CUBE;
    m=build(*s);CHECK(m.quads==5&&m.visible==1280);
    at(0,0,0).kind=OSMIUM_UNSUPPORTED;CHECK(build(*s).status==OSMIUM_MESH_FALLBACK);
    for(auto& c:s->cells)c.kind=OSMIUM_AIR;
    fill_cube(at(0,0,0),OSMIUM_OPAQUE_CUBE,0,255,255,255);fill_cube(at(1,0,0),OSMIUM_CUTOUT_CUBE,1,255,255,255);
    m=build(*s);CHECK(m.visible==11&&m.opaque==36&&m.cutout==30);
    at(-1,0,0).kind=OSMIUM_UNKNOWN;m=build(*s);CHECK(!m.haloComplete&&m.visible==11);
    at(1,0,0).kind=OSMIUM_OPAQUE_CUBE;m=build(*s);CHECK(m.quads==10);
    for(auto& c:s->cells)c.kind=OSMIUM_AIR;
    fill_cube(at(0,0,0),OSMIUM_OPAQUE_CUBE,0,255,255,255,false);fill_cube(at(1,0,0),OSMIUM_OPAQUE_CUBE,0,255,255,255,false);CHECK(build(*s).quads==10);
    fill_cube(at(0,0,0),OSMIUM_OPAQUE_CUBE,0,255,255,255,true);fill_cube(at(1,0,0),OSMIUM_OPAQUE_CUBE,0,255,255,255,true);
    CHECK(build(*s).quads==6);at(1,0,0).face[3].rgba[0]=10;CHECK(build(*s).quads==7);
    s->details.resize(4096*6);
    for(auto& a:s->details)for(auto& c:a.rgba)for(auto& v:c)v=255;
    CHECK(build(*s).quads==7);
    auto& a=s->details[3];a.rgba[1][0]=80;a.uv_transform=1;a.diagonal=1;
    auto detailed=build(*s);CHECK(detailed.status==0&&detailed.quads==7);
    bool found=false;for(size_t i=0;i<detailed.vertices.size();i+=4){auto* v=&detailed.vertices[i];
        if(v[0].face==3&&v[1].rgba[0]==80){CHECK(v[0].u==1&&v[0].v==0&&v[1].u==1&&v[1].v==1);CHECK(detailed.indices[i/4*6+2]==i+3);found=true;}}
    CHECK(found);a.uv_transform=8;CHECK(build(*s).status==OSMIUM_MESH_FALLBACK);a.uv_transform=1;
    PackedSnapshot packed;packed.copy_cells(s->cells.data());CHECK(packed.packed()&&packed.bytes()<sizeof(Snapshot));
    auto expanded=packed.unpack();CHECK(expanded&&!std::memcmp(expanded->cells.data(),s->cells.data(),sizeof(s->cells)));
    auto irregular=std::make_unique<Snapshot>();for(unsigned i=0;i<OSMIUM_VOXEL_COUNT;++i)irregular->cells[i].kind=uint8_t(i%2?OSMIUM_AIR:OSMIUM_OPAQUE_CUBE);
    PackedSnapshot alternating;alternating.copy_cells(irregular->cells.data());CHECK(alternating.packed()&&alternating.palette.size()==2);
    expanded=alternating.unpack();CHECK(expanded&&!std::memcmp(expanded->cells.data(),irregular->cells.data(),sizeof(irregular->cells)));
    // More than 256 byte-distinct entries must fall back without loss.
    for(unsigned i=0;i<257;++i){irregular->cells[i].face[0].layer=uint16_t(i);}
    PackedSnapshot raw;raw.copy_cells(irregular->cells.data());CHECK(!raw.packed());
    expanded=raw.unpack();CHECK(expanded&&!std::memcmp(expanded->cells.data(),irregular->cells.data(),sizeof(irregular->cells)));
    float camera[]={100,0,0};CHECK(!visible(s->key,nullptr,camera,16,false)&&visible(s->key,nullptr,camera,16,true));
    std::unique_ptr<OsmiumRendererV1,decltype(&osmium_renderer_destroy)> r(osmium_renderer_create(2),osmium_renderer_destroy);
    CHECK(r&&osmium_renderer_abi()==1&&!osmium_renderer_replacement_ready());CHECK(osmium_renderer_begin_world(r.get(),1));CHECK(osmium_renderer_set_worker_limit(r.get(),1));CHECK(!osmium_renderer_set_worker_limit(r.get(),3));
    OsmiumSectionV1 input{sizeof(input),OSMIUM_SNAPSHOT_CERTIFIED,1,1,1,0,{0,0,0},2,s->cells.data()};
    CHECK(osmium_renderer_submit(r.get(),&input,1));input.build_generation=2;CHECK(osmium_renderer_submit(r.get(),&input,0));CHECK(!osmium_renderer_submit(r.get(),&input,0));CHECK(osmium_renderer_reprioritize(r.get(),1,0,input.origin,0));
    OsmiumQueueStatsV1 queue{};queue.struct_size=sizeof(queue);CHECK(osmium_renderer_queue_stats(r.get(),&queue)&&queue.workers==2&&queue.active_limit==1&&queue.packed_submissions==2);CHECK(osmium_renderer_set_worker_limit(r.get(),2));
    std::unique_ptr<OsmiumMeshV1,decltype(&osmium_renderer_mesh_release)> result(nullptr,osmium_renderer_mesh_release);
    for(int i=0;i<1000&&!result;++i){result.reset(osmium_renderer_take(r.get()));if(!result)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    OsmiumMeshViewV1 view{};view.struct_size=sizeof(view);CHECK(result&&osmium_renderer_mesh_view(result.get(),&view)&&view.build_generation==2&&view.quads==7);
    OsmiumSectionDetailedV1 detailInput{sizeof(detailInput),input,s->details.data()};detailInput.section.build_generation=3;
    CHECK(osmium_renderer_submit_detailed(r.get(),&detailInput,0));CHECK(!osmium_renderer_mesh_current(r.get(),result.get()));result.reset();
    for(int i=0;i<1000&&!result;++i){result.reset(osmium_renderer_take(r.get()));if(!result)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    CHECK(result&&osmium_renderer_mesh_view(result.get(),&view)&&view.build_generation==3);
    const int32_t nearby[]={16,0,0};CHECK(osmium_renderer_invalidate_neighborhood(r.get(),1,4,0,nearby));CHECK(!osmium_renderer_mesh_current(r.get(),result.get()));CHECK(osmium_renderer_begin_world(r.get(),2));CHECK(!osmium_renderer_submit(r.get(),&input,0));
    input.world_generation=2;input.build_generation=1;CHECK(osmium_renderer_submit(r.get(),&input,0));CHECK(osmium_renderer_begin_world(r.get(),3));CHECK(!osmium_renderer_take(r.get()));
}
