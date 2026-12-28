#include "terrain_policy.hpp"
#include "mesh_capture.hpp"
#include <cassert>
int main(){
 using namespace vita;
 QuadCapture q;VertexInput a{0,0,0,0,0},b{1,0,0,1,0},c{1,1,0,1,1},d{0,1,0,0,1};
 assert(!q.push(quad_sites[0][0],1,a));assert(!q.push(quad_sites[0][1],1,b));assert(!q.push(quad_sites[0][2],1,c));assert(q.push(quad_sites[0][3],1,d));
 VitaMeshSummary s{};assert(summarize_quad(q.input,s));assert(s.axis_triangles[4]==2&&s.degenerate==0);
 assert(!q.push(quad_sites[0][0],1,a));assert(!q.push(quad_sites[0][1],2,b));assert(!q.push(quad_sites[0][2],1,c));assert(!q.push(quad_sites[0][3],1,d));
 assert(!q.push(quad_sites[1][0],1,a));assert(!q.push(0,1,b));assert(!q.push(quad_sites[1][1],1,b));
 for(unsigned g=3;g<9;++g){
  assert(!q.push(quad_sites[g][0],1,a));assert(!q.push(quad_sites[g][1],1,b));assert(!q.push(quad_sites[g][2],1,c));assert(q.push(quad_sites[g][3],1,d));assert(q.group==g);
 }
 uint32_t count=0;assert(vector_count({0x1000,0x1024,0x1030},12,count)&&count==3);
 assert(vector_count({},4,count)&&count==0);
 assert(!vector_count({0x1000,0xff0,0x1030},12,count));
 assert(!vector_count({0x1000,0x1025,0x1030},12,count));
 assert(!vector_count({0x1000,0x1024,0x1010},12,count));
 uint32_t good[]={0,2,1};assert(valid_index_prefix(good,3,3)&&!valid_index_prefix(good,3,2));
 float xyz[]={0,0,0,1,0,0,1,1,0};assert(summarize_native_triangle_prefix(xyz,3,s)&&s.axis_triangles[4]==1);
 assert(!summarize_native_triangle_prefix(xyz,2,s));
 assert(!valid_vertex({NAN,0,0,0,0}));
 uint32_t idx[]={0,1,2,0,2,3,8,8,9,10,11,12};auto z=summarize_index_prefix(idx,12);assert(z.min==0&&z.max==12&&z.quad_like==1&&z.degenerate==1&&z.groups==2);
}
