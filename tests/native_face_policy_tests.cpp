#include "native_face_policy.h"
#include <iostream>
using namespace osmium::terrain;
#define CHECK(x) do {if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    CHECK(leaf_name("minecraft:oak_leaves")&&!leaf_name("custom:oak_leaves")&&!leaf_name("minecraft:oak_log"));
    CHECK(unit_cube({0,0,0,1,1,1})&&!unit_cube({0,0,0,1,.5f,1}));
    Pos p{};CHECK(integer_position({-16,0,15},p));CHECK(!integer_position({0.5f,0,0},p));
    Pos o{-16,0,0};CHECK(in_section(p,o));CHECK(!in_section(neighbor(p,5),{-32,0,0}));
    CHECK(same_leaf_face(true,true,true,true,true,true,false,true));
    CHECK(!same_leaf_face(true,true,true,true,true,false,false,true));
    CHECK(!same_leaf_face(true,true,true,true,true,true,true,true));
    CHECK(!same_leaf_face(true,true,true,true,true,true,false,false));
}
