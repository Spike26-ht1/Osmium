#include "renderer/native_replay.h"
#include <iostream>
#include <memory>
#include <array>
using namespace osmium::renderer;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    std::unique_ptr<OsmiumTerrainSceneV1,decltype(&osmium_terrain_scene_destroy)> scene(osmium_terrain_scene_create(4*1024*1024,8),osmium_terrain_scene_destroy);
    CHECK(scene&&osmium_terrain_scene_reset(scene.get(),1,1));
    uint8_t light[]={128,255,255,255},red[]={255,0,0,255},green[]={0,255,0,255,0,255,0,0},blue[]={0,0,255,128};
    OsmiumTerrainMaterialV1 m{sizeof(m),1,0,1,1,1,1,1,.5f,1,0,red,4,light,4};
    CHECK(osmium_terrain_scene_material(scene.get(),&m));m.id=2;m.pass=1;m.atlas_width=2;m.atlas_rgba=green;m.atlas_bytes=8;CHECK(osmium_terrain_scene_material(scene.get(),&m));m.id=3;m.pass=2;m.atlas_width=1;m.atlas_rgba=blue;m.atlas_bytes=4;CHECK(osmium_terrain_scene_material(scene.get(),&m));
    auto quad=[](float z){return std::array<OsmiumTerrainVertexV1,4>{{{{-1,-1,z},{0,0},{0,0},{255,255,255,255}},{{1,-1,z},{1,0},{0,0},{255,255,255,255}},{{1,1,z},{1,1},{0,0},{255,255,255,255}},{{-1,1,z},{0,1},{0,0},{255,255,255,255}}}};};
    auto a=quad(.5f),b=quad(0),c=quad(-.5f);uint32_t ix[]={0,1,2,0,2,3};
    OsmiumTerrainPartV1 parts[]={{1,4,6,a.data(),ix},{2,4,6,b.data(),ix},{3,4,6,c.data(),ix}};
    OsmiumTerrainPublicationV1 p{sizeof(p),3,1,1,1,0,{0,0,0},parts};CHECK(osmium_terrain_scene_publish(scene.get(),&p));
    OsmiumTerrainCameraV1 cam{};cam.struct_size=sizeof(cam);cam.world=1;cam.material_epoch=1;cam.special=1;cam.forward[2]=1;cam.vp[0]=cam.vp[5]=cam.vp[10]=cam.vp[15]=1;
    std::unique_ptr<OsmiumTerrainFrameV1,decltype(&osmium_terrain_frame_release)> frame(osmium_terrain_scene_frame(scene.get(),&cam),osmium_terrain_frame_release);CHECK(frame);
    OsmiumTerrainGpuConfigV1 cfg{sizeof(cfg),64,64,0,1024*1024};
    std::unique_ptr<OsmiumTerrainGpuV1,decltype(&osmium_terrain_gpu_destroy)> gpu(osmium_terrain_gpu_create(&cfg),osmium_terrain_gpu_destroy);CHECK(gpu);
    std::array<uint8_t,64*64*4> pix{};OsmiumTerrainGpuStatsV1 st{};st.struct_size=sizeof(st);
    CHECK(osmium_terrain_gpu_render(gpu.get(),scene.get(),frame.get(),&st,pix.data(),pix.size())==1);
    CHECK(st.draws==3&&st.opaque_draws==1&&st.cutout_draws==1&&st.translucent_draws==1&&st.vertices==12&&st.indices==18);
    auto* left=pix.data()+4*(16+32*64);auto* right=pix.data()+4*(48+32*64);
    std::cout<<"Terrain material pixels left="<<unsigned(left[0])<<','<<unsigned(left[1])<<','<<unsigned(left[2])<<" right="<<unsigned(right[0])<<','<<unsigned(right[1])<<','<<unsigned(right[2])<<'\n';
    CHECK(left[0]<5&&left[1]>120&&left[1]<135&&left[2]>120&&left[2]<135);
    CHECK(right[0]>58&&right[0]<70&&right[1]<5&&right[2]>120&&right[2]<135);
    CHECK(osmium_terrain_gpu_render(gpu.get(),scene.get(),frame.get(),&st,nullptr,0)==1&&st.upload_bytes==0);
    gpu.reset();
    native::FullDraw draw;draw.serial=1;draw.world=1;auto& d=draw.draw;d.flags=OSMIUM_DRAW_MATERIAL|OSMIUM_DRAW_VP|OSMIUM_DRAW_MODEL|OSMIUM_DRAW_GRID|OSMIUM_DRAW_TEXTURE_BINDINGS;d.instances=1;d.index_count=6;d.atlas=1;d.lightmap=2;d.viewport[2]=64;d.viewport[3]=64;d.eye[2]=4;d.model[0]=d.model[5]=d.model[10]=d.model[15]=1;d.model[14]=-4;
    const float vp[]={1,0,0,0,0,1,0,0,0,0,-1.001f,-1,0,0,-.2f,0};std::copy_n(vp,16,d.view_projection);
    for(auto& x:a){OsmiumNativeVertexSampleV1 v{};std::copy_n(x.position,3,v.position);std::copy_n(x.uv,2,v.atlas_uv);std::fill_n(v.color,4,1.f);draw.vertices.push_back(v);}draw.indices.assign(ix,ix+6);
    for(unsigned i=0;i<2;++i){auto& t=draw.textures[i];t.source=i+1;t.width=t.height=1;t.format=0x8058;t.rgba={255,255,255,255};}
    auto replay=replay_native_draw(draw,false);std::cout<<"Native fixture replay "<<replay.result<<" pixels "<<replay.pixels<<" upload "<<replay.upload<<" repeat "<<replay.repeatUpload<<'\n';
    CHECK(replay.result==1&&replay.pixels>0&&replay.vertices==4&&replay.indices==6&&replay.repeatUpload==0);
    draw.textures[1].rgba.clear();CHECK(replay_native_draw(draw,false).result==-2);
}
