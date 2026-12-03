#include "osmium/api.h"
#include <cmath>
int osmium_aabb_visible(const float* p, const float* lo, const float* hi) {
    if (!p || !lo || !hi) return 1;
    for (int i=0; i<3; ++i)
        if (!std::isfinite(lo[i]) || !std::isfinite(hi[i]) || lo[i]>hi[i]) return 1;
    for (int i=0; i<24; ++i)
        if (!std::isfinite(p[i])) return 1;
    for (int i=0; i<6; ++i)
        if (p[4*i]==0 && p[4*i+1]==0 && p[4*i+2]==0) return 1;
    for (int i=0; i<6; ++i) {
        const float* q=p+4*i;
        double distance=q[3], magnitude=std::abs(double(q[3]));
        for (int j=0; j<3; ++j) {
            const double term=double(q[j])*(q[j]>=0 ? hi[j] : lo[j]);
            distance+=term;
            magnitude+=std::abs(term);
        }
        if (distance < -1e-6 * magnitude) return 0;
    }
    return 1;
}
