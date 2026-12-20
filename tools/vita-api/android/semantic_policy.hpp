#pragma once
#include <cmath>
#include <cstdint>
namespace vita {
inline bool valid_bounds(const float* pos,const float* box){
 for(unsigned i=0;i<3;++i){
  if(!std::isfinite(pos[i])||std::abs(pos[i])>32000000.f||
     !std::isfinite(box[i])||!std::isfinite(box[i+3])||
     std::abs(box[i])>32000000.f||std::abs(box[i+3])>32000000.f||
     box[i]>box[i+3]||double(box[i+3])-box[i]>256.0||
     double(pos[i])<double(box[i])-1.0||double(pos[i])>double(box[i+3])+1.0)return false;
 }
 return true;
}
inline uintptr_t branch_target(uintptr_t pc,uint32_t w){
 if(w>>26!=37)return 0;
 int64_t imm=w&0x3ffffffu;if(imm&0x2000000)imm-=0x4000000;
 return uintptr_t(int64_t(pc)+imm*4);
}
}

namespace vita {
inline unsigned distance_band(const float* p,const float* eye){
 if(!p||!eye)return 3;
 double d=0;
 for(unsigned i=0;i<3;++i){
  if(!std::isfinite(p[i])||!std::isfinite(eye[i])||std::abs(p[i])>31000000||std::abs(eye[i])>31000000)return 3;
  double x=double(p[i])-eye[i];d+=x*x;
 }
 return d<=576?0:d<=2304?1:2;
}
inline unsigned subject_group(int t){
 if(t==4877)return 0;
 if(t==64)return 1;
 if(t==319)return 2;
 return t>0?3:4;
}
}
