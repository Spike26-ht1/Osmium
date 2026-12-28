#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <limits>

namespace osmium {
struct HudIconGroup { int32_t sprite; uint32_t padding; uint64_t first,count; };
static_assert(sizeof(HudIconGroup)==24);
constexpr uint64_t hud_icon_max_positions=128;
constexpr uint64_t hud_icon_rest=UINT64_MAX;

inline bool hud_group_count(const HudIconGroup& g,uint64_t& count) noexcept {
 if(g.sprite<0||g.sprite>=20||g.first>hud_icon_max_positions||g.count==hud_icon_rest)return false;
 count=g.count;
 return count<=hud_icon_max_positions-g.first;
}
inline uint64_t hud_merge_pair(const HudIconGroup& a,const HudIconGroup& b) noexcept {
 uint64_t na=0,nb=0;
 if(!hud_group_count(a,na)||!hud_group_count(b,nb)||!na||!nb||
    a.sprite!=b.sprite||a.first+na!=b.first)return 0;
 return na+nb;
}
inline bool hud_checked_add(uintptr_t base,uintptr_t offset,uintptr_t& out) noexcept {
 if(base>std::numeric_limits<uintptr_t>::max()-offset)return false;
 out=base+offset;return true;
}
inline bool hud_vertex_address(uintptr_t base,uint64_t first,uintptr_t& out) noexcept {
 if(first>std::numeric_limits<uintptr_t>::max()/12u)return false;
 return hud_checked_add(base,uintptr_t(first*12u),out);
}
inline bool hud_gpu_duration(uint64_t start,uint64_t end,uint64_t valid_start,uint64_t previous,uint64_t& ns) {
 if(!start||start==previous||start!=valid_start||end<=start||end-start>1000000000ULL)return false;
 ns=end-start;return true;
}
}
