#pragma once
#include <array>
namespace osmium {
inline constexpr std::array<int,6> render_scale_values{0,75,66,55,50,45};
constexpr bool render_scale_reduced(int p){return p==75||p==66||p==55||p==50||p==45;}
constexpr int render_scale_setting(int p){return render_scale_reduced(p)?p:0;}
}
