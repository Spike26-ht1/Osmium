#include "terrain_downscale.hpp"
#include <cassert>
using namespace osmium::terrain;
int main(){
 Image out;std::vector<std::uint8_t> px(128*128*4,255);
 Source s{128,128,512,px,true,true};
 assert(half(s,out)==Result::reduced&&out.width==64&&out.height==64&&out.rgba.size()==16384);
 auto old=out.rgba;s.terrain_color_certified=false;assert(half(s,out)==Result::unsupported&&out.rgba==old);
 assert(half_sample(s,out)==Result::reduced);s.terrain_color_certified=true;
 s.static_tile_certified=false;assert(half(s,out)==Result::unsupported);s.static_tile_certified=true;
 s.stride=511;assert(half(s,out)==Result::invalid);s.stride=512;
 s.rgba={px.data(),px.size()-1};assert(half(s,out)==Result::invalid);s.rgba=px;
 s.width=127;assert(half(s,out)==Result::unsupported);s.width=128;
 for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){auto i=(y*128+x)*4;px[i]=px[i+1]=px[i+2]=(x&1)?255:0;}
 assert(half(s,out)==Result::reduced&&out.rgba[0]==188&&out.rgba[3]==255);
 px[3]=0;old=out.rgba;assert(half(s,out)==Result::alpha_detail&&out.rgba==old);
 assert(half_sample(s,out)==Result::reduced&&out.rgba[3]==191&&out.rgba[0]==213);
 // One visible red pixel, three transparent green pixels. No green halo.
 std::vector<std::uint8_t> alpha(32*32*4,0);
 for(std::size_t i=0;i<alpha.size();i+=4)alpha[i+1]=255;
 alpha[0]=255;alpha[1]=0;alpha[3]=255;
 Source sample{32,32,128,alpha,false,false};
 const auto original=alpha;
 assert(half_sample(sample,out)==Result::reduced&&out.width==16&&out.height==16);
 assert(out.rgba[0]==255&&out.rgba[1]==0&&out.rgba[2]==0&&out.rgba[3]==64);
 assert(out.rgba[4]==0&&out.rgba[5]==0&&out.rgba[6]==0&&out.rgba[7]==0&&alpha==original);
 sample.terrain_color_certified=true;sample.static_tile_certified=true;
 assert(half(sample,out)==Result::alpha_detail);
 for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){auto i=(y*128+x)*4;px[i]=px[i+1]=px[i+2]=50;px[i+3]=((x/2+y/2)&1)?255:0;}
 assert(half(s,out)==Result::reduced&&out.rgba[3]==0&&out.rgba[7]==255);
 std::vector<std::uint8_t> padded(32*140,255);Source p{32,32,140,padded,true,true};assert(half(p,out)==Result::reduced&&out.rgba.size()==1024);
 p.stride=std::numeric_limits<std::size_t>::max();assert(half(p,out)==Result::invalid);
 p.stride=140;p.rgba={};assert(half(p,out)==Result::invalid);
 out.width=32;out.height=32;out.rgba.assign(4096,255);
 s={32,32,128,out.rgba,true,true};assert(half(s,out)==Result::reduced&&out.rgba.size()==1024);
}
