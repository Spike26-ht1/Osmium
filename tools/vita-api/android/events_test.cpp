#include "events.hpp"
#include <cassert>
int main(){
 vita::Batch batch;
 assert(!batch.push({0,0,0,0,0}));
 for(unsigned i=0;i<64;++i)assert(batch.push({1,i,i*2,0,7}));
 assert(!batch.push({2,65,0,0,0}));
 assert(batch.dropped==1 && batch.items[63].swaps==126);
 auto copy=batch;batch={};
 assert(batch.push({2,66,0,1,0}) && copy.items[0].source==1 && batch.dropped==0);
}
