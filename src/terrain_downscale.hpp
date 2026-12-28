#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <utility>
#include <vector>
namespace osmium::terrain {
struct Source {unsigned width=0,height=0;std::size_t stride=0;std::span<const std::uint8_t> rgba;bool terrain_color_certified=false,static_tile_certified=false;};
struct Image {unsigned width=0,height=0;std::vector<std::uint8_t> rgba;};
enum class Result { reduced,unsupported,invalid,alpha_detail,no_memory };
inline double linear(unsigned v) noexcept {
 const double s=v/255.0;return s<=0.04045?s/12.92:std::pow((s+0.055)/1.055,2.4);
}
inline std::uint8_t srgb(double x) noexcept {
 x=std::clamp(x,0.0,1.0);const double s=x<=0.0031308?12.92*x:1.055*std::pow(x,1.0/2.4)-0.055;
 return static_cast<std::uint8_t>(std::lround(s*255.0));
}
// CPU experiment only. Assumes four 8-bit channels and tests the sRGB
// filtering policy; the caller must NOT infer terrain provenance or
// upload eligibility from a successful result.
inline Result half_impl(const Source& in,Image& out,bool allow_alpha_filter){
 if(in.width<32||in.height<32||in.width>1024||in.height>1024||(in.width&1)||(in.height&1))return Result::unsupported;
 const std::size_t row=std::size_t(in.width)*4;
 if(!in.rgba.data()||in.stride<row||in.stride>std::numeric_limits<std::size_t>::max()/in.height||
    in.rgba.size()<in.stride*(in.height-1)+row)return Result::invalid;
 const auto* src=in.rgba.data();bool opaque=true;
 for(unsigned y=0;y<in.height&&opaque;++y)for(unsigned x=0;x<in.width;++x)if(src[y*in.stride+4*x+3]!=255){opaque=false;break;}
 if(!opaque&&!allow_alpha_filter)for(unsigned y=0;y<in.height;y+=2)for(unsigned x=0;x<in.width;x+=2){
  const auto* a=src+y*in.stride+4*x;const auto* b=a+in.stride;
  for(unsigned k=0;k<4;++k)if(a[k]!=a[k+4]||a[k]!=b[k]||a[k]!=b[k+4])return Result::alpha_detail;
 }
 Image next;next.width=in.width/2;next.height=in.height/2;
 try{next.rgba.resize(std::size_t(next.width)*next.height*4);}catch(const std::bad_alloc&){return Result::no_memory;}
 static const auto lut=[](){std::array<double,256> values{};for(unsigned i=0;i<256;++i)values[i]=linear(i);return values;}();
 for(unsigned y=0;y<next.height;++y)for(unsigned x=0;x<next.width;++x){
  const auto* a=src+(2*y)*in.stride+8*x;const auto* b=a+in.stride;
  auto* dst=next.rgba.data()+(std::size_t(y)*next.width+x)*4;
  if(opaque){
   for(unsigned k=0;k<3;++k)dst[k]=srgb((lut[a[k]]+lut[a[k+4]]+lut[b[k]]+lut[b[k+4]])/4.0);
   dst[3]=255;continue;
  }
  if(!allow_alpha_filter){std::copy_n(a,4,dst);continue;}
  // CPU-only straight-alpha output from a premultiplied linear-light sum.
  // Fully transparent texels must not bleed their hidden RGB into edges.
  // This does not certify alpha-test coverage in a material or atlas.
  const unsigned sum=unsigned(a[3])+a[7]+b[3]+b[7];
  dst[3]=static_cast<std::uint8_t>((sum+2)/4);
  if(!sum||!dst[3]){dst[0]=dst[1]=dst[2]=0;continue;}
  for(unsigned k=0;k<3;++k)
   dst[k]=srgb((lut[a[k]]*a[3]+lut[a[k+4]]*a[7]+lut[b[k]]*b[3]+lut[b[k+4]]*b[7])/sum);
 }
 out=std::move(next);return Result::reduced;
}
inline Result half_sample(const Source& in,Image& out){return half_impl(in,out,true);}
inline Result half(const Source& in,Image& out){
 if(!in.terrain_color_certified||!in.static_tile_certified)return Result::unsupported;
 return half_impl(in,out,false);
}
}
