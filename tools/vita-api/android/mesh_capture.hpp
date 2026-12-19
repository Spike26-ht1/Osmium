#pragma once
#include "geometry.hpp"
#include <array>
#include <cstdint>
namespace vita {
// Native vector ranges; checked as integer values before any bounded copy.
struct VectorRange {uintptr_t begin,end,capacity;};
inline bool vector_count(VectorRange v,unsigned stride,uint32_t& count){
 constexpr uintptr_t address_mask=0x00ffffffffffffffULL;
 count=0;v.begin&=address_mask;v.end&=address_mask;v.capacity&=address_mask;
 if(!stride||v.begin>v.end||v.end>v.capacity||(!v.begin&&(v.end||v.capacity))||((v.end-v.begin)%stride)||((v.capacity-v.begin)%stride))return false;
 auto n=(v.end-v.begin)/stride;
 if(n>0x1000000u)return false;
 count=static_cast<uint32_t>(n);return true;
}
// Index references are validated against the actual extent before reading.
inline bool valid_index_prefix(const uint32_t* indices,unsigned n,uint32_t vertices){
 if(!indices||!n||n>96||!vertices)return false;
 for(unsigned i=0;i<n;++i)if(indices[i]>=vertices)return false;
 return true;
}
inline bool summarize_native_triangle_prefix(const float* xyz,unsigned points,VitaMeshSummary& out){
 if(!points||points>96||points%3)return false;
 uint32_t idx[96]{};for(unsigned i=0;i<points;++i)idx[i]=i;
 return analyze_mesh(VITA_MESH_UNKNOWN,xyz,points,idx,points,out);
}
}
