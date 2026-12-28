#pragma once
#include "../include/vita_api.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
namespace vita {
// OpenGL topology, counts are submitted references, not unique vertices.
// Primitive restart, clipping and culling may reduce the actual output.
inline uint64_t triangle_upper(uint32_t mode,int count){
 if(count<3)return 0;
 if(mode==4)return unsigned(count)/3;
 if(mode==5||mode==6)return unsigned(count)-2;
 return 0;
}
inline bool analyze_mesh(uint32_t kind,const float* xyz,uint32_t vertices,const uint32_t* indices,uint32_t index_count,VitaMeshSummary& out){
 out={};
 if(kind>VITA_MESH_BLOCK_ENTITY||!xyz||!indices||!vertices||vertices>4096||index_count<3||index_count>12288||index_count%3)return false;
 for(uint32_t i=0;i<vertices;++i)for(unsigned axis=0;axis<3;++axis){
  float v=xyz[3*i+axis];if(!std::isfinite(v)||std::abs(v)>32000000.f)return false;
  if(i==0)out.min_xyz[axis]=out.max_xyz[axis]=v;
  else {out.min_xyz[axis]=std::min(out.min_xyz[axis],v);out.max_xyz[axis]=std::max(out.max_xyz[axis],v);}
 }
 for(uint32_t i=0;i<index_count;i+=3){
  uint32_t a=indices[i],b=indices[i+1],c=indices[i+2];
  if(a>=vertices||b>=vertices||c>=vertices){out={};return false;}
  double u[3],v[3];for(unsigned j=0;j<3;++j){u[j]=double(xyz[3*b+j])-xyz[3*a+j];v[j]=double(xyz[3*c+j])-xyz[3*a+j];}
  double n[]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
  double len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
  if(len==0){++out.degenerate;continue;}
  unsigned axis=0;for(unsigned j=1;j<3;++j)if(std::abs(n[j])>std::abs(n[axis]))axis=j;
  // Geometric normal, with a tight angular tolerance. Preserve sloped faces.
  if(std::abs(n[axis])/len>=0.999999)++out.axis_triangles[axis*2+(n[axis]<0)];
  else ++out.other_triangles;
 }
 out.kind=kind;out.vertices=vertices;out.triangles=index_count/3;return true;
}
}
