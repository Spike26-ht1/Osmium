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
 std::istringstream dual("fps_cap=45\ndetailed_hud=1\nfps_cap=999\n");auto d=read_config(dual);assert(d.fps_cap==45&&d.detailed_hud);
 assert(cap_delay_ns(30,10000000)==23333333);assert(cap_delay_ns(60,20000000)==0);assert(cap_delay_ns(0,0)==0);assert(cap_delay_ns(45,-1)==0);
 Config defaults;assert(texture_value(0x84FE,8,defaults)==8);assert(texture_value(0x2801,0x2703,defaults)==0x2703);
}
