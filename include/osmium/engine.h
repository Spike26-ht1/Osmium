#pragma once
#include "osmium/api.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum OsmiumFeature {
    OSMIUM_VISIBILITY=1u, OSMIUM_SCRATCH=2u, OSMIUM_PRIORITY=4u,
    OSMIUM_FRAME_PROFILE=8u, OSMIUM_ALL=15u
};
typedef struct OsmiumOptions { uint32_t features; uint32_t scratch_limit_bytes; } OsmiumOptions;
typedef struct OsmiumDiagnostics {
    uint64_t boxes_tested, boxes_hidden, scratch_reuses, scratch_allocations, priority_batches;
    uint32_t requested_features, effective_features, scratch_limit_bytes;
} OsmiumDiagnostics;
typedef struct OsmiumBox { float min[3], max[3]; } OsmiumBox;
typedef struct OsmiumJob { uint64_t id; uint32_t urgency; float distance_squared; } OsmiumJob;
typedef struct OsmiumEngine OsmiumEngine;
// Each engine is caller-owned. Calls on one engine must be serialized.
// No automatic hooks or game changes are made by creating an engine.
OSMIUM_API OsmiumEngine* osmium_engine_create(void);
OSMIUM_API void osmium_engine_destroy(OsmiumEngine*);
OSMIUM_API OsmiumOptions osmium_default_options(void);
// memory_class_mb is a caller-provided budget hint, not total free RAM.
OSMIUM_API OsmiumOptions osmium_auto_options(uint32_t memory_class_mb);
OSMIUM_API int osmium_engine_configure(OsmiumEngine*, OsmiumOptions);
// Host declares validated capabilities. Zero by default; unknown flags ignored.
OSMIUM_API void osmium_engine_capabilities(OsmiumEngine*, uint32_t supported);
OSMIUM_API OsmiumDiagnostics osmium_engine_diagnostics(const OsmiumEngine*);
OSMIUM_API int osmium_engine_visibility(OsmiumEngine*, const float* planes24, const OsmiumBox*, size_t count, uint8_t* visible);
// Scratch is transient and only for host-owned CPU staging data, not GPU objects.
// Pointer valid until next successful acquire, configure, or destroy. Not zeroed on reuse.
OSMIUM_API void* osmium_engine_scratch(OsmiumEngine*, size_t bytes);
// Stable urgency-first, then near-first; no reordering if disabled or invalid input.
OSMIUM_API int osmium_engine_order_jobs(OsmiumEngine*, OsmiumJob*, size_t count);
OSMIUM_API int osmium_engine_record_frame(OsmiumEngine*, double ms);
#ifdef __cplusplus
}
#endif
