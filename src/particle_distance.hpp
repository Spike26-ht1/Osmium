#pragma once
#include <array>
#include <cmath>
namespace osmium {
inline bool distant_particle(const std::array<float,3>& a,const std::array<float,3>& b,const std::array<float,3>& eye,float t,float native_min_squared,int radius){
 if((radius!=16&&radius!=25&&radius!=50)||!std::isfinite(t)||t<0||t>1||!std::isfinite(native_min_squared)||native_min_squared<0)return false;
 float d[3];for(unsigned i=0;i<3;++i){if(!std::isfinite(a[i])||!std::isfinite(b[i])||!std::isfinite(eye[i])||std::abs(a[i])>31000000.f||std::abs(b[i])>31000000.f||std::abs(eye[i])>31000000.f)return false;d[i]=(b[i]+(a[i]-b[i])*t)-eye[i];}
 float squared=(d[0]*d[0]+d[1]*d[1])+d[2]*d[2];
 return std::isfinite(squared)&&squared>=native_min_squared&&squared>float(radius*radius);
}
}