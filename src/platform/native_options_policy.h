#pragma once
#include <cstdint>
#include <array>
#include <string_view>
namespace osmium::phase {
// Archived factory: 0=None, 1=Perspective, 2=Orthographic,
// 3=Manhattan, 4=Shadow, 5=NoneAsync. Never override a bypass,
// shadow, orthographic, unknown or already-perspective mode.
constexpr uint8_t culler_mode(uint8_t native,bool requested,bool proven) noexcept {
    return requested&&proven&&native==3?uint8_t(1):native;
}
constexpr bool leaf_identity(uint32_t id,std::string_view key) noexcept {
    return id==40&&key=="gfx_transparentleaves";
}
constexpr bool true_option(std::string_view value) noexcept {
    return value=="1"||value=="true"||value=="YES"||value=="yes";
}
constexpr bool false_option(std::string_view value) noexcept {
    return value=="0"||value=="false"||value=="NO"||value=="no";
}
constexpr uintptr_t branch_target(uintptr_t pc,uint32_t op) noexcept {
    if((op&0xfc000000u)!=0x94000000u)return 0;
    auto raw=op&0x03ffffffu;
    int64_t d=(raw&0x02000000u)?int64_t(raw)-0x04000000LL:int64_t(raw);
    return uintptr_t(int64_t(pc)+d*4);
}
}
