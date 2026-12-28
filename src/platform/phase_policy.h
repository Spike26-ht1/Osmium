#pragma once
#include <cstdint>
#include <array>
#include <cmath>
namespace osmium::phase {
enum class Scene : unsigned { None, Ore, Json };
constexpr bool native_scope_allowed(Scene scene,bool world,bool ore,bool hud) noexcept {
    return scene!=Scene::None&&(world?hud:ore&&scene==Scene::Ore);
}
// Decode the exact ARM64 ADRP + ADD (64 bit, immediate, unshifted) pair.
// The destination of ADRP must be the source of ADD.
constexpr uintptr_t address_pair(uintptr_t pc,uint32_t a,uint32_t b) noexcept {
    if((a&0x9f000000u)!=0x90000000u||(b&0xffc00000u)!=0x91000000u||
       ((b>>5)&31u)!=(a&31u)||(a&31u)==31u)return 0;
    uint32_t imm=((a>>29)&3u)|(((a>>5)&0x7ffffu)<<2);
    int64_t delta=imm>=0x100000u?int64_t(imm)-0x200000:int64_t(imm);
    return uintptr_t(int64_t(pc&~uintptr_t(4095))+delta*4096+((b>>10)&4095u));
}
inline bool valid_eye(const std::array<float,3>& eye,const std::array<float,3>& player) noexcept {
    for(auto v:eye)if(!std::isfinite(v)||std::abs(v)>31000000.f)return false;
    for(auto v:player)if(!std::isfinite(v)||std::abs(v)>31000000.f)return false;
    if(std::abs(eye[1])>100000.f||std::abs(player[1])>100000.f)return false;
    double d=0;for(unsigned i=0;i<3;++i){double v=double(eye[i])-player[i];d+=v*v;}
    return d<=128.0*128.0;
}
}
