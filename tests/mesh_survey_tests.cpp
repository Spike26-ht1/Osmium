#include "mesh_survey.h"
#include <iostream>
using namespace osmium::terrain;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    auto v=validate_vector({0x1000,0x1030,0x1060},12,100);
    CHECK(v.valid&&v.size==4&&v.capacity==8);
    CHECK(validate_vector({},12,100).valid);
    CHECK(!validate_vector({0x1000,0x999,0x1060},12,100).valid);
    CHECK(!validate_vector({0x1000,0x1031,0x1060},12,100).valid);
    CHECK(!validate_vector({0x1000,0x1030,0x1060},12,5).valid);
    CHECK(!validate_vector({0,12,24},12,100).valid);
    CHECK(plausible_chunk_origin(-16,-64,32)&&!plausible_chunk_origin(1,0,32));
}
