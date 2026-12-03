#include "osmium/selftest.h"
#include "osmium/api.h"
#include <iostream>
int main(){
    osmium_reset_frames();
    if(!osmium_record_frame(12))return 1;
    auto mask=osmium_selftest();
    std::cout<<"selftest_mask="<<mask<<" expected="<<OSMIUM_TEST_ALL<<"\n";
    return mask==OSMIUM_TEST_ALL&&osmium_frame_stats().samples==1?0:1;
}
