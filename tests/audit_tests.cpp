#include "audit_policy.h"
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;} } while(0)
int main(){
    osmium::live::AuditCadence strict,balanced;
    unsigned a=0,b=0;
    for(unsigned j=0;j<130;++j){
        strict.changed();balanced.changed();
        a+=strict.duplicate(false);b+=balanced.duplicate(true);
    }
    CHECK(a==130&&b==3);
    CHECK(!balanced.duplicate(true));
    balanced={};CHECK(balanced.duplicate(true));
    for(unsigned j=1;j<64;++j)CHECK(!balanced.duplicate(true));
    CHECK(balanced.duplicate(true));
    strict={};CHECK(strict.duplicate(false));CHECK(!strict.duplicate(false));strict.changed();CHECK(strict.duplicate(false));
}
