#pragma once
#include <array>
namespace osmium::live8 {
using State4=std::array<int,4>;
constexpr bool rectangle_valid(State4 a){return a[2]>=0&&a[3]>=0;}
constexpr bool boolean4_valid(State4 a){for(int v:a)if(v!=0&&v!=1)return false;return true;}
constexpr bool same4(State4 a,State4 b){return a==b;}
constexpr bool vector_duplicate(bool known,State4 last,State4 requested,State4 actual){return known&&same4(last,requested)&&same4(requested,actual);}
}
