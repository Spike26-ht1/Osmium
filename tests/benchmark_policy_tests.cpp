#include "benchmark_policy.h"
#include <iostream>
using namespace osmium::live;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    BenchmarkRun b;b.start();CHECK(b.advance(1001)==BenchAction::None&&b.elapsed==0);
    unsigned sel=0,base=0,done=0;
    for(int i=0;i<660;++i){auto a=b.advance(100);sel+=a==BenchAction::Selective;base+=a==BenchAction::Baseline;done+=a==BenchAction::Finished;}
    CHECK(b.complete()&&sel==1&&base==1&&done==1);
    for(auto x:b.samples)CHECK(x.n==200&&x.total==20000);
    CHECK(assess_benchmark(b,true,true).status==AssessmentStatus::NoClearGain);
    b.samples[1].n=220;CHECK(assess_benchmark(b,true,true).status==AssessmentStatus::Candidate);
    CHECK(assess_benchmark(b,false,true).status==AssessmentStatus::Unverified);
    b.samples[2].n=220;CHECK(assess_benchmark(b,true,true).status==AssessmentStatus::Drift);
    b.samples[2].n=200;b.samples[1].n=180;CHECK(assess_benchmark(b,true,true).status==AssessmentStatus::Regression);
    b.start();b.cancel();CHECK(b.advance(100)==BenchAction::None&&!b.complete());
    CHECK(index_bin(64)==0&&index_bin(65)==1&&index_bin(257)==2&&index_bin(1025)==3);
}
