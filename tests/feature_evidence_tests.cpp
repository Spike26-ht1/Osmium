#include "feature_evidence.h"
#include <string_view>
#include <iostream>
using namespace osmium::evidence;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    using std::string_view;
    CHECK(string_view(state(false,true,true,2,2,2))=="not_integrated");
    CHECK(string_view(state(true,false,true,0,0,0))=="unavailable");
    CHECK(string_view(state(true,true,false,2,2,2))=="off");
    CHECK(string_view(state(true,true,true,0,0,0))=="no_callback");
    CHECK(string_view(state(true,true,true,5,0,0))=="no_eligible_work");
    CHECK(string_view(state(true,true,true,5,2,0))=="no_effect");
    CHECK(string_view(state(true,true,true,5,2,1))=="effect_observed");
    CHECK(string_view(state(true,true,true,5,2,1,true))=="quarantined");
    CHECK(string_view(state(true,true,true,5,2,1,false,true))=="preview_observed");
    CHECK(feature_mask(true,true,true,true,true,true)==63);
    CHECK(feature_mask(false,true,false,false,false,true)==34);
}
