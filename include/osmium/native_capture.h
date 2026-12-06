#pragma once
#include "osmium/api.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { OSMIUM_CAPTURE_PALETTE=128, OSMIUM_CAPTURE_CELLS=4096 };
typedef struct OsmiumNativeSectionV1 {
    uint32_t struct_size;
    uint64_t world_generation,capture_ticket;
    int32_t origin[3];
    uint32_t palette_count,named_cells,solid_cells;
    // 0 = unresolved; other values are 1-based palette entries.
    uint16_t names[OSMIUM_CAPTURE_CELLS];
    uint8_t solid[OSMIUM_CAPTURE_CELLS];
    char palette[OSMIUM_CAPTURE_PALETTE][65];
} OsmiumNativeSectionV1;
// Levi adapter only. Last captured query snapshot in current camera-world
// generation. Historical data, not a live material/geometry certificate.
OSMIUM_API int osmium_renderer_native_snapshot(OsmiumNativeSectionV1*);
#ifdef __cplusplus
}
#endif
