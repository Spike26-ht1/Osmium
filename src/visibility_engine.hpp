#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
namespace osmium::visibility {
using Vec=std::array<double,3>;
struct Box {Vec lo{},hi{};};
enum class Kind { actor,block_actor };
enum class Decision { keep,occluded };
struct Subject {Kind kind=Kind::actor;Box bounds{};std::uint64_t identity=0,scene=0,revision=0;bool certified=false,protected_pass=true;};
struct Occluder {Box bounds{};std::uint64_t scene=0,revision=0;bool opaque_loaded=false;};
struct View {Vec eye{};std::uint64_t scene=0,revision=0;bool certified=false;};
inline bool finite(const Vec& v) noexcept {
 for(auto x:v)if(!std::isfinite(x)||std::abs(x)>30000000.0)return false;
 return true;
}
inline bool valid(const Box& b) noexcept {
 if(!finite(b.lo)||!finite(b.hi))return false;
 for(unsigned i=0;i<3;++i)if(!(b.hi[i]>b.lo[i]))return false;
 return true;
}
inline bool contains(const Box& b,const Vec& p,double tolerance=0) noexcept {
 if(!valid(b)||!finite(p)||!std::isfinite(tolerance)||tolerance<0)return false;
 for(unsigned i=0;i<3;++i)if(p[i]<b.lo[i]-tolerance||p[i]>b.hi[i]+tolerance)return false;
 return true;
}
// All eight corners projected to a separating plane inside a certified
// opaque cuboid must lie strictly inside its section. Positive depth
// guarantees the convex hull of corner projections covers the projection.
inline bool covers(const Vec& eye,const Box& target,const Box& wall) noexcept {
 if(!finite(eye)||!valid(target)||!valid(wall))return false;
 constexpr double margin=0.01;
 for(unsigned a=0;a<3;++a){
  double plane=(wall.lo[a]+wall.hi[a])*0.5;
  if(wall.hi[a]-wall.lo[a]<=2*margin)continue;
  bool forward=eye[a]<wall.lo[a]-margin&&target.lo[a]>wall.hi[a]+margin;
  bool backward=eye[a]>wall.hi[a]+margin&&target.hi[a]<wall.lo[a]-margin;
  if(!forward&&!backward)continue;
  bool all=true;
  for(unsigned corner=0;corner<8&&all;++corner){
   Vec p{};for(unsigned k=0;k<3;++k)p[k]=(corner&(1u<<k))?target.hi[k]:target.lo[k];
   double t=(plane-eye[a])/(p[a]-eye[a]);
   if(!(t>0&&t<1)){all=false;break;}
   for(unsigned k=0;k<3;++k)if(k!=a){
    double x=eye[k]+(p[k]-eye[k])*t;
    if(!(x>wall.lo[k]+margin&&x<wall.hi[k]-margin)){all=false;break;}
   }
  }
  if(all)return true;
 }
 return false;
}
// Collision solidity alone must never be used to certify opacity.
inline Decision classify(const Subject& s,const View& v,std::span<const Occluder> walls) noexcept {
 if(!s.certified||s.protected_pass||!s.identity||!s.scene||!s.revision||!v.certified||
    s.scene!=v.scene||s.revision!=v.revision||!valid(s.bounds)||!finite(v.eye))return Decision::keep;
 unsigned budget=64;
 for(const auto& w:walls){
  if(!budget--)break;
  if(w.opaque_loaded&&w.scene==s.scene&&w.revision==s.revision&&covers(v.eye,s.bounds,w.bounds))
   return Decision::occluded;
 }
 return Decision::keep;
}
}
