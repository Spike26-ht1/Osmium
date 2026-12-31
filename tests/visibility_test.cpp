#include "visibility_engine.hpp"
#include "chunk_visibility.hpp"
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

 // Cell cache reset must restore its configured budget, not the default.
 {
  using namespace osmium::occlusion;
  CellCache cells{2};
  uint64_t hits=0,exhausted=0,queries=0;
  auto query=[&](){++queries;return Cell::Open;};
  assert(cells.remaining()==2);
  assert(cells.lookup(1,0,0,0,query,hits,exhausted)==Cell::Open);
  assert(cells.lookup(1,1,0,0,query,hits,exhausted)==Cell::Open);
  assert(cells.lookup(1,2,0,0,query,hits,exhausted)==Cell::Unknown);
  assert(queries==2&&exhausted==1&&cells.remaining()==0);
  cells.reset();
  assert(cells.remaining()==2);
  assert(cells.lookup(1,2,0,0,query,hits,exhausted)==Cell::Open);
  assert(queries==3&&cells.remaining()==1);
 }

 // Real full-box section policy used by the native frame submission hook.
 using osmium::occlusion::Cell;
 auto wall=[](int,int y,int){return y==30?Cell::OpaqueFull:Cell::Open;};
 auto open=[](int,int,int){return Cell::Open;};
 auto hole=[](int x,int y,int z){return y==30&&!(x==8&&z==8)?Cell::OpaqueFull:Cell::Open;};
 auto unknown=[](int,int y,int){return y==30?Cell::Unknown:Cell::Open;};
 const std::array<int,3> section{0,0,0};
 const std::array<float,3> eye{8.5f,32.5f,8.5f};
 assert(osmium::chunk::cave_render_occluded(section,eye,wall,96));
 assert(!osmium::chunk::cave_render_occluded(section,eye,open,96));
 assert(!osmium::chunk::cave_render_occluded(section,eye,hole,96));
 assert(!osmium::chunk::cave_render_occluded(section,eye,unknown,96));
 assert(!osmium::chunk::cave_render_occluded(section,eye,wall,1));
 assert(!osmium::chunk::cave_render_occluded(section,{8,8,8},wall,96));
 assert(!osmium::chunk::cave_render_occluded(section,{8,NAN,8},wall,96));
 assert(!osmium::chunk::cave_render_occluded({1,0,0},eye,wall,96));
 auto sidewall=[](int x,int,int){return x==30?Cell::OpaqueFull:Cell::Open;};
 assert(osmium::chunk::cave_render_occluded(section,{32.5f,8.5f,8.5f},sidewall,96));
 // Diagonal support removes only cells entirely outside the projection.
 // An angled section requires fewer cells than its rectangular envelope.
 {
  using namespace osmium::occlusion;
  const Point e{-19.5,32.5,-19.5};const Bounds b{{-2,-2,-2},{18,18,18}};
  auto angled=[](int x,int y,int z){
   if(y!=29||double(z)+x+2.<-35.9565-0.002||double(z)+x>-23.4828+0.002||
      double(z)-x+1.<-4.13793-0.002||double(z)-x-1.>4.13793+0.002)return Cell::Open;
   return Cell::OpaqueFull;
  };
  assert(!hidden(e,b,angled,96,false));
  assert(hidden(e,b,angled,96,true));
  auto aperture=[&](int x,int y,int z){return x==-16&&y==29&&z==-16?Cell::Open:angled(x,y,z);};
  assert(!hidden(e,b,aperture,96,true));
 }

}
