#include "native_options_policy.h"
#include <iostream>
using namespace osmium::phase;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    CHECK(culler_mode(3,true,true)==1);
    for(unsigned i=0;i<256;++i){CHECK(culler_mode(uint8_t(i),false,true)==i);CHECK(culler_mode(uint8_t(i),true,false)==i);if(i!=3)CHECK(culler_mode(uint8_t(i),true,true)==i);}
    CHECK(leaf_identity(40,"gfx_transparentleaves")&&!leaf_identity(41,"gfx_transparentleaves")&&!leaf_identity(40,"gfx_fancyskies"));
    CHECK(true_option("1")&&true_option("true")&&!true_option("0")&&false_option("0"));
    CHECK(selector_role(0x39407114,0xf944be68)==0&&selector_role(0x39407514,0xf946da68)==1);
    CHECK(selector_role(0x39407114,0xf946da68)==-1);
    CHECK(leaf_action(true,false,true,true,true)==LeafAction::ForceOpaque);
    CHECK(leaf_action(false,true,true,false,true)==LeafAction::RestoreOriginal);
    CHECK(leaf_action(false,false,true,false,true)==LeafAction::Forward);
    CHECK(leaf_action(true,true,true,false,true)==LeafAction::Forward);
    CHECK(leaf_action(false,true,false,false,true)==LeafAction::Forward);
    CHECK(leaf_action(false,true,true,false,false)==LeafAction::Forward);
    CHECK(branch_target(0xb7b8564,0x94000052)==0xb7b86ac);
    CHECK(branch_target(0x1000,0x97ffffff)==0xffc);
    CHECK(branch_target(0x1000,0x14000000)==0);
}
