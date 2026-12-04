#pragma once
#include <array>
#include <cmath>
#include <cstdint>
namespace osmium::live {
enum class BenchAction { None, Selective, Baseline, Finished };
struct BenchSample { uint64_t n=0; double total=0; };
struct BenchmarkRun {
    // Phase 0 warmup A, 1 measure A, 2 warmup B, 3 measure B,
    // 4 warmup A, 5 measure A, 6 finished. Only adjacent world
    // intervals supplied by caller count. Long gaps are excluded.
    unsigned phase=0;
    bool cancelled=false;
    double elapsed=0;
    std::array<BenchSample,3> samples{};
    void start(){*this={};}
    void cancel(){cancelled=true;}
    bool complete()const{return phase==6&&!cancelled;}
    BenchAction advance(double ms){
        if(cancelled||complete()||!std::isfinite(ms)||ms<=0||ms>1000)return BenchAction::None;
        elapsed+=ms;
        if(phase&1u){auto& s=samples[phase/2];++s.n;s.total+=ms;}
        if(elapsed<(phase&1u?20000.0:2000.0))return BenchAction::None;
        elapsed=0;++phase;
        if(phase==2)return BenchAction::Selective;
        if(phase==4)return BenchAction::Baseline;
        if(phase==6)return BenchAction::Finished;
        return BenchAction::None;
    }
};
constexpr unsigned index_bin(unsigned n){return n<=64?0:n<=256?1:n<=1024?2:3;}
}
