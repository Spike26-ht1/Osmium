#include "policy.hpp"
#include <cassert>
#include <sstream>
int main(){using namespace osmium;
 std::istringstream in("vsync=0\nanisotropy=2\nlighter_min_filter=1\ndiagnostics=0\nanisotropy=99\nvsync=1x\n"); auto c=read_config(in);
 assert(c.vsync==0&&c.anisotropy==2&&c.lighter_min_filter&&!c.diagnostics);
 assert(swap_interval(1,0,1,2)==1);assert(swap_interval(1,0,0,2)==0);assert(swap_interval(2,-1,0,1)==2);
 assert(texture_value(0x84FE,8.f,c)==2.f);assert(texture_value(0x84FE,1,c)==1);assert(texture_value(0x84FE,0,c)==0);
 assert(texture_value(0x2801,0x2703,c)==0x2702);assert(texture_value(0x2801,0x2601,c)==0x2601);assert(texture_value(0x2800,0x2703,c)==0x2703);
 std::istringstream hud("fps=1\ncorner=3\npt=1\ncorner=8\n"); auto h=read_config(hud);assert(h.fps&&h.corner==3&&h.pt);
 Config defaults;assert(texture_value(0x84FE,8,defaults)==8);assert(texture_value(0x2801,0x2703,defaults)==0x2703);
}
