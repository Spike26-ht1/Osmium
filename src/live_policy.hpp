#pragma once
#include <cstdint>
namespace osmium::live8 {
constexpr unsigned group(unsigned slot){return slot<2?1u:slot<4?2u:4u;}
constexpr bool valid(unsigned slot,unsigned v){
 return slot==0||slot>=4?v<=1:slot==1?v>=0x0200&&v<=0x0207:slot==2?v==0x0404||v==0x0405||v==0x0408:v==0x0900||v==0x0901;
}
struct Entry{bool known=false;unsigned value=0,duplicates=0;};
constexpr bool audit(unsigned count){return count==1||count%16==0;}
constexpr bool singleton(unsigned mode,int count,unsigned type,int instances){return mode==4&&count>0&&instances==1&&(type==0x1401||type==0x1403||type==0x1405);}
}
