#pragma once
#include <array>
#include <cstdint>
#include <cmath>
namespace osmium::mesh {
enum class Kind { Other, FullOpaque, Leaves, SupportGround, SupportLog };
constexpr bool face_candidate(uint64_t include,uint64_t excluded,unsigned face){
 return face<6&&(include&(uint64_t(1)<<face))&&!(excluded&(uint64_t(1)<<face));
}
// Restore Alpha 14's per-face decision, comparing verified leaf families
// rather than state pointers. Do not introduce a floating upward-facing
// layer over recognized terrain/air; preserve only if support is unknown.
enum class Support { Leaf, VerifiedExterior, ExteriorOrUnknown };
constexpr bool leaf_face(unsigned face,bool same_family,Support support){
 return face<6&&same_family&&(face!=1||support!=Support::ExteriorOrUnknown);
}
// Only restore the underside of a verified vanilla leaf over confirmed air
// if the original caller requested that face. Never override pass selection.
constexpr bool restore_leaf_bottom(uint64_t include,uint64_t excluded,bool air_below){
 return air_below&&(include&1)&&(excluded&1);
}
constexpr bool solid_leaf_boundary(Kind support,Kind neighbor,unsigned face){
 if(face>=6||neighbor!=Kind::Leaves)return false;
 // Restore the ground-facing interface only on top of verified full cubes.
 // Logs may be exposed through foliage on all six sides.
 return support==Kind::SupportLog||
        ((support==Kind::SupportGround||support==Kind::FullOpaque)&&face==1);
}
constexpr bool restore_solid_face(uint64_t include,uint64_t excluded,
                                  Kind support,Kind neighbor,unsigned face){
 return solid_leaf_boundary(support,neighbor,face)&&
        (include&(uint64_t(1)<<face))&&(excluded&(uint64_t(1)<<face));
}
constexpr bool internal_face(Kind a,Kind b,bool same_family,bool leaves,bool mesh){
 return (leaves&&same_family&&a==Kind::Leaves&&b==Kind::Leaves) ||
        (mesh&&a==Kind::FullOpaque&&b==Kind::FullOpaque);
}
inline bool proper_cell(const std::array<int,3>& pos,const std::array<int,3>& origin){
 for(unsigned i=0;i<3;++i){const auto d=int64_t(pos[i])-origin[i];if(d<0||d>=20||std::abs(int64_t(pos[i]))>31000000)return false;}
 return true;
}
// Native face order, confirmed against the 26.71 neighbour helper.
constexpr std::array<std::array<int,3>,6> directions{{
 {0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}}};
// Called only after proper_cell has bounded the input coordinates.
constexpr std::array<int,3> adjacent(const std::array<int,3>& pos,unsigned face){
 const auto& d=directions[face];
 return {pos[0]+d[0],pos[1]+d[1],pos[2]+d[2]};
}
// Match the checked native block-coordinate helper, without signed overflow.
constexpr bool native_adjacent(const std::array<int,3>& pos,unsigned face,int distance,std::array<int,3>& out){
 if(face>=6||distance!=1)return false;
 for(int v:pos)if(v<-31000000||v>31000000)return false;
 out=adjacent(pos,face);return true;
}
constexpr bool payload_span(uintptr_t begin,uintptr_t end,unsigned stride,uint64_t& bytes,uint64_t& records){
 if(!begin||end<begin||stride==0||stride>128||end-begin>268435456||((end-begin)%stride))return false;
 bytes=end-begin;records=bytes/stride;return true;
}
// Native render-chunk indices are read with 16- or 32-bit loads.
struct IndexRange{int32_t start,count;};
constexpr bool valid_index_range(IndexRange r,uint64_t records){
 return r.count<=0||(r.start>=0&&uint64_t(r.start)<=records&&uint64_t(r.count)<=records-uint64_t(r.start));
}
// A pair of three-index groups references the same four consecutive
// vertices and shares exactly two distinct vertices. No topology or winding
// claim is made for other groups.
constexpr bool quad_index_pattern(const std::array<uint32_t,6>& q){
 unsigned seen=0,a=0,b=0;
 for(unsigned i=0;i<6;++i){
  if((q[i]>>2)!=(q[0]>>2))return false;
  const unsigned bit=1u<<(q[i]&3);
  auto& group=i<3?a:b;
  if(group&bit)return false;
  group|=bit;seen|=bit;
 }
 return seen==15&&a!=b;
}
constexpr unsigned tangent_face(unsigned face){return face<4?5:3;}
constexpr std::array<uintptr_t,3> source_slots(const std::array<uintptr_t,35>& slots){
 return {slots[0],slots[33],slots[34]};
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
