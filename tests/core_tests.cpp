#include "osmium/api.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <thread>
#define CHECK(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (0)
int main() {
    CHECK(std::strcmp(osmium_version(), "1.0")==0);
    CHECK(osmium_abi_version()==1);
    osmium_reset_frames();
    CHECK(osmium_frame_stats().samples==0);
    CHECK(!osmium_record_frame(-1));
    CHECK(!osmium_record_frame(std::numeric_limits<double>::infinity()));
    CHECK(osmium_record_frame(10));
    CHECK(osmium_record_frame(20));
    auto s=osmium_frame_stats();
    CHECK(s.samples==2 && s.mean_ms==15 && s.p99_ms==20 && s.max_ms==20);
    osmium_reset_frames();
    std::thread a([]{for(int i=0;i<300;++i) osmium_record_frame(12);});
    std::thread b([]{for(int i=0;i<300;++i) osmium_record_frame(12);});
    a.join(); b.join();
    s=osmium_frame_stats();
    CHECK(s.samples==240 && s.mean_ms==12 && s.p99_ms==12);
    const float p[]={1,0,0,1,-1,0,0,1,0,1,0,1,0,-1,0,1,0,0,1,1,0,0,-1,1};
    const float lo[]={0,0,0}, hi[]={0.5f,0.5f,0.5f};
    const float outside_lo[]={2,0,0}, outside_hi[]={3,1,1};
    const float edge_lo[]={1,0,0}, edge_hi[]={2,1,1};
    CHECK(osmium_aabb_visible(p,lo,hi)==1);
    CHECK(osmium_aabb_visible(p,outside_lo,outside_hi)==0);
    CHECK(osmium_aabb_visible(p,edge_lo,edge_hi)==1);
    CHECK(osmium_aabb_visible(nullptr,lo,hi)==1);
    CHECK(osmium_aabb_visible(p,hi,lo)==1);
    CHECK(osmium_probe_gles()==0);
}
