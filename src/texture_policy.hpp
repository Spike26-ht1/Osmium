#pragma once
#include <array>
#include <cstdint>
namespace osmium {
struct DdsMipPlan{uint32_t dimension=0,levels=0,top_bytes=0,height=0;};
constexpr DdsMipPlan dds_mip_plan(const std::array<uint32_t,32>& h,uint32_t size){
 if(h[0]!=0x20534444||h[1]!=124||(h[2]&0xa1007)!=0xa1007||h[3]!=h[4]||h[4]<32||h[4]>512||(h[4]&(h[4]-1))||h[6]||h[19]!=32||(h[20]!=4&&h[20]!=5)||h[28]||h[29]||h[30]||(h[27]&0x401008)!=0x401008)return {};
 uint32_t block=h[21]==0x31545844?8:h[21]==0x35545844?16:0;if(!block)return {};
 uint32_t sum=0,top=0,levels=0;
 for(uint32_t n=h[4];n;n>>=1){auto b=(n+3)/4;auto bytes=b*b*block;if(!levels)top=bytes;sum+=bytes;++levels;}
 if(h[5]!=top||h[7]!=levels||size!=128+sum)return {};
 return {h[4],levels,top,h[3]};
}
// Native bimg TEX chunk: 4-byte magic, 24-byte creation record. It contains
// a borrowed Memory pointer; caller reads it only for this synchronous hook.
constexpr uint32_t le16(const std::array<uint8_t,28>& h,unsigned at){return uint32_t(h[at])|(uint32_t(h[at+1])<<8);}
constexpr uint32_t le32(const std::array<uint8_t,28>& h,unsigned at){return le16(h,at)|(le16(h,at+2)<<16);}
constexpr uint64_t tex_payload_ptr(const std::array<uint8_t,28>& h){return uint64_t(le32(h,20))|(uint64_t(le32(h,24))<<32);}
struct OwnedHalfPlan{uint32_t w=0,h=0,bytes=0,half_bytes=0;};
constexpr bool owned_inline(uintptr_t object,uintptr_t data){
 constexpr uintptr_t mask=0x00ffffffffffffffULL;
 object&=mask;data&=mask;
 return object&&object<=mask-16&&data==object+16;
}
constexpr OwnedHalfPlan owned_half_plan(const std::array<uint8_t,28>& h,uint32_t bytes){
 if(le32(h,0)!=0x00584554||!tex_payload_ptr(h)||le16(h,12)!=0||le16(h,14)!=1||h[16]!=1||h[17])return {};
 uint32_t w=le16(h,8),height=le16(h,10),fmt=le32(h,4);
 if((fmt!=66&&fmt!=67)||w!=height||w<32||w>256||(w&(w-1))||bytes!=w*height*4)return {};
 return {w,height,bytes,bytes/4};
}
constexpr void put_le16(std::array<uint8_t,28>& h,unsigned at,uint32_t n){h[at]=uint8_t(n);h[at+1]=uint8_t(n>>8);}
enum class TexReject:unsigned { None,Header,Shape,Format,SingleMip,Levels,Payload };
constexpr uint32_t mip_bytes(uint32_t w,uint32_t h,uint32_t format){
 if(format==66||format==67)return w*h*4;
 uint32_t block=(format==0||format==7||format==8)?8:(format==2||format==9||format==20)?16:0;
 if(!block)return 0;
 return ((w+3)/4)*((h+3)/4)*block;
}
constexpr uint32_t mip_bytes(uint32_t n,uint32_t format){return mip_bytes(n,n,format);}
constexpr bool tex_dimension(uint32_t n){return n>=32&&n<=256&&!(n&(n-1));}
constexpr DdsMipPlan native_tex_plan(const std::array<uint8_t,28>& h,uint32_t size,uint32_t bytes,TexReject* why=nullptr){
 auto reject=[&](TexReject r){if(why)*why=r;return DdsMipPlan{};};
 if(size!=28||le32(h,0)!=0x00584554||!tex_payload_ptr(h))return reject(TexReject::Header);
 uint32_t w=le16(h,8),height=le16(h,10),format=le32(h,4);
 if(!tex_dimension(w)||!tex_dimension(height)||le16(h,12)>1||le16(h,14)!=1||h[17])return reject(TexReject::Shape);
 uint32_t top=mip_bytes(w,height,format);if(!top)return reject(TexReject::Format);
 unsigned levels=h[16];if(levels<2)return reject(TexReject::SingleMip);
 unsigned maximum=0;for(uint32_t n=w>height?w:height;n;n>>=1)++maximum;
 if(levels>maximum)return reject(TexReject::Levels);
 uint32_t sum=0,x=w,y=height;
 for(unsigned i=0;i<levels;++i){sum+=mip_bytes(x,y,format);x=x>1?x/2:1;y=y>1?y/2:1;}
 if(bytes!=sum)return reject(TexReject::Payload);
 if(why)*why=TexReject::None;
 return {w,levels,top,height};
}
}
