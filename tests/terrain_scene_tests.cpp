#include "osmium/terrain_scene.h"
#include <iostream>
#include <memory>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    std::unique_ptr<OsmiumTerrainSceneV1,decltype(&osmium_terrain_scene_destroy)> s(osmium_terrain_scene_create(4*1024*1024,8),osmium_terrain_scene_destroy);
    CHECK(s&&osmium_terrain_scene_reset(s.get(),1,1));
    uint8_t white[]={255,255,255,255},glass[]={40,120,200,128};
    OsmiumTerrainMaterialV1 m{};m.struct_size=sizeof(m);m.id=1;m.epoch=1;m.pass=0;m.atlas_width=m.atlas_height=m.light_width=m.light_height=1;
    m.atlas_rgba=m.light_rgba=white;m.atlas_bytes=m.light_bytes=4;m.two_sided=1;
    CHECK(osmium_terrain_scene_material(s.get(),&m));m.id=2;m.pass=2;m.atlas_rgba=glass;CHECK(osmium_terrain_scene_material(s.get(),&m));CHECK(!osmium_terrain_scene_material(s.get(),&m));
    OsmiumTerrainVertexV1 v[]={{{0,0,0},{0,0},{0,0},{255,255,255,255}},{{1,0,0},{1,0},{0,0},{255,255,255,255}},{{0,1,0},{0,1},{0,0},{255,255,255,255}}};
    uint32_t ix[]={0,1,2};OsmiumTerrainPartV1 parts[]={{1,3,3,v,ix},{2,3,3,v,ix}};
    OsmiumTerrainPublicationV1 p{sizeof(p),2,1,1,1,0,{0,0,0},parts};
    CHECK(osmium_terrain_scene_publish(s.get(),&p));p.generation=2;p.origin[2]=16;CHECK(osmium_terrain_scene_publish(s.get(),&p));
    p.generation=3;ix[0]=9;CHECK(!osmium_terrain_scene_publish(s.get(),&p));ix[0]=0;
    OsmiumTerrainCameraV1 c{};c.struct_size=sizeof(c);c.world=1;c.material_epoch=1;c.special=1;c.forward[2]=1;c.vp[0]=c.vp[5]=c.vp[10]=c.vp[15]=1;
    using Frame=std::unique_ptr<OsmiumTerrainFrameV1,decltype(&osmium_terrain_frame_release)>;
    Frame f(osmium_terrain_scene_frame(s.get(),&c),osmium_terrain_frame_release);
    CHECK(f&&osmium_terrain_frame_count(f.get())==4&&osmium_terrain_frame_current(s.get(),f.get()));
    OsmiumTerrainDrawViewV1 d{};d.struct_size=sizeof(d);CHECK(osmium_terrain_frame_draw(f.get(),2,&d)&&d.pass==2&&d.origin[2]==16);CHECK(osmium_terrain_frame_draw(f.get(),3,&d)&&d.origin[2]==0);
    Frame f2(osmium_terrain_scene_frame(s.get(),&c),osmium_terrain_frame_release);CHECK(f2&&!osmium_terrain_scene_frame(s.get(),&c));f2.reset();
    CHECK(osmium_terrain_scene_invalidate(s.get(),1,4,0,p.origin));CHECK(!osmium_terrain_frame_current(s.get(),f.get()));CHECK(osmium_terrain_frame_draw(f.get(),2,&d)&&d.origin[2]==16);
    c.special=0;c.distance=8;Frame f3(osmium_terrain_scene_frame(s.get(),&c),osmium_terrain_frame_release);CHECK(f3&&osmium_terrain_frame_count(f3.get())==2);
}
