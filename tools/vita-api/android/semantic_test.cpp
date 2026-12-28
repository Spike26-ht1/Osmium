#include "semantic_policy.hpp"
#include "semantic_proof.hpp"
#include <cassert>
#include <limits>
int main(){
 using namespace vita;
 float p[]={1,2,3},b[]={0,1,2,2,3,4};
 assert(valid_bounds(p,b));b[3]=-1;assert(!valid_bounds(p,b));b[3]=300;assert(!valid_bounds(p,b));b[3]=2;p[0]=100;assert(!valid_bounds(p,b));p[0]=std::numeric_limits<float>::quiet_NaN();assert(!valid_bounds(p,b));
 for(unsigned i=0;i<5;++i){assert(branch_target(normal_calls[i],normal_edges[i][1])==normal_rva);assert(branch_target(alternate_calls[i],alternate_edges[i][1])==alternate_rva);}
 assert(branch_target(0x1000,0x97ffffff)==0xffc);assert(!branch_target(0x1000,0));

 float origin[3]={},point[3]={24,0,0};
 assert(distance_band(point,origin)==0);
 point[0]=24.1f;assert(distance_band(point,origin)==1);
 point[0]=-48;assert(distance_band(point,origin)==1);
 point[0]=-49;assert(distance_band(point,origin)==2);
 point[1]=NAN;assert(distance_band(point,origin)==3);
 assert(distance_band(nullptr,origin)==3);
 assert(subject_group(4877)==0&&subject_group(64)==1&&subject_group(319)==2&&subject_group(0)==4);
}
