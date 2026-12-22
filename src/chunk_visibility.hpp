#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <vector>
#include <limits>
namespace osmium::chunk {
constexpr int edge=16;
constexpr int cells=edge*edge*edge;
inline bool section_origin(const std::array<int,3>& p){
 return p[0]>=-31000000&&p[0]<=31000000&&p[2]>=-31000000&&p[2]<=31000000&&
        p[1]>=-4096&&p[1]<=4096&&p[0]%16==0&&p[1]%16==0&&p[2]%16==0;
}
// Zero savings after a bounded trial: keep vanilla opaque face admission.
// Fast Leaves and its required solid-surface repair do not use this gate.
constexpr bool opaque_trial_allowed(uint64_t attempts,uint64_t removed){
 return removed>0||attempts<32768;
}

// Observation-only scheduler reference. The two native inputs must agree;
 // this is not a proof of player camera mode or section occlusion.
inline bool camera_matches_reference(const std::array<float,3>& eye,const std::array<float,3>& reference){
 double squared=0;
 for(unsigned i=0;i<3;++i){
  const double limit=i==1?4096.:31000000.;
  if(!std::isfinite(eye[i])||!std::isfinite(reference[i])||std::abs(double(eye[i]))>limit||std::abs(double(reference[i]))>limit)return false;
  const double delta=double(eye[i])-reference[i];squared+=delta*delta;
 }
 return squared<=4.;
}
inline bool fresh_section_camera(uint64_t epoch,uint64_t captured,int64_t age_ms){
 return epoch!=0&&epoch==captured&&age_ms>=0&&age_ms<=250;
}
inline bool section_below_eye(const std::array<int,3>& origin,const std::array<float,3>& eye){
 return section_origin(origin)&&std::isfinite(eye[1])&&double(origin[1])+16<=eye[1];
}

// Exact native visibility value: six bytes, one face per byte, lower
// six bits encode crossings. All 0xff is the native all-visible fallback.
// A zero-crossing result is NOT proof the section is solid/invisible.
enum class NativeConnectivity {Invalid,Fallback,NoCrossings,Partial,AllCrossings};
inline NativeConnectivity native_connectivity(uint64_t mask){
 if(mask==0xffffffffffffULL)return NativeConnectivity::Fallback;
 if(mask>>48)return NativeConnectivity::Invalid;
 unsigned links=0;
 for(unsigned a=0;a<6;++a){
  unsigned row=(mask>>(8*a))&255;
  if(row&~63u)return NativeConnectivity::Invalid;
  for(unsigned b=a+1;b<6;++b){
   bool ab=(row&(1u<<b))!=0,ba=(mask>>(8*b+a))&1u;
   if(ab!=ba)return NativeConnectivity::Invalid;
   links+=ab;
  }
 }
 return links==0?NativeConnectivity::NoCrossings:links==15?NativeConnectivity::AllCrossings:NativeConnectivity::Partial;
}
inline bool section_coordinate_origin(const std::array<int,3>& coords,std::array<int,3>& origin){
 for(unsigned i=0;i<3;++i){
  int64_t value=int64_t(coords[i])*16;
  if(value < -31000000||value>31000000)return false;
  origin[i]=int(value);
 }
 return section_origin(origin);
}

// Exact layout of the 26.71 native mode-3 flood-fill scratch:
 // index = (x<<8)|(z<<4)|y. A closed boundary cannot seed the native
 // flood-fill. Interior air does not imply invisibility of the exterior.
inline bool closed_native_boundary(int remaining,const std::array<uint8_t,cells>& a){
 if(remaining<0||remaining>2744)return false;
 for(int x=0;x<16;++x)for(int z=0;z<16;++z){
  const unsigned base=(x<<8)|(z<<4);
  if(x==0||x==15||z==0||z==15){
   for(unsigned y=0;y<16;++y)if(a[base+y]!=1)return false;
  }else if(a[base]!=1||a[base+15]!=1)return false;
 }
 return true;
}
inline bool closed_shortcut_profitable(uint64_t probes,uint64_t matches,uint64_t check_ns,uint64_t native_ns){
 return probes>=64&&matches>=32&&native_ns>0&&double(check_ns)<double(native_ns)*0.8;
}

enum class Cell:uint8_t{Open,OpaqueFull,Unknown};
struct Portals {
 std::array<uint8_t,6> exits{};
 bool complete=true;
 bool has_open=false,has_opaque=false;
};
// A closed section has no portals. A connected open region conservatively
// connects every face it touches. Unknown cells are treated as open and
// invalidate a proof of non-visibility. Input uses the verified block
// classification, not light level or the player's height.
inline Portals build_portals(const std::array<Cell,cells>& blocks){
 Portals result{};
 std::array<bool,cells> visited{};
 std::array<uint16_t,cells> queue{};
 constexpr int dx[6]={0,0,0,0,-1,1},dy[6]={-1,1,0,0,0,0},dz[6]={0,0,-1,1,0,0};
 const auto index=[](int x,int y,int z){return (y*edge+z)*edge+x;};
 for(int i=0;i<cells;++i){
  if(blocks[i]==Cell::Unknown)result.complete=false;
  else if(blocks[i]==Cell::OpaqueFull)result.has_opaque=true;else result.has_open=true;
  if(visited[i]||blocks[i]==Cell::OpaqueFull)continue;
  unsigned begin=0,end=0;queue[end++]=static_cast<uint16_t>(i);visited[i]=true;uint8_t faces=0;
  while(begin<end){
   const int j=queue[begin++],x=j%edge,z=(j/edge)%edge,y=j/(edge*edge);
   for(unsigned f=0;f<6;++f){
    const int a=x+dx[f],b=y+dy[f],c=z+dz[f];
    if(a<0||a>=edge||b<0||b>=edge||c<0||c>=edge){faces|=uint8_t(1u<<f);continue;}
    const int n=index(a,b,c);
    if(!visited[n]&&blocks[n]!=Cell::OpaqueFull){visited[n]=true;queue[end++]=static_cast<uint16_t>(n);}
   }
  }
  for(unsigned f=0;f<6;++f)if(faces&(1u<<f))result.exits[f]|=faces;
 }
 return result;
}
// Conservative section traversal. A section touched at its boundary is
// visible even if its interior is sealed (its exterior may be rendered).
// Missing sections or an unproven external boundary invalidate the proof.
struct Reachability {std::vector<uint8_t> visible;bool complete=false;};
inline Reachability trace_sections(const std::vector<Portals>& sections,int nx,int ny,int nz,
                                   size_t camera,bool boundary_verified){
 Reachability out;
 if(nx<=0||ny<=0||nz<=0||nx>128||ny>128||nz>128)return out;
 const size_t n=size_t(nx)*ny*nz;
 if(n>65536||sections.size()!=n||camera>=n)return out;
 out.visible.assign(n,0);
 if(!boundary_verified)return out;
 for(const auto& p:sections)if(!p.complete)return out;
 if(!sections[camera].has_open)return out;
 struct Visit {size_t section;uint8_t entry;};
 std::vector<uint8_t> entries(n,0);std::vector<Visit> queue;queue.reserve(n);
 const auto index=[&](int x,int y,int z){return (size_t(y)*nz+z)*nx+x;};
 constexpr int dx[6]={0,0,0,0,-1,1},dy[6]={-1,1,0,0,0,0},dz[6]={0,0,-1,1,0,0};
 queue.push_back({camera,6});out.visible[camera]=1;
 for(size_t i=0;i<queue.size();++i){
  const auto [at,entry]=queue[i];
  const int x=at%nx,z=(at/nx)%nz,y=at/(size_t(nx)*nz);
  // Start from all boundary-reaching open components, a safe overestimate.
  uint8_t exits=0;
  if(entry==6){for(auto faces:sections[at].exits)exits|=faces;}
  else exits=sections[at].exits[entry];
  for(unsigned f=0;f<6;++f)if(exits&(1u<<f)){
   const int a=x+dx[f],b=y+dy[f],c=z+dz[f];
   if(a<0||a>=nx||b<0||b>=ny||c<0||c>=nz)continue;
   const auto next=index(a,b,c);out.visible[next]=1;
   const uint8_t back=f^1,bit=uint8_t(1u<<back);
   if(entries[next]&bit)continue;
   entries[next]|=bit;queue.push_back({next,back});
  }
 }
 out.complete=true;return out;
}
// Runtime adapter must establish all these facts before rejecting a
// terrain section. Unknown, incomplete, stale, reachable or non-cave => render.
struct CaveProof {
 bool camera_verified=false,complete_graph=false,reachable=true,current_epoch=false,near_camera=true;
 float eye_y=0,section_max_y=0;
 bool cave_geometry_verified=false,normal_camera_verified=false;
};
inline bool hidden_cave(const CaveProof& p){
 return p.camera_verified&&p.complete_graph&&!p.reachable&&p.current_epoch&&!p.near_camera&&
        p.cave_geometry_verified&&p.normal_camera_verified&&
        std::isfinite(p.eye_y)&&std::isfinite(p.section_max_y)&&p.section_max_y<=p.eye_y-16.f;
}
}

