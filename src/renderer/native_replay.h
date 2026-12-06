#pragma once
#include "native_mesh_decode.h"
#include "osmium/terrain_scene.h"
namespace osmium::renderer {
struct NativeReplay{
    uint64_t serial=0,world=0;
    int result=0;
    uint32_t width=0,height=0,vertices=0,indices=0,pixels=0,pass=0;
    uint64_t upload=0,repeatUpload=0,textureBytes=0;
    std::vector<uint8_t> rgba;
};
OSMIUM_API NativeReplay replay_native_draw(const native::FullDraw&,bool borrow);
}
