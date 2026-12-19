#pragma once
#include <array>
#include <cstdint>
namespace vita {
struct Sample { uint32_t source; uint64_t time_ms,swaps,failed; uint32_t mask; };
// Protected by the bridge state mutex. Flush in batches outside that mutex.
struct Batch {
    std::array<Sample,64> items{};
    unsigned size=0, dropped=0;
    bool push(Sample s){
        if(!s.source)return false;
        if(size==items.size()){++dropped;return false;}
        items[size++]=s;return true;
    }
};
}
