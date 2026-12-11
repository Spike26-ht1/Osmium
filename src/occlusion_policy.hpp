#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
namespace osmium::occlusion {
using Point=std::array<double,3>;
struct Bounds{Point lo{},hi{};};
enum class Cell{Unknown,Open,OpaqueFull};
inline bool valid(const Point& p){for(double x:p)if(!std::isfinite(x)||std::abs(x)>31000000.0)return false;return true;}
template<class Lookup>
bool hidden(const Point& eye,const Bounds& box,Lookup&& cell,unsigned budget=128){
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
   for(unsigned n=0;n<8;++n){
    Point corner{};for(unsigned i=0;i<3;++i)corner[i]=(n&(1u<<i))?box.hi[i]:box.lo[i];
    const double t=(plane-eye[axis])/(corner[axis]-eye[axis]);
    if(!(t>0&&t<1))return false;
    double x=eye[u]+t*(corner[u]-eye[u]),y=eye[v]+t*(corner[v]-eye[v]);
    ulo=std::min(ulo,x);uhi=std::max(uhi,x);vlo=std::min(vlo,y);vhi=std::max(vhi,y);
   }
   // Outward margin covers face-boundary precision and small numerical error.
   int a0=static_cast<int>(std::floor(ulo-0.001)),a1=static_cast<int>(std::floor(uhi+0.001));
   int b0=static_cast<int>(std::floor(vlo-0.001)),b1=static_cast<int>(std::floor(vhi+0.001));
   long long count=static_cast<long long>(a1-a0+1)*(b1-b0+1);
   if(count<=0||count>budget)continue;
   bool full=true;
   for(int a=a0;a<=a1&&full;++a)for(int b=b0;b<=b1;++b){
    if(!budget)return false;
    --budget;
    std::array<int,3> p{};p[axis]=slice;p[u]=a;p[v]=b;
    if(cell(p[0],p[1],p[2])!=Cell::OpaqueFull){full=false;break;}
   }
   if(full)return true;
   if(!budget)return false;
  }
 }
 return false;
}
}
