#pragma once
#include <cstdint>
namespace osmium::terrain_atlas {
struct Meta { uint32_t w=0,h=0,levels=0,padding=0,shift=0;uint64_t bytes=0; };
constexpr bool power2(uint32_t x){return x&&!(x&(x-1));}
constexpr uint64_t area(Meta m){return uint64_t(m.w)*m.h;}
constexpr bool valid(Meta m){
 return power2(m.w)&&power2(m.h)&&m.w>=64&&m.h>=64&&m.w<=4096&&m.h<=4096&&m.levels>=1&&m.levels<=13&&
        (m.w>>(m.levels-1))&&(m.h>>(m.levels-1))&&m.padding<m.w/2&&m.padding<m.h/2&&m.shift<=1&&m.bytes>0&&m.bytes<=96ull*1024*1024;
}
// One additional native build only; already reduced atlases are left alone.
constexpr uint32_t target(Meta m,uint32_t original){
 if(!valid(m)||m.shift||m.w<128||m.h<128||!original||area(m)>original)return 0;
 auto cap=area(m)/4;
 return cap<original?uint32_t(cap):0;
}
constexpr bool accepted(Meta before,Meta after,uint32_t cap){
 return valid(before)&&valid(after)&&cap&&area(after)<=cap&&after.w<=before.w&&after.h<=before.h&&after.bytes<before.bytes;
}
}
