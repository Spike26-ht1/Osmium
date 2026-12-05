#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <string_view>
#include "cave_policy.h"
namespace osmium::terrain {
constexpr bool leaf_name(std::string_view n){
    constexpr std::string_view names[]={"minecraft:oak_leaves","minecraft:spruce_leaves","minecraft:birch_leaves","minecraft:jungle_leaves","minecraft:acacia_leaves","minecraft:dark_oak_leaves","minecraft:azalea_leaves","minecraft:azalea_leaves_flowered","minecraft:mangrove_leaves","minecraft:cherry_leaves","minecraft:pale_oak_leaves","minecraft:leaves","minecraft:leaves2"};
    for(auto a:names)if(a==n)return true;return false;
}
constexpr bool unit_cube(const std::array<float,6>& a){
    return a[0]==0&&a[1]==0&&a[2]==0&&a[3]==1&&a[4]==1&&a[5]==1;
}
inline bool integer_position(const std::array<float,3>& p,Pos& out){
    for(float x:p)if(!std::isfinite(x)||x< -30000000.f||x>30000000.f||std::floor(x)!=x)return false;
    out={int32_t(p[0]),int32_t(p[1]),int32_t(p[2])};return true;
}
constexpr bool in_section(Pos p,Pos o){
    return int64_t(p.x)-o.x>=0&&int64_t(p.x)-o.x<16&&int64_t(p.y)-o.y>=0&&int64_t(p.y)-o.y<16&&int64_t(p.z)-o.z>=0&&int64_t(p.z)-o.z<16;
}
constexpr Pos neighbor(Pos p,unsigned f){
    switch(f){case 0:--p.y;break;case 1:++p.y;break;case 2:--p.z;break;case 3:++p.z;break;case 4:--p.x;break;case 5:++p.x;break;}return p;
}
constexpr bool same_leaf_face(bool requested,bool scope,bool named,bool fullCube,bool sourceMatch,bool sameState,bool internalTexture,bool sameSection){
    return requested&&scope&&named&&fullCube&&sourceMatch&&sameState&&!internalTexture&&sameSection;
}
}
