#pragma once
#include <cstdint>
namespace osmium::evidence {
constexpr const char* state(bool implemented,bool available,bool requested,uint64_t raw,uint64_t eligible,uint64_t effect,bool quarantined=false,bool preview=false) noexcept {
    if(!implemented)return "not_integrated";
    if(!available)return "unavailable";
    if(quarantined)return "quarantined";
    if(!requested)return "off";
    if(!raw)return "no_callback";
    if(!eligible)return "no_eligible_work";
    if(!effect)return "no_effect";
    return preview?"preview_observed":"effect_observed";
}
constexpr unsigned feature_mask(bool leaves,bool query,bool cave,bool hud,bool ore,bool debug) noexcept {
    return (leaves?1u:0u)|(query?2u:0u)|(cave?4u:0u)|(hud?8u:0u)|(ore?16u:0u)|(debug?32u:0u);
}
}
