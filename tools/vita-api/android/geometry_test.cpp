#include "geometry.hpp"
#include <cassert>
#include <limits>
int main(){
 using vita::triangle_upper;
 assert(triangle_upper(4,36)==12);assert(triangle_upper(5,4)==2);assert(triangle_upper(6,4)==2);
 assert(triangle_upper(1,100)==0);assert(triangle_upper(4,-1)==0);
 const float v[]={0,0,0,1,0,0,1,1,0,0,1,0,0,0,1};
 const uint32_t i[]={0,1,2,0,2,3,0,0,0,0,2,4};
 VitaMeshSummary s{};
 assert(vita::analyze_mesh(VITA_MESH_TERRAIN,v,5,i,12,s));
 assert(s.triangles==4&&s.vertices==5&&s.axis_triangles[4]==2&&s.degenerate==1&&s.other_triangles==1);
 assert(s.min_xyz[0]==0&&s.max_xyz[2]==1);
 const float cube[]={0,0,0,1,0,0,1,1,0,0,1,0,0,0,1,1,0,1,1,1,1,0,1,1};
 const uint32_t faces[]={0,2,1,0,3,2,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,0,1,5,0,5,4,3,7,6,3,6,2};
 assert(vita::analyze_mesh(VITA_MESH_BLOCK_ENTITY,cube,8,faces,36,s));
 assert(s.triangles==12&&s.vertices==8&&s.degenerate==0&&s.other_triangles==0);
 for(auto n:s.axis_triangles)assert(n==2);
 uint32_t bad[]={0,1,6};
 assert(!vita::analyze_mesh(1,v,5,bad,3,s));assert(!vita::analyze_mesh(4,v,5,i,12,s));
 assert(!vita::analyze_mesh(1,nullptr,5,i,12,s));assert(!vita::analyze_mesh(1,v,4097,i,12,s));
 float invalid[]={0,0,std::numeric_limits<float>::infinity()};
 assert(!vita::analyze_mesh(1,invalid,1,i,3,s));
}
