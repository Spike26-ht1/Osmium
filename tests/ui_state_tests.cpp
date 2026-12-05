#include "ui_state_policy.h"
#include "cave_policy.h"
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    using namespace osmium::uiopt;
    StateEntry e;Value a{1,2,3,4},b{1,2,3,5};
    CHECK(!e.same(a));e.remember(a);CHECK(e.same(a)&&!e.same(b));CHECK(e.audit());
    for(int i=1;i<64;++i)CHECK(!e.audit());CHECK(e.audit());e.reset();CHECK(!e.same(a));
    CHECK(common_blend(0x0302)&&!common_blend(0x0304));CHECK(blend_equation(0x8006)&&!blend_equation(0));
    using namespace osmium::terrain;
    CaveSection c;auto p=c.portals();CHECK(p.connected==15&&!p.complete);
    for(int z=0;z<16;++z)for(int y=0;y<16;++y)c.observe({8,y,z},true);
    p=c.portals();CHECK(p.connected==14&&!p.complete);
    c.observe({8,8,8},false);CHECK(c.portals().connected==15);
    CaveSection all;for(int z=0;z<16;++z)for(int y=0;y<16;++y)for(int x=0;x<16;++x)all.observe({x,y,z},true);
    p=all.portals();CHECK(p.connected==0&&p.complete);
}
