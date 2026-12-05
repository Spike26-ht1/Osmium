#include "phase_policy.h"
#include <iostream>
using namespace osmium::phase;
#define CHECK(x) do {if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    // Actual archived OreUI render metadata xref.
    CHECK(address_pair(0x9995d88,0x9004f726,0x9104e0c6)==0x13879138);
    CHECK(address_pair(0x9ebec0c,0xb004d066,0x913000c6)==0x138cbc00);
    CHECK(address_pair(0x9995d88,0x9004f726,0x9104e0c5)==0x13879138);
    CHECK(address_pair(0x9995d88,0x9004f726,0x9104e0e6)==0);
    CHECK(address_pair(0x9995d88,0,0)==0);
    CHECK(native_scope_allowed(Scene::Ore,false,true,false));
    CHECK(!native_scope_allowed(Scene::Json,false,true,false));
    CHECK(native_scope_allowed(Scene::Json,true,false,true));
    CHECK(!native_scope_allowed(Scene::None,true,true,true));
    CHECK(valid_eye({1,70,3},{2,70,3}));CHECK(!valid_eye({1000,70,3},{2,70,3}));
}
