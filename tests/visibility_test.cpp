#include "visibility_engine.hpp"
#include <cassert>
#include <limits>
using namespace osmium::visibility;
int main(){
 const View v{{0,0,0},1,2,true};
 Subject s{Kind::actor,{{5,-1,-1},{6,1,1}},1,1,2,true,false};
 Occluder w{{{2,-2,-2},{3,2,2}},1,2,true};
 auto run=[&]{return classify(s,v,std::span<const Occluder>(&w,1));};
 assert(run()==Decision::occluded);
 s.kind=Kind::block_actor;assert(run()==Decision::occluded);
 w.opaque_loaded=false;assert(run()==Decision::keep);w.opaque_loaded=true;
 w.bounds.hi[1]=0;assert(run()==Decision::keep);w.bounds.hi[1]=2;
 w.revision=3;assert(run()==Decision::keep);w.revision=2;
 s.protected_pass=true;assert(run()==Decision::keep);s.protected_pass=false;
 s.identity=0;assert(run()==Decision::keep);s.identity=1;
 s.certified=false;assert(run()==Decision::keep);s.certified=true;
 assert(classify(s,v,{})==Decision::keep);
 auto old=s.bounds;s.bounds.lo[0]=1;assert(run()==Decision::keep);s.bounds=old;
 auto bad=v;bad.eye[0]=std::numeric_limits<double>::quiet_NaN();
 assert(classify(s,bad,std::span<const Occluder>(&w,1))==Decision::keep);
 s.bounds={{-6,-1,-1},{-5,1,1}};w.bounds={{-3,-2,-2},{-2,2,2}};
 assert(run()==Decision::occluded);
 assert(contains(s.bounds,{-5.5,0,0}));
 assert(!contains(s.bounds,{1,0,0}));
 s.bounds.hi[0]=s.bounds.lo[0];assert(run()==Decision::keep);
}
