#include "chunk_lifecycle.h"
#include <iostream>
using namespace osmium::visibility;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
CaveSection full(Pos key){CaveSection s;for(int z=0;z<16;++z)for(int y=0;y<16;++y)for(int x=0;x<16;++x)s.observe({key.x*16+x,key.y*16+y,key.z*16+z},false);return s;}
int main(){
    Lifecycle<2> b;Pos a{0,0,0},far{4,0,0};auto sa=full(a),sf=full(far);
    auto t1=b.begin(a,1,true,1);CHECK(t1&&b.enqueue(t1,sa,1,2));
    auto t2=b.begin(a,1,true,3);CHECK(t2>t1&&b.stats.coalesced==1&&!b.enqueue(t1,sa,1,4));
    CHECK(b.enqueue(t2,sa,1,4));auto t3=b.begin(far,1,true,5);CHECK(b.enqueue(t3,sf,1,6));
    CHECK(!b.begin({2,0,0},1,true,7)&&b.stats.overflow==1);
    auto work=b.take(a,8);CHECK(work&&work->key.ticket==t2);
    auto t4=b.begin(a,1,true,9);CHECK(t4>t3&&!b.complete(work->key,Section::from(work->snapshot),10));
    b.abandon(t4,1);CHECK(b.count(Lifecycle<2>::State::Free)==1);
    work=b.take(a,11);CHECK(work&&work->key.ticket==t3);
    CHECK(b.complete(work->key,Section::from(work->snapshot),12));
    CHECK(b.count(Lifecycle<2>::State::Ready)==1);
    CHECK(!b.begin(far,1,false,13)&&b.count(Lifecycle<2>::State::Ready)==0);
    auto t5=b.begin(a,1,true,14);CHECK(b.enqueue(t5,sa,1,15));work=b.take(a,16);
    CHECK(b.sync(2)&&!b.complete(work->key,Section::from(work->snapshot),17));
    CHECK(!b.begin(a,1,true,18));auto t6=b.begin(a,2,true,19);CHECK(t6>t5);
    CaveSection partial;partial.observe({0,0,0},false);CHECK(!b.enqueue(t6,partial,2,20));
    auto t7=b.begin(a,2,true,21);CHECK(b.enqueue(t7,sa,2,22));b.expire(100,10);
    CHECK(!b.take(a,101));CHECK(b.stats.expired==1);
    auto t8=b.begin(a,2,true,102);b.clear();CHECK(!b.enqueue(t8,sa,2,103));
    // Differential checks against both original independent traversals.
    uint32_t seed=1234567;
    for(unsigned trial=0;trial<80;++trial){
        CaveSection c;c.started=trial!=0;
        for(auto& x:c.cells){seed=1664525u*seed+1013904223u;x=static_cast<Occupancy>((seed>>24)&3u);}
        if(trial==1)c=sa;
        if(trial==2)for(auto& x:c.cells)x=Occupancy::Solid;
        auto old=c.analyze();auto p=c.portals();auto n=c.summarize();
        CHECK(n.cells.known==old.known&&n.cells.open==old.open&&n.cells.solid==old.solid&&n.cells.conflicts==old.conflicts&&n.cells.reachableOpen==old.reachableOpen&&n.cells.sealedOpen==old.sealedOpen);
        CHECK(n.portals.complete==p.complete&&n.portals.connected==p.connected);
    }
}
