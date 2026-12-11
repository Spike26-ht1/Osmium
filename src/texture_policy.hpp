#pragma once
#include <array>
#include <cstdint>
namespace osmium {
struct DdsMipPlan{uint32_t dimension=0,levels=0,top_bytes=0;};
constexpr DdsMipPlan dds_mip_plan(const std::array<uint32_t,32>& h,uint32_t size){
 if(h[0]!=0x20534444||h[1]!=124||(h[2]&0xa1007)!=0xa1007||h[3]!=h[4]||h[4]<32||h[4]>512||(h[4]&(h[4]-1))||h[6]||h[19]!=32||(h[20]!=4&&h[20]!=5)||h[28]||h[29]||h[30]||(h[27]&0x401008)!=0x401008)return {};
 uint32_t block=h[21]==0x31545844?8:h[21]==0x35545844?16:0;if(!block)return {};
 uint32_t sum=0,top=0,levels=0;
 for(uint32_t n=h[4];n;n>>=1){auto b=(n+3)/4;auto bytes=b*b*block;if(!levels)top=bytes;sum+=bytes;++levels;}
 if(h[5]!=top||h[7]!=levels||size!=128+sum)return {};
 return {h[4],levels,top};
}
}
