#pragma once
#include "geometry.hpp"
#include "terrain_proof.hpp"
#include <array>
namespace vita {
struct VertexInput {float x,y,z,u,v;};
inline bool valid_vertex(const VertexInput& v){
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::isfinite(v.u)&&std::isfinite(v.v)&&
  std::abs(v.x)<=32000000.f&&std::abs(v.y)<=32000000.f&&std::abs(v.z)<=32000000.f;
}
// Only the four consecutively executed, proven native calls from the same
// builder, on the same thread, qualify as a candidate quad. No topology claim.
struct QuadCapture {
 uintptr_t builder=0;unsigned group=0,next=0;std::array<VertexInput,4> input{};
 bool push(uintptr_t site,uintptr_t owner,const VertexInput& v){
  if(!owner||!valid_vertex(v)){next=0;return false;}
  if(next&&owner==builder&&site==quad_sites[group][next]){
   input[next++]=v;if(next==4){next=0;return true;}return false;
  }
  next=0;
  for(unsigned g=0;g<9;++g)if(site==quad_sites[g][0]){builder=owner;group=g;next=1;input[0]=v;break;}
  return false;
 }
};
inline bool summarize_quad(const std::array<VertexInput,4>& v,VitaMeshSummary& out){
 float xyz[12]{};for(unsigned i=0;i<4;++i){if(!valid_vertex(v[i]))return false;xyz[i*3]=v[i].x;xyz[i*3+1]=v[i].y;xyz[i*3+2]=v[i].z;}
 constexpr uint32_t indices[]={0,1,2,0,2,3};
 return analyze_mesh(VITA_MESH_TERRAIN,xyz,4,indices,6,out);
}
struct IndexSummary {uint32_t min=0,max=0,groups=0,quad_like=0,degenerate=0;};
inline IndexSummary summarize_index_prefix(const uint32_t* x,unsigned n){
 IndexSummary s{};if(!x||!n||n>96)return s;
 s.min=s.max=x[0];for(unsigned i=0;i<n;++i){s.min=std::min(s.min,x[i]);s.max=std::max(s.max,x[i]);}
 for(unsigned i=0;i+2<n;i+=3){if(x[i]==x[i+1]||x[i]==x[i+2]||x[i+1]==x[i+2])++s.degenerate;}
 for(unsigned i=0;i+5<n;i+=6){
  ++s.groups;unsigned unique=0;for(unsigned j=0;j<6;++j){bool prior=false;for(unsigned k=0;k<j;++k)prior|=x[i+j]==x[i+k];if(!prior)++unique;}
  if(unique==4&&x[i]!=x[i+1]&&x[i]!=x[i+2]&&x[i+1]!=x[i+2]&&x[i+3]!=x[i+4]&&x[i+3]!=x[i+5]&&x[i+4]!=x[i+5])++s.quad_like;
 }
 return s;
}
}
