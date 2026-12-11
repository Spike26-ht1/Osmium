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
// Native bimg TEX chunk: 4-byte magic, 24-byte creation record. It contains
// a borrowed Memory pointer; caller reads it only for this synchronous hook.
constexpr uint32_t le16(const std::array<uint8_t,28>& h,unsigned at){return uint32_t(h[at])|(uint32_t(h[at+1])<<8);}
constexpr uint32_t le32(const std::array<uint8_t,28>& h,unsigned at){return le16(h,at)|(le16(h,at+2)<<16);}
constexpr uint64_t tex_payload_ptr(const std::array<uint8_t,28>& h){return uint64_t(le32(h,20))|(uint64_t(le32(h,24))<<32);}
constexpr uint32_t mip_bytes(uint32_t n,uint32_t format){
 if(format==66||format==67)return n*n*4;
 uint32_t block=(format==0||format==7||format==8)?8:(format==2||format==9||format==20)?16:0;
 if(!block)return 0;
 uint32_t b=(n+3)/4;return b*b*block;
}
constexpr DdsMipPlan native_tex_plan(const std::array<uint8_t,28>& h,uint32_t size,uint32_t bytes){
 if(size!=28||le32(h,0)!=0x00584554||le16(h,8)!=le16(h,10)||le16(h,12)!=1||le16(h,14)!=1||h[17]||!tex_payload_ptr(h))return {};
 uint32_t n=le16(h,8),format=le32(h,4);
 // Exclude large atlases and non-power-of-two resources. No render target
 // flags, no empty payload, no partial mip chain.
 if(n<32||n>256||(n&(n-1)))return {};
 uint32_t sum=0,levels=0,top=mip_bytes(n,format);if(!top)return {};
 for(uint32_t d=n;d;d>>=1){sum+=mip_bytes(d,format);++levels;}
 if(h[16]!=levels||bytes!=sum)return {};
 return {n,levels,top};
}
}
