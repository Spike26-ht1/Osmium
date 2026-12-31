#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <cstdint>
namespace osmium::occlusion {
using Point=std::array<double,3>;
struct Bounds{Point lo{},hi{};};
enum class Cell{Unknown,Open,OpaqueFull};
// Short-lived direct-mapped cache; numeric region identity is scoped to
// the current native batch/collector only. No cached decisions across frames.
struct CellCache{
 struct Entry{uintptr_t region=0;int x=0,y=0,z=0;Cell value=Cell::Unknown;};
 std::array<Entry,256> entries{};
 unsigned limit=160;
 unsigned left=160;
 explicit CellCache(unsigned budget=160):limit(budget),left(budget){}
 unsigned remaining()const{return left;}
 void reset(){entries={};left=limit;}
 template<class Query,class Counter> Cell lookup(uintptr_t region,int x,int y,int z,Query&& query,Counter& hits,Counter& exhausted){
  if(!region)return Cell::Unknown;
  auto i=(uint64_t(region>>4)^uint64_t(uint32_t(x))*73856093u^uint64_t(uint32_t(y))*19349663u^uint64_t(uint32_t(z))*83492791u)&255u;
  auto& e=entries[i];
  if(e.region==region&&e.x==x&&e.y==y&&e.z==z){++hits;return e.value;}
  if(!left){++exhausted;return Cell::Unknown;}
  --left;auto value=query();e={region,x,y,z,value};return value;
 }
};
// Negative results only: a stale non-opaque result can only keep geometry.
struct NegativeCellCache{
 struct Entry{int x=0,y=0,z=0;bool valid=false;};
 std::array<Entry,512> entries{};
 static size_t index(int x,int y,int z){return (uint64_t(uint32_t(x))*73856093u^uint64_t(uint32_t(y))*19349663u^uint64_t(uint32_t(z))*83492791u)&511u;}
 bool contains(int x,int y,int z)const{const auto& e=entries[index(x,y,z)];return e.valid&&e.x==x&&e.y==y&&e.z==z;}
 void remember(int x,int y,int z,Cell v){if(v!=Cell::OpaqueFull)entries[index(x,y,z)]={x,y,z,true};}
};
// Across render calls only remember cells that could NOT prove occlusion.
// A stale Open can preserve unnecessary geometry, never hide geometry.
// Timestamp/epoch invalidate by generation, without clearing the array in
// the hot path. Region identity is numeric only; no pointers are dereferenced.
struct OpenCache{
 struct Entry{uintptr_t region=0;uint64_t generation=0;int x=0,y=0,z=0;};
 std::array<Entry,4096> entries{};
 uint64_t generation=0,epoch=0,window=0;
 void begin(uint64_t current_epoch,uint64_t monotonic_ns){
  const uint64_t bucket=monotonic_ns/32000000u;
  if(generation&&epoch==current_epoch&&window==bucket)return;
  epoch=current_epoch;window=bucket;
  if(++generation==0){entries={};generation=1;}
 }
 static size_t index(uintptr_t region,int x,int y,int z){
  return (uint64_t(region>>4)^uint64_t(uint32_t(x))*73856093u^uint64_t(uint32_t(y))*19349663u^uint64_t(uint32_t(z))*83492791u)&4095u;
 }
 bool contains(uintptr_t region,int x,int y,int z)const{
  if(!generation||!region)return false;
  const auto& e=entries[index(region,x,y,z)];
  return e.generation==generation&&e.region==region&&e.x==x&&e.y==y&&e.z==z;
 }
 void remember(uintptr_t region,int x,int y,int z,Cell value){
  if(!region||!generation||value!=Cell::Open)return;
  entries[index(region,x,y,z)]={region,generation,x,y,z};
 }
};
inline bool valid(const Point& p){for(double x:p)if(!std::isfinite(x)||std::abs(x)>31000000.0)return false;return true;}
template<class Lookup>
bool hidden(const Point& eye,const Bounds& box,Lookup&& cell,unsigned budget=128,bool tight=false){
 if(!valid(eye)||!valid(box.lo)||!valid(box.hi)||!budget)return false;
 for(unsigned a=0;a<3;++a)if(box.lo[a]>=box.hi[a])return false;
 // An intersection with a full opaque cross section proves all view
 // segments are blocked. Unknown, partial, and translucent blocks never count.
 for(unsigned axis=0;axis<3;++axis){
  const double min=box.lo[axis],max=box.hi[axis];
  const int step=eye[axis]<min?1:eye[axis]>max?-1:0;
  if(!step)continue;
  const double near=step>0?min:max;
  if(std::abs(near-eye[axis])<2.0)continue;
  unsigned u=(axis+1)%3,v=(axis+2)%3;
  int slice=static_cast<int>(std::floor(eye[axis]))+step;
  for(unsigned planes=0;planes<24;++planes,slice+=step){
   const double plane=slice+0.5;
   if(step*(near-plane)<=0.001)break;
   double ulo=std::numeric_limits<double>::infinity(),vlo=ulo,uhi=-ulo,vhi=-ulo;
   double sumlo=ulo,sumhi=uhi,difflo=ulo,diffhi=uhi;
   for(unsigned n=0;n<8;++n){
    Point corner{};for(unsigned i=0;i<3;++i)corner[i]=(n&(1u<<i))?box.hi[i]:box.lo[i];
    const double t=(plane-eye[axis])/(corner[axis]-eye[axis]);
    if(!(t>0&&t<1))return false;
    double x=eye[u]+t*(corner[u]-eye[u]),y=eye[v]+t*(corner[v]-eye[v]);
    ulo=std::min(ulo,x);uhi=std::max(uhi,x);vlo=std::min(vlo,y);vhi=std::max(vhi,y);
    if(tight){sumlo=std::min(sumlo,x+y);sumhi=std::max(sumhi,x+y);difflo=std::min(difflo,x-y);diffhi=std::max(diffhi,x-y);}
   }
   // Outward margin covers face-boundary precision and small numerical error.
   int a0=static_cast<int>(std::floor(ulo-0.001)),a1=static_cast<int>(std::floor(uhi+0.001));
   int b0=static_cast<int>(std::floor(vlo-0.001)),b1=static_cast<int>(std::floor(vhi+0.001));
   long long count=static_cast<long long>(a1-a0+1)*(b1-b0+1);
   if(count<=0||count>static_cast<long long>(budget)*(tight?2:1))continue;
   bool full=true;unsigned checked=0;
   for(int a=a0;a<=a1&&full;++a)for(int b=b0;b<=b1;++b){
    // A cell can be omitted only when its entire unit square is
    // strictly outside a conservative diagonal support interval.
    // The projected convex hull is inside both intervals.
    if(tight&&(double(a)+b+2.<sumlo-0.002||double(a)+b>sumhi+0.002||
       double(a)-b+1.<difflo-0.002||double(a)-b-1.>diffhi+0.002))continue;
    if(!budget)return false;
    --budget;++checked;
    std::array<int,3> p{};p[axis]=slice;p[u]=a;p[v]=b;
    if(cell(p[0],p[1],p[2])!=Cell::OpaqueFull){full=false;break;}
   }
   if(full&&checked)return true;
   if(!budget)return false;
  }
 }
 return false;
}
}
