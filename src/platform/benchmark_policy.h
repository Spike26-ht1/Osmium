#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
namespace osmium::live {
enum class BenchAction { None, Selective, Baseline, Finished };
struct BenchSample { uint64_t n=0,slow50=0; double total=0,maximum=0; double fps()const{return total>0?1000*n/total:0;} };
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
        if(phase&1u){auto& s=samples[phase/2];++s.n;s.total+=ms;s.slow50+=ms>50;s.maximum=std::max(s.maximum,ms);}
        if(elapsed<(phase&1u?20000.0:2000.0))return BenchAction::None;
        elapsed=0;++phase;
        if(phase==2)return BenchAction::Selective;
        if(phase==4)return BenchAction::Baseline;
        if(phase==6)return BenchAction::Finished;
        return BenchAction::None;
    }
};
enum class AssessmentStatus { Incomplete, Unverified, Drift, NoClearGain, Candidate, Regression };
struct BenchAssessment { double baseline=0,gain=0,drift=0; AssessmentStatus status=AssessmentStatus::Incomplete; };
inline BenchAssessment assess_benchmark(const BenchmarkRun& b,bool routeObserved,bool auditClean){
    BenchAssessment r;if(!b.complete())return r;
    const auto a=b.samples[0].fps(),v=b.samples[1].fps(),c=b.samples[2].fps();
    r.baseline=(a+c)/2;if(a<=0||v<=0||c<=0)return r;
    r.gain=100*(v/r.baseline-1);r.drift=100*std::abs(c-a)/a;
    if(!routeObserved||!auditClean)r.status=AssessmentStatus::Unverified;
    else if(r.drift>5)r.status=AssessmentStatus::Drift;
    else if(r.gain>=3)r.status=AssessmentStatus::Candidate;
    else if(r.gain<=-3)r.status=AssessmentStatus::Regression;
    else r.status=AssessmentStatus::NoClearGain;
    return r;
}
inline const char* assessment_text(AssessmentStatus s){
    switch(s){case AssessmentStatus::Candidate:return "Candidate improvement - repeat and check visuals";case AssessmentStatus::Regression:return "Observed regression - keep baseline";case AssessmentStatus::Drift:return "Inconclusive: reference drift over 5%";case AssessmentStatus::Unverified:return "Inconclusive: route or audit not verified";case AssessmentStatus::NoClearGain:return "No clear gain in this run";default:return "Incomplete";}
}
constexpr unsigned index_bin(unsigned n){return n<=64?0:n<=256?1:n<=1024?2:3;}
}
