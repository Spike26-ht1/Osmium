#include "cave_policy.h"
#include <iostream>
using namespace osmium::terrain;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    CHECK(section(-1)==-1&&section(-16)==-1&&section(-17)==-2);
    CaveSection c;c.observe({3,3,3},false);
    CHECK(c.analyze().sealedOpen==0);
    const Pos walls[]={{2,3,3},{4,3,3},{3,2,3},{3,4,3},{3,3,2},{3,3,4}};
    for(auto p:walls)c.observe(p,true);
    auto r=c.analyze();CHECK(r.known==7&&r.solid==6&&r.sealedOpen==1);
    c.observe(walls[0],false);r=c.analyze();CHECK(r.conflicts==1&&r.sealedOpen==0);
    c.observe({19,3,3},true);CHECK(c.analyze().known==6);
    QueryMemo m;int reg=0;auto& e=m.slot(&reg,{1,2,3});e={&reg,{1,2,3},true,0};CHECK(m.slot(&reg,{1,2,3}).value);
}
