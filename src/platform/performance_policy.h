#pragma once
#include <cstdint>
namespace osmium::live {
constexpr unsigned all_setters=0x0fu,all_caps=0x1f0u;
// Based on the supplied trace, prioritize slots with >70% suppression.
// A heuristic, not evidence of individual time savings.
constexpr unsigned selective_mask=0x156u;
constexpr unsigned selected_mask(bool setters,bool caps,bool selective) noexcept {
    unsigned requested=(setters?all_setters:0u)|(caps?all_caps:0u);
    return selective?requested&selective_mask:requested;
}
constexpr unsigned cohort_index(bool setters,bool caps,bool balanced,bool selective,bool detailed,bool single=false) noexcept {
    unsigned active=(setters?1u:0u)|(caps?2u:0u);
    return active|(active&&balanced?4u:0u)|(active&&selective?8u:0u)|(detailed?16u:0u)|(single?32u:0u);
}
constexpr bool sample_frame(uint64_t sequence,bool detailed) noexcept {
    return detailed||(sequence&15u)==0;
}
}
