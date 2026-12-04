#include "performance_policy.h"
#include <iostream>
using namespace osmium::live;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    CHECK(selected_mask(false,false,true)==0);
    CHECK(selected_mask(true,true,false)==511);
    CHECK(selected_mask(true,true,true)==342);
    CHECK(selected_mask(true,false,true)==6);
    CHECK(selected_mask(false,true,true)==336);
    CHECK(cohort_index(false,false,true,true,false)==0);
    CHECK(cohort_index(true,true,false,true,false)==11);
    CHECK(cohort_index(true,true,true,true,true)==31);
    CHECK(cohort_index(false,false,false,false,true)==16);
    CHECK(cohort_index(false,false,false,false,false,true)==32);
    CHECK(cohort_index(true,true,true,true,true,true)==63);
    unsigned light=0,full=0;
    for(unsigned i=0;i<256;++i){light+=sample_frame(i,false);full+=sample_frame(i,true);}
    CHECK(light==16&&full==256);
}
