#pragma once
#include <array>
#include <cstdint>
#include <cmath>
namespace osmium::chunk {
constexpr int edge=16;
constexpr int cells=edge*edge*edge;
enum class Cell:uint8_t{Open,OpaqueFull,Unknown};
struct Portals {
 std::array<uint8_t,6> exits{};
 bool complete=true;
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
// Runtime adapter must establish all these facts before rejecting a
// terrain section. Unknown, incomplete, stale or reachable => render.
struct CaveProof {
 bool camera_verified=false,complete_graph=false,reachable=true,current_epoch=false,near_camera=true;
 float eye_y=0,section_max_y=0;
};
inline bool hidden_cave(const CaveProof& p){
 return p.camera_verified&&p.complete_graph&&!p.reachable&&p.current_epoch&&!p.near_camera&&
        std::isfinite(p.eye_y)&&std::isfinite(p.section_max_y)&&p.section_max_y<=p.eye_y-16.f;
}
}
