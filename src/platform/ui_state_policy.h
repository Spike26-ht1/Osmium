#pragma once
#include <array>
namespace osmium::uiopt {
using Value=std::array<int,4>;
struct StateEntry {
    bool known=false;Value value{};unsigned repeats=0;
    bool same(Value v)const noexcept{return known&&value==v;}
    void remember(Value v)noexcept{known=true;value=v;repeats=0;}
    bool audit()noexcept{return (repeats++&63u)==0;}
    void reset()noexcept{known=false;repeats=0;}
};
constexpr bool common_blend(unsigned v){return v==0||v==1||v==0x0302||v==0x0303;}
constexpr bool blend_equation(unsigned v){return v==0x8006||v==0x8007||v==0x8008||v==0x800A||v==0x800B;}
}
