#include "renderer/gles_backend.h"
#include "renderer/mesh.h"
#include "renderer/capture_model.h"
#include <iostream>
#include <memory>
#include <thread>
#include <chrono>
using namespace osmium::renderer;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    OsmiumNativeSectionV1 capture{};capture.struct_size=sizeof(capture);capture.capture_ticket=1;capture.world_generation=1;capture.palette_count=2;capture.named_cells=4096;
    std::memcpy(capture.palette[0],"minecraft:air",14);std::memcpy(capture.palette[1],"minecraft:glass",16);
    for(auto& id:capture.names)id=1;for(unsigned i=0;i<16;++i)capture.names[i]=2;
    auto cp=render_capture_model(capture,false);CHECK(cp.result==1&&cp.occupied==16&&cp.vertices>0&&cp.pixels>0&&cp.secondUpload==0);
    capture.names[5]=3;CHECK(render_capture_model(capture,false).result==-1);
    auto r=run_lab(false);std::cout<<"Single section result="<<r.result<<" faces="<<r.faces<<" vertices="<<r.vertices<<" indices="<<r.indices<<" draws="<<r.draws<<" colored_pixels="<<r.pixels<<" buffer_bytes="<<r.gpu_bytes<<'\n';
    CHECK(r.result==1&&r.vertices==24&&r.indices==36&&r.draws==1);
    std::unique_ptr<OsmiumRendererV1,decltype(&osmium_renderer_destroy)> engine(osmium_renderer_create(2),osmium_renderer_destroy);
    CHECK(engine&&osmium_renderer_begin_world(engine.get(),1));
    std::vector<OsmiumVoxelV1> voxels(OSMIUM_VOXEL_COUNT);for(auto& x:voxels)x.kind=OSMIUM_AIR;
    for(unsigned j=0;j<3;++j){
        for(int z=1;z<=16;++z)for(int y=1;y<=16;++y)for(int x=1;x<=16;++x)fill_cube(voxels[x+18*y+324*z],j==1?OSMIUM_CUTOUT_CUBE:OSMIUM_OPAQUE_CUBE,j==1?1:0,j==1?230:30,j==1?20:200,30);
        OsmiumSectionV1 input{sizeof(input),OSMIUM_SNAPSHOT_CERTIFIED,1,j+1,5,0,{j==2?1024:int32_t(j*32),0,0},2,voxels.data()};
        CHECK(osmium_renderer_submit(engine.get(),&input,j));
    }
    std::vector<std::unique_ptr<OsmiumMeshV1,decltype(&osmium_renderer_mesh_release)>> owned;
    for(unsigned i=0;i<1000&&owned.size()<3;++i){if(auto* m=osmium_renderer_take(engine.get()))owned.emplace_back(m,osmium_renderer_mesh_release);else std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    CHECK(owned.size()==3);
    const OsmiumMeshV1* list[]={owned[0].get(),owned[1].get(),owned[2].get()};
    const uint8_t pixelsAtlas[]={255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,0};
    OsmiumGlesConfigV1 c{sizeof(c),128,64,2,1,2,0,5,pixelsAtlas,sizeof(pixelsAtlas)};
    std::unique_ptr<OsmiumGlesV1,decltype(&osmium_renderer_gles_destroy)> target(osmium_renderer_gles_create(&c),osmium_renderer_gles_destroy);
    CHECK(target);
    OsmiumGlesFrameV1 f{};f.struct_size=sizeof(f);f.mesh_count=3;f.world_generation=1;f.source=engine.get();f.meshes=list;
    const float matrix[]={.035f,0,0,0,0,.1f,0,0,0,0,.05f,0,-.84f,-.8f,-.8f,1};std::copy_n(matrix,16,f.view_projection);
    std::array<uint8_t,128*64*4> pixels{};OsmiumGlesStatsV1 stats{};stats.struct_size=sizeof(stats);
    // Reuse the same owned arena across more frames than ring slots.
    for(unsigned i=0;i<6;++i){
        CHECK(osmium_renderer_gles_draw(target.get(),&f,&stats,pixels.data(),pixels.size())==1);
        // Dense cutout must retain internal surfaces: 6 directions * 16 slices.
        std::cout<<"frame "<<i<<" sections="<<stats.sections<<" culled="<<stats.culled<<" vertices="<<stats.vertices<<" indices="<<stats.indices<<" draws="<<stats.draws<<" opaque="<<stats.opaque_indices<<" cutout="<<stats.cutout_indices<<'\n';
        CHECK(stats.sections==2&&stats.culled==1&&stats.vertices==408&&stats.indices==612&&stats.draws==2&&stats.opaque_indices==36&&stats.cutout_indices==576);
        CHECK(i==0?stats.upload_bytes==uint64_t(stats.vertices)*16+uint64_t(stats.indices)*2:stats.upload_bytes==0);
    }
    unsigned red=0,green=0;for(unsigned i=0;i<128*64;++i){red+=pixels[4*i]>180&&pixels[4*i+1]<80;green+=pixels[4*i+1]>150&&pixels[4*i]<80;}
    std::cout<<"Batched sections="<<stats.sections<<" culled="<<stats.culled<<" draws="<<stats.draws<<" red="<<red<<" green="<<green<<" reserved_bytes="<<stats.reserved_buffer_bytes<<'\n';
    CHECK(red>100&&red<green&&green>1000);
    f.relative_origin[0]=16;f.view_projection[12]+=.035f*16;CHECK(osmium_renderer_gles_draw(target.get(),&f,&stats,pixels.data(),pixels.size())==1&&stats.upload_bytes>0);
    const OsmiumMeshV1* duplicate[]={list[0],list[0]};f.mesh_count=2;f.meshes=duplicate;CHECK(osmium_renderer_gles_draw(target.get(),&f,&stats,nullptr,0)==0);
    f.mesh_count=3;f.meshes=list;
    const int32_t origin[]={0,0,0};CHECK(osmium_renderer_invalidate(engine.get(),1,4,0,origin));
    CHECK(osmium_renderer_gles_draw(target.get(),&f,&stats,nullptr,0)==0);
}
