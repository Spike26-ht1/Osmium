#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
namespace osmium {
constexpr std::size_t rgba_half_bytes(unsigned w,unsigned h){
 if(w<32||h<32||w>256||h>256||(w&1)||(h&1))return 0;
 return std::size_t(w/2)*(h/2)*4;
}
inline bool rgba_half(std::span<const uint8_t> source,unsigned w,unsigned h,std::span<uint8_t> destination){
 const auto size=rgba_half_bytes(w,h);
 if(!size||source.size()!=std::size_t(w)*h*4||destination.size()!=size)return false;
 // Distinct caller-owned buffers required. Do not operate in-place or on
 // overlapping spans. This kernel does not allocate native game memory.
 auto a=reinterpret_cast<std::uintptr_t>(source.data()),b=reinterpret_cast<std::uintptr_t>(destination.data());
 if((a<=b&&b-a<source.size())||(b<a&&a-b<destination.size()))return false;
 for(unsigned y=0;y<h/2;++y)for(unsigned x=0;x<w/2;++x){
  auto i=(std::size_t(2*y)*w+2*x)*4;
  auto o=(std::size_t(y)*(w/2)+x)*4;
  for(unsigned channel=0;channel<4;++channel)destination[o+channel]=source[i+channel];
 }
 return true;
}
}