namespace osmium::chunk {
using PocketPos=std::array<int,3>;
// Bound every search to one rebuild unit, including its solid shell.
template<class Lookup>
bool sealed_pocket(PocketPos start,PocketPos section,Lookup lookup){
 if(!section_origin(section))return false;
 auto inside=[&](PocketPos p){
  for(unsigned i=0;i<3;++i)if(p[i]<section[i]||p[i]>=section[i]+16)return false;
  return true;
 };
 if(!inside(start)||lookup(start)!=Cell::Open)return false;
 std::array<PocketPos,8> q{};q[0]=start;
 unsigned count=1;
 for(unsigned i=0;i<count;++i)for(unsigned face=0;face<6;++face){
  auto p=q[i];p[face/2]+=(face&1)?1:-1;
  if(!inside(p))return false;
  bool seen=false;
  for(unsigned j=0;j<count;++j)if(q[j]==p){seen=true;break;}
  if(seen)continue;
  const auto cell=lookup(p);
  if(cell==Cell::OpaqueFull)continue;
  if(cell!=Cell::Open||count==q.size())return false;
  q[count++]=p;
 }
 return true;
}
}


namespace osmium::chunk {
// Native visibility list contains section coordinates, not block positions.
// Preserve a full section margin below the eye for the experimental clip.
inline bool section_clip_candidate(const std::array<int,3>& coords,const std::array<float,3>& eye){
 std::array<int,3> origin{};
 return section_coordinate_origin(coords,origin)&&camera_matches_reference(eye,eye)&&
        double(origin[1])+32.<=double(eye[1]);
}
}

// Runtime cave admission: use the same whole-box separating-plane proof as
// Entity Culling. Height is never evidence. An expanded box protects the
// section boundary; the adapter must verify the render pass and live source.
#include "occlusion_policy.hpp"
namespace osmium::chunk {
inline bool cave_render_bounds(const std::array<int,3>& origin,const std::array<float,3>& eye,occlusion::Bounds& b){
 if(!section_origin(origin)||!camera_matches_reference(eye,eye))return false;
 double distance=0;
 for(unsigned j=0;j<3;++j){
  b.lo[j]=double(origin[j])-2.;b.hi[j]=double(origin[j])+18.;
  const double d=std::max({b.lo[j]-eye[j],double(eye[j])-b.hi[j],0.});
  distance+=d*d;
 }
 return distance>=16.&&distance<=48.*48.;
}
template<class Lookup>
bool cave_render_occluded(const std::array<int,3>& origin,const std::array<float,3>& eye,Lookup&& lookup,unsigned budget){
 occlusion::Bounds b{};
 return cave_render_bounds(origin,eye,b)&&occlusion::hidden({eye[0],eye[1],eye[2]},b,lookup,budget,true);
}
}
