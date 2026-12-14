#include "terrain_atlas_policy.hpp"
#include <cassert>
using namespace osmium::terrain_atlas;
int main(){
 Meta a{2048,1024,5,16,0,11173888},b{1024,512,5,8,1,2793472};
 assert(valid(a)&&valid(b)&&target(a,16777216)==524288);
 assert(accepted(a,b,524288));assert(!accepted(a,a,524288));
 auto bad=b;bad.shift=2;assert(!accepted(a,bad,524288));
 bad=b;bad.bytes=a.bytes;assert(!accepted(a,bad,524288));
 bad=b;bad.w=0;assert(!valid(bad));
 bad=b;bad.w=1000;assert(!valid(bad));
 bad=b;bad.levels=0;assert(!valid(bad));
 bad=b;bad.levels=32;assert(!valid(bad));
 bad=b;bad.padding=1024;assert(!valid(bad));
 bad=a;bad.shift=1;assert(!target(bad,16777216));
 bad=a;bad.w=8192;assert(!target(bad,16777216));
 bad=a;bad.bytes=0;assert(!target(bad,16777216));
 assert(!target(a,0));assert(!target(a,524288));
 assert(!accepted(a,b,0));
}
