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
