#include "terrain_policy.hpp"
#include <cassert>
int main(){
 using namespace vita;
 QuadCapture q;VertexInput a{0,0,0,0,0},b{1,0,0,1,0},c{1,1,0,1,1},d{0,1,0,0,1};
 assert(!q.push(quad_sites[0][0],1,a));assert(!q.push(quad_sites[0][1],1,b));assert(!q.push(quad_sites[0][2],1,c));assert(q.push(quad_sites[0][3],1,d));
 VitaMeshSummary s{};assert(summarize_quad(q.input,s));assert(s.axis_triangles[4]==2&&s.degenerate==0);
 assert(!q.push(quad_sites[0][0],1,a));assert(!q.push(quad_sites[0][1],2,b));assert(!q.push(quad_sites[0][2],1,c));assert(!q.push(quad_sites[0][3],1,d));
 assert(!q.push(quad_sites[1][0],1,a));assert(!q.push(0,1,b));assert(!q.push(quad_sites[1][1],1,b));
 assert(!valid_vertex({NAN,0,0,0,0}));
 uint32_t idx[]={0,1,2,0,2,3,8,8,9,10,11,12};auto z=summarize_index_prefix(idx,12);assert(z.min==0&&z.max==12&&z.quad_like==1&&z.degenerate==1&&z.groups==2);
}
