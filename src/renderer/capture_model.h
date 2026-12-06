#pragma once
#include "osmium/native_capture.h"
#include "mesh.h"
#include <string_view>
namespace osmium::renderer {
// Explicit diagnostic ID model, not the Vanilla material or shape.
inline bool make_capture_model(const OsmiumNativeSectionV1& s,std::vector<OsmiumVoxelV1>& voxels,unsigned& occupied){
    if(s.struct_size!=sizeof(s)||!s.world_generation||!s.capture_ticket||s.palette_count>OSMIUM_CAPTURE_PALETTE||s.named_cells!=4096)return false;
    std::array<std::array<uint8_t,3>,OSMIUM_CAPTURE_PALETTE> colors{};std::array<bool,OSMIUM_CAPTURE_PALETTE> air{};
    for(unsigned id=0;id<s.palette_count;++id){
        auto* p=s.palette[id];size_t n=0;while(n<65&&p[n])++n;if(!n||n==65)return false;
        std::string_view name(p,n);air[id]=name=="minecraft:air";
        uint32_t hash=2166136261u;for(unsigned char c:name)hash=(hash^c)*16777619u;
        colors[id]={uint8_t(80+(hash&127)),uint8_t(80+((hash>>8)&127)),uint8_t(80+((hash>>16)&127))};
    }
    voxels.assign(OSMIUM_VOXEL_COUNT,{});for(auto& v:voxels)v.kind=OSMIUM_AIR;
    occupied=0;
    for(unsigned i=0;i<4096;++i){
        unsigned id=s.names[i];if(!id||id>s.palette_count||s.solid[i]>1)return false;
        if(air[id-1])continue;
        auto [red,green,blue]=colors[id-1];
        if(!s.solid[i]){red=uint8_t((unsigned(red)+180)/2);blue=uint8_t((unsigned(blue)+240)/2);}
        unsigned x=i&15,y=(i>>4)&15,z=i>>8;
        fill_cube(voxels[(x+1)+18*(y+1)+324*(z+1)],OSMIUM_OPAQUE_CUBE,0,red,green,blue);
        ++occupied;
    }
    return true;
}
}
