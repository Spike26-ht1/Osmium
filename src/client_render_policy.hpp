#pragma once
#include <array>
#include <cmath>
namespace osmium {
inline bool modern_distant(const std::array<float,3>& p,const std::array<float,3>& eye,int radius){
 if(radius!=25&&radius!=50)return false;
 double q=0;for(unsigned i=0;i<3;++i){if(!std::isfinite(p[i])||!std::isfinite(eye[i])||std::abs(p[i])>31000000.f||std::abs(eye[i])>31000000.f)return false;double d=double(p[i])-eye[i];q+=d*d;}
 return q>double(radius)*radius;
}
constexpr int client_scale(int native,int requested,bool supported){return supported&&(requested==50||requested==75)&&native>=50&&native<=100? (native<requested?native:requested):native;}
constexpr bool array_singleton(unsigned mode,int first,int count,int instances){return mode==4&&first>=0&&count>0&&instances==1;}
}
