#include "osmium/selftest.h"
#include "osmium/engine.h"
#include <memory>
uint32_t osmium_selftest(){
    std::unique_ptr<OsmiumEngine,decltype(&osmium_engine_destroy)> e(
        osmium_engine_create(),osmium_engine_destroy);
    if(!e)return 0;
    uint32_t passed=0;
    const float p[]={1,0,0,1,-1,0,0,1,0,1,0,1,0,-1,0,1,0,0,1,1,0,0,-1,1};
    const OsmiumBox boxes[]={{{0,0,0},{1,1,1}},{{2,0,0},{3,1,1}},{{1,0,0},{2,1,1}}};
    uint8_t v[3]={};
    const bool initial=osmium_engine_visibility(e.get(),p,boxes,3,v)&&v[0]&&v[1]&&v[2];
    osmium_engine_capabilities(e.get(),OSMIUM_ALL);
    if(!osmium_engine_configure(e.get(),{OSMIUM_ALL,8192}))return 0;
    if(osmium_engine_visibility(e.get(),p,boxes,3,v)&&v[0]&&!v[1]&&v[2])
        passed|=OSMIUM_TEST_VISIBILITY;
    auto* ptr=osmium_engine_scratch(e.get(),512);
    if(ptr&&osmium_engine_scratch(e.get(),256)==ptr&&!osmium_engine_scratch(e.get(),8193))
        passed|=OSMIUM_TEST_SCRATCH;
    OsmiumJob jobs[]={{1,0,9},{2,1,20},{3,0,1},{4,0,1}};
    if(osmium_engine_order_jobs(e.get(),jobs,4)&&jobs[0].id==2&&jobs[1].id==3&&jobs[2].id==4&&jobs[3].id==1)
        passed|=OSMIUM_TEST_PRIORITY;
    osmium_engine_capabilities(e.get(),0);
    if(initial&&osmium_engine_visibility(e.get(),p,boxes,3,v)&&v[0]&&v[1]&&v[2]&&
       !osmium_engine_scratch(e.get(),64)&&osmium_engine_diagnostics(e.get()).effective_features==0)
        passed|=OSMIUM_TEST_FALLBACK;
    return passed;
}
