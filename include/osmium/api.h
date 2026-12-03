#pragma once
#include <stdint.h>
#if defined(__GNUC__)
#define OSMIUM_API __attribute__((visibility("default")))
#else
#define OSMIUM_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct OsmiumFrameStats {
    uint32_t samples;
    double mean_ms;
    double p99_ms;
    double max_ms;
} OsmiumFrameStats;
OSMIUM_API const char* osmium_version(void);
OSMIUM_API uint32_t osmium_abi_version(void);
OSMIUM_API void osmium_reset_frames(void);
OSMIUM_API int osmium_record_frame(double ms);
OSMIUM_API OsmiumFrameStats osmium_frame_stats(void);
// Six inward-facing planes (nx, ny, nz, d), inside when n*x+d >= 0.
// Returns 1 for visible or invalid input (fail open), 0 for definitely outside.
OSMIUM_API int osmium_aabb_visible(const float* planes24, const float* min3, const float* max3);
// 1: current GLES context present; 0: none or non-Android. No hooks installed.
OSMIUM_API int osmium_probe_gles(void);
#ifdef __cplusplus
}
#endif
