#pragma once
#include <array>
#include <cstdint>
#include <cmath>
namespace osmium::mesh {
enum class Kind { Other, FullOpaque, Leaves };
constexpr bool face_candidate(uint64_t include,uint64_t excluded,unsigned face){
 return face<6&&(include&(uint64_t(1)<<face))&&!(excluded&(uint64_t(1)<<face));
}
// Alpha-cutout leaves do not fully hide their neighbours. A shared face
// is eligible only when both cells have a complete same-state leaf shell.
constexpr bool internal_face(Kind a,Kind b,bool same_state,bool leaves,bool mesh,
                             bool a_enclosed=false,bool b_enclosed=false){
 return (leaves&&same_state&&a==Kind::Leaves&&b==Kind::Leaves&&a_enclosed&&b_enclosed) ||
        (mesh&&a==Kind::FullOpaque&&b==Kind::FullOpaque);
}
inline bool proper_cell(const std::array<int,3>& pos,const std::array<int,3>& origin){
 for(unsigned i=0;i<3;++i){const auto d=int64_t(pos[i])-origin[i];if(d<0||d>=20||std::abs(int64_t(pos[i]))>31000000)return false;}
 return true;
}
// Native face order, confirmed against the 26.71 neighbour helper.
constexpr std::array<std::array<int,3>,6> directions{{
 {0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}}};
template<class SameLeaf>
bool enclosed(const std::array<int,3>& pos,const std::array<int,3>& origin,SameLeaf&& same_leaf){
 if(!proper_cell(pos,origin))return false;
 for(const auto& d:directions){
  const std::array<int,3> next{pos[0]+d[0],pos[1]+d[1],pos[2]+d[2]};
  if(!proper_cell(next,origin)||!same_leaf(next))return false;
 }
 return true;
}
// Pure conservative AABB test. Plane normals/unit spaces must be verified
// before integrating a native source. Untrusted input never rejects.
using Plane=std::array<double,4>;
inline bool outside_frustum(const std::array<double,3>& lo,const std::array<double,3>& hi,const std::array<Plane,6>& planes){
 for(unsigned i=0;i<3;++i)if(!std::isfinite(lo[i])||!std::isfinite(hi[i])||lo[i]>hi[i])return false;
 for(auto& p:planes){double n=0;for(unsigned i=0;i<4;++i){if(!std::isfinite(p[i]))return false;if(i<3)n+=p[i]*p[i];}if(n<0.99||n>1.01)return false;}
 for(auto& p:planes){double d=p[3];for(unsigned i=0;i<3;++i)d+=p[i]*(p[i]>=0?hi[i]:lo[i]);if(d< -0.01)return true;}
 return false;
}
}
