#pragma once
#include <array>
#include <cstdint>
namespace vita {
struct Sample { uint32_t source; uint64_t time_ms,swaps,failed; uint32_t mask; uint32_t screens=0; int32_t cap=-1; int32_t scale=-1; };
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

namespace vita {
struct Rates {
    Sample prev{};
    uint64_t elapsed=0, successes=0, failures=0, worst_start=0, worst_end=0;
    unsigned intervals=0, resets=0;
    double low=0;
    bool update(Sample s, double& rate){
        if(!s.source)return false;
        auto old=prev;
        if(old.source && old.source!=s.source)return false;
        if(old.source && s.time_ms<=old.time_ms)return false;
        prev=s;
        if(!old.source)return false;
        if(s.swaps<old.swaps||s.failed<old.failed){++resets;return false;}
        auto dt=s.time_ms-old.time_ms, frames=s.swaps-old.swaps;
        rate=1000.0*frames/dt;
        if(!intervals || rate<low){low=rate;worst_start=old.time_ms;worst_end=s.time_ms;}
        ++intervals;elapsed+=dt;successes+=frames;failures+=s.failed-old.failed;return true;
    }
    double mean() const{return elapsed?1000.0*successes/elapsed:0;}
};
}
