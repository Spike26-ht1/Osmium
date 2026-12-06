#include "native_replay.h"
#include <memory>
namespace osmium::renderer {
NativeReplay replay_native_draw(const native::FullDraw& input,bool borrow){
    NativeReplay out;out.serial=input.serial;out.world=input.world;
    const auto& d=input.draw;
    constexpr unsigned need=OSMIUM_DRAW_MATERIAL|OSMIUM_DRAW_VP|OSMIUM_DRAW_MODEL|OSMIUM_DRAW_TEXTURE_BINDINGS;
    if((d.flags&need)!=need||!input.world||!input.serial||d.instances!=1||!native::perspective(d.view_projection)||!native::finite(d.model,16)){out.result=-1;return out;}
    const auto& a=input.textures[0];const auto& l=input.textures[1];
    auto image_ok=[](const native::TextureImage& t){return t.width&&t.height&&t.format==0x8058&&uint64_t(t.width)*t.height*4==t.rgba.size();};
    if(!image_ok(a)||!image_ok(l)||a.source!=d.atlas||l.source!=d.lightmap){out.result=-2;return out;}
    if(input.vertices.empty()||input.vertices.size()>32768||input.indices.empty()||input.indices.size()!=d.index_count||input.indices.size()>98304){out.result=-3;return out;}
    std::vector<OsmiumTerrainVertexV1> vertices(input.vertices.size());
    OsmiumNativeDrawMeshViewV1 v{sizeof(v),uint32_t(input.vertices.size()),uint32_t(input.indices.size()),input.serial,input.world,d,input.vertices.data(),input.indices.data()};
    if(!osmium_terrain_import_vertices(&v,vertices.data(),uint32_t(vertices.size()))){out.result=-4;return out;}
    // A diagnostic material approximation of the observed draw. Do not
    // certify native opacity, fog, animation, mipmaps or light semantics.
    out.pass=d.blend?OSMIUM_TERRAIN_TRANSLUCENT:OSMIUM_TERRAIN_CUTOUT;
    std::unique_ptr<OsmiumTerrainSceneV1,decltype(&osmium_terrain_scene_destroy)> scene(osmium_terrain_scene_create(64u*1024*1024,1),osmium_terrain_scene_destroy);
    if(!scene||!osmium_terrain_scene_reset(scene.get(),input.world,1)){out.result=-5;return out;}
    OsmiumTerrainMaterialV1 mat{sizeof(mat),1,out.pass,a.width,a.height,l.width,l.height,1,.5f,uint32_t(!d.cull),uint32_t(a.magFilter==0x2601),a.rgba.data(),a.rgba.size(),l.rgba.data(),l.rgba.size()};
    if(!osmium_terrain_scene_material(scene.get(),&mat)){out.result=-6;return out;}
    OsmiumTerrainPartV1 part{1,uint32_t(vertices.size()),uint32_t(input.indices.size()),vertices.data(),input.indices.data()};
    // This is an isolated one-draw scene in local coordinates, not a
    // native publication manifest. The real model transform goes in VP.
    OsmiumTerrainPublicationV1 pub{sizeof(pub),1,input.world,1,1,0,{0,0,0},&part};
    if(!osmium_terrain_scene_publish(scene.get(),&pub)){out.result=-7;return out;}
    OsmiumTerrainCameraV1 camera{};camera.struct_size=sizeof(camera);camera.world=input.world;camera.material_epoch=1;camera.special=1;
    native::multiply(d.view_projection,d.model,camera.vp);
    double norm=0;for(unsigned i=0;i<3;++i)norm+=double(camera.vp[i*4+3])*camera.vp[i*4+3];
    if(norm<0.25||norm>4){out.result=-8;return out;}
    for(unsigned i=0;i<3;++i)camera.forward[i]=float(camera.vp[i*4+3]/std::sqrt(norm));
    // Translation-only native model is the camera-relative section proof.
    int32_t origin[3];if(!native::grid(d.eye,d.model,origin)){out.result=-8;return out;}
    for(unsigned i=0;i<3;++i)camera.eye[i]=-d.model[12+i];
    std::unique_ptr<OsmiumTerrainFrameV1,decltype(&osmium_terrain_frame_release)> frame(osmium_terrain_scene_frame(scene.get(),&camera),osmium_terrain_frame_release);
    if(!frame||!osmium_terrain_frame_count(frame.get())){out.result=-9;return out;}
    if(d.viewport[2]<=0||d.viewport[3]<=0){out.result=-10;return out;}
    float scale=std::min(1.f,384.f/float(std::max(d.viewport[2],d.viewport[3])));
    out.width=std::max(1u,uint32_t(d.viewport[2]*scale));out.height=std::max(1u,uint32_t(d.viewport[3]*scale));
    OsmiumTerrainGpuConfigV1 cfg{sizeof(cfg),out.width,out.height,uint32_t(borrow),40u*1024*1024};
    std::unique_ptr<OsmiumTerrainGpuV1,decltype(&osmium_terrain_gpu_destroy)> gpu(osmium_terrain_gpu_create(&cfg),osmium_terrain_gpu_destroy);
    if(!gpu){out.result=-11;return out;}
    out.rgba.resize(size_t(out.width)*out.height*4);
    OsmiumTerrainGpuStatsV1 st{};st.struct_size=sizeof(st);
    if(osmium_terrain_gpu_render(gpu.get(),scene.get(),frame.get(),&st,out.rgba.data(),out.rgba.size())!=1){out.rgba.clear();out.result=-12;return out;}
    out.vertices=st.vertices;out.indices=st.indices;out.upload=st.upload_bytes;out.textureBytes=st.texture_bytes;
    for(size_t i=0;i<out.rgba.size();i+=4)if(out.rgba[i]||out.rgba[i+1]||out.rgba[i+2])++out.pixels;
    if(osmium_terrain_gpu_render(gpu.get(),scene.get(),frame.get(),&st,nullptr,0)!=1){out.rgba.clear();out.result=-13;return out;}
    out.repeatUpload=st.upload_bytes;out.result=out.repeatUpload? -14:out.pixels?1:2; // blank may be legitimately occluded/outside
    return out;
}
}
