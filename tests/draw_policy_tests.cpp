#include "draw_policy.h"
#include <iostream>
using osmium::live::eligible_single_draw;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    CHECK(eligible_single_draw(4,6,0x1403,1));
    CHECK(eligible_single_draw(4,6,0x1401,1));
    CHECK(eligible_single_draw(4,6,0x1405,1));
    CHECK(!eligible_single_draw(4,6,0x1403,0));
    CHECK(!eligible_single_draw(4,6,0x1403,2));
    CHECK(!eligible_single_draw(4,0,0x1403,1));
    CHECK(!eligible_single_draw(4,-1,0x1403,1));
    CHECK(!eligible_single_draw(5,6,0x1403,1));
    CHECK(!eligible_single_draw(4,6,0x1406,1));
}
