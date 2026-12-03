#include "osmium/engine.h"
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    auto* e=osmium_engine_create();CHECK(e);
    CHECK(osmium_engine_diagnostics(e).effective_features==0);
    const float p[]={1,0,0,1,-1,0,0,1,0,1,0,1,0,-1,0,1,0,0,1,1,0,0,-1,1};
    OsmiumBox b[]={{{0,0,0},{1,1,1}},{{2,0,0},{3,1,1}}};
    uint8_t v[2]={};
    CHECK(osmium_engine_visibility(e,p,b,2,v)&&v[0]&&v[1]);
    CHECK(!osmium_engine_scratch(e,128));
    CHECK(!osmium_engine_record_frame(e,16));
    osmium_engine_capabilities(e,OSMIUM_ALL);
    CHECK(osmium_engine_configure(e,{OSMIUM_ALL,8192}));
    CHECK(osmium_engine_visibility(e,p,b,2,v)&&v[0]&&!v[1]);
    CHECK(osmium_engine_visibility(e,nullptr,b,2,v)&&v[0]&&v[1]);
    auto* a=osmium_engine_scratch(e,1024);CHECK(a);
    CHECK(osmium_engine_scratch(e,512)==a);
    CHECK(!osmium_engine_scratch(e,8193));
    CHECK(osmium_engine_scratch(e,8192));
    OsmiumJob j[]={{1,1,5},{2,2,100},{3,1,1},{4,1,1}};
    CHECK(osmium_engine_order_jobs(e,j,4));
    CHECK(j[0].id==2&&j[1].id==3&&j[2].id==4&&j[3].id==1);
    osmium_reset_frames();CHECK(osmium_engine_record_frame(e,12));
    CHECK(osmium_frame_stats().samples==1);
    auto d=osmium_engine_diagnostics(e);
    CHECK(d.boxes_tested==4&&d.boxes_hidden==1&&d.scratch_reuses==1&&d.scratch_allocations==2&&d.priority_batches==1);
    CHECK(!osmium_engine_configure(e,{16,0}));
    CHECK(osmium_engine_diagnostics(e).effective_features==OSMIUM_ALL);
    CHECK(osmium_engine_configure(e,{OSMIUM_FRAME_PROFILE,0}));
    CHECK(!osmium_engine_scratch(e,1));
    CHECK(osmium_engine_visibility(e,p,b,2,v)&&v[0]&&v[1]);
    CHECK(osmium_auto_options(64).scratch_limit_bytes<osmium_auto_options(1024).scratch_limit_bytes);
    osmium_engine_capabilities(e,0);
    CHECK(!osmium_engine_record_frame(e,16));
    osmium_engine_destroy(e);
}
