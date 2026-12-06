#include "visibility_graph.h"
#include <iostream>
using namespace osmium::visibility;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
CaveSection make(Pos origin,bool allOpen){
    CaveSection s;for(int z=0;z<16;++z)for(int y=0;y<16;++y)for(int x=0;x<16;++x)s.observe({origin.x+x,origin.y+y,origin.z+z},!allOpen);return s;
}
void set(CaveSection& s,int x,int y,int z){s.cells[x+16*y+256*z]=Occupancy::Open;}
int main(){
    auto solid=Section::from(make({0,0,0},false));CHECK(solid.complete&&solid.components==0);
    auto empty=Section::from(make({0,0,0},true));CHECK(empty.complete&&empty.components==1);
    for(unsigned i=0;i<4096;++i){CHECK(solid.label[i]==0);CHECK(empty.label[i]==1);}
    auto outside=evaluate({empty},{0,0,0});CHECK(outside.cameraOpen&&outside.reachable==1&&outside.unknownEdges==6);
    CaveSection partial;partial.observe({0,0,0},false);CHECK(!Section::from(partial).complete);
    auto a=make({0,0,0},false);set(a,2,2,2);set(a,8,8,8);
    auto sa=Section::from(a);CHECK(sa.complete&&sa.components==2);
    auto r=evaluate({sa},{2,2,2});CHECK(r.cameraOpen&&r.reachable==1&&r.isolated==1);
    r=evaluate({sa},{3,3,3});CHECK(r.cameraKnown&&!r.cameraOpen&&r.isolated==0);
    r=evaluate({sa},{18,3,3});CHECK(!r.cameraKnown&&r.isolated==0);
    auto b=make({16,0,0},false);set(a,15,4,4);set(b,0,4,4);
    r=evaluate({Section::from(a),Section::from(b)},{2,2,2});CHECK(r.matchedCells==1&&r.isolated==3&&r.isolatedSections==1);
    set(b,0,5,4);set(b,1,5,4);r=evaluate({Section::from(a),Section::from(b)},{16,4,4});CHECK(r.cameraOpen&&r.matchedCells==1&&r.reachable==2);
    auto open=Section::from(make({-16,0,0},true));r=evaluate({open},{-1,3,3});CHECK(r.cameraOpen&&r.reachable==1&&r.isolated==0);
}
