#pragma once
#include <cstdint>
#include <cstddef>
namespace osmium::terrain {
// Candidate native vector header, not a promise of ABI. Never construct
// or mutate a std::vector owned by the game.
struct VectorHeader {uintptr_t begin=0,end=0,capacity=0;};
struct VectorCounts {bool valid=false;size_t size=0,capacity=0;};
constexpr VectorCounts validate_vector(VectorHeader h,size_t stride,size_t maxElements) noexcept {
    if(!stride)return {};
    if(!h.begin&&!h.end&&!h.capacity)return {true,0,0};
    if(!h.begin||h.end<h.begin||h.capacity<h.end||h.begin%4)return {};
    const auto used=h.end-h.begin,reserved=h.capacity-h.begin;
    if(used%stride||reserved%stride||reserved/stride>maxElements)return {};
    return {true,size_t(used/stride),size_t(reserved/stride)};
}
constexpr bool plausible_chunk_origin(int32_t x,int32_t y,int32_t z) noexcept {
    return x>=-30000000&&x<=30000000&&z>=-30000000&&z<=30000000&&y>=-4096&&y<=4096&&x%16==0&&z%16==0;
}
}
