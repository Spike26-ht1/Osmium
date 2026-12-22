#pragma once
#include <array>
#include <cstdint>
#include <cstddef>

namespace osmium {
// Exact seven native groups: sprite, first Vec3, count (-1 = rest).
struct HudIconGroup { int32_t sprite; uint32_t padding; uint64_t first,count; };
static_assert(sizeof(HudIconGroup)==24);
constexpr uint64_t hud_icon_max_positions=128;
constexpr uint64_t hud_icon_rest=UINT64_MAX;
inline bool hud_group_count(const HudIconGroup& g,uint64_t total,uint64_t& count) {
 if(total>hud_icon_max_positions||g.first>total||g.sprite<0||g.sprite>=20)return false;
 count=g.count==hud_icon_rest?total-g.first:g.count;
 return count<=total-g.first;
}
// Only neighboring, non-empty groups with the exact same sprite and ascending,
// contiguous positions. No sorting, no texture comparison by pointer hash.
inline uint64_t hud_merge_pair(const HudIconGroup& a,const HudIconGroup& b,uint64_t total) {
 uint64_t na=0,nb=0;
 if(!hud_group_count(a,total,na)||!hud_group_count(b,total,nb)||!na||!nb||
    a.sprite!=b.sprite||a.first+na!=b.first)return 0;
 return na+nb;
}
inline bool hud_gpu_duration(uint64_t start,uint64_t end,uint64_t valid_start,uint64_t previous,uint64_t& ns) {
 if(!start||start==previous||start!=valid_start||end<=start||end-start>1000000000ULL)return false;
 ns=end-start;return true;
}
}
