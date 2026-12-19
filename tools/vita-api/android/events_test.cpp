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

 vita::Rates rates;double r=0;
 assert(!rates.update({1,100,50,0,1},r));
 assert(!rates.update({2,200,999,0,1},r));
 assert(rates.update({1,5100,200,0,1},r)&&r==30);
 assert(!rates.update({1,5100,250,0,1},r));
 assert(rates.update({1,15100,300,2,1},r)&&r==10);
 assert(rates.low==10 && rates.worst_start==5100 && rates.failures==2);
 assert(rates.mean()>16.66 && rates.mean()<16.67);
 assert(!rates.update({1,16000,0,0,1},r)&&rates.resets==1);
 assert(rates.update({1,17000,0,0,1},r)&&rates.low==0);
}
