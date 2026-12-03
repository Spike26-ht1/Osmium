#pragma once
#include "osmium/api.h"
#ifdef __cplusplus
extern "C" {
#endif
// Runs isolated synthetic geometry, scratch and job tests. Frame recorder is
// deliberately not touched: it is global and may already be in use.
enum OsmiumSelfTest {
    OSMIUM_TEST_VISIBILITY=1u, OSMIUM_TEST_SCRATCH=2u,
    OSMIUM_TEST_PRIORITY=4u, OSMIUM_TEST_FALLBACK=8u,
    OSMIUM_TEST_ALL=15u
};
OSMIUM_API uint32_t osmium_selftest(void);
#ifdef __cplusplus
}
#endif
