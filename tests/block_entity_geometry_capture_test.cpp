#include "block_entity_geometry_capture.hpp"
#include <cassert>
#include <cstdint>
int main(){
 using namespace osmium::block_entity_geometry;
 Capture<3> capture;
 assert(capture.total_calls()==0&&capture.payload_mask()==0);
 assert(!capture.note_call(3));
 Payload64 payload{};
 for(uint32_t i=0;i<payload.words.size();++i)payload.words[i]=0x10203040u+i;
 assert(capture.note_call(0));
 assert(!capture.payload(0));
 assert(!capture.note_call(0));
 assert(capture.save_first_payload(0,payload));
 assert(!capture.save_first_payload(0,payload));
 assert(capture.calls(0)==2&&capture.total_calls()==2);
 assert(capture.payload_mask()==1u&&capture.payload(0));
 for(uint32_t i=0;i<payload.words.size();++i)
  assert(capture.payload(0)->words[i]==payload.words[i]);
 assert(capture.note_call(2));
 assert(!capture.payload(1)&&capture.calls(1)==0);
 assert(capture.total_calls()==3);
 assert(capture.save_first_payload(2,payload));
 assert(capture.payload_mask()==5u);
 return 0;
}
