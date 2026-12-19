#ifndef VITA_API_H
#define VITA_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t valid; uint32_t reserved; uint64_t rss_kib; uint64_t virtual_kib; uint64_t threads; } VitaMemorySnapshot;
enum { VITA_RSS_VALID=1, VITA_VIRTUAL_VALID=2, VITA_THREADS_VALID=4 };
/* ABI 1; capability fields are observations, not verified hook targets. */
typedef struct { uint32_t state; uint32_t reserved; char build_id[129]; } VitaGameIdentity;
enum { VITA_GAME_UNAVAILABLE=0, VITA_GAME_OBSERVED=1, VITA_GAME_KNOWN_BUILD=2 };
uint32_t vita_api_version(void);
#ifdef __ANDROID__
/* Available from the Android runtime bridge. Returns a thread-safe copy. */
VitaGameIdentity vita_game_identity(void);
/* Fixed IDs, no pointers: 0 swap, 1 context, 2 viewport, 3 scissor, 4 texture.
   state: 0 not audited, 1 unavailable, 2 observed. Never authorizes hooks. */
typedef struct { uint32_t state; uint32_t reserved; char owner[128]; } VitaSymbolObservation;
VitaSymbolObservation vita_symbol_observation(uint32_t id);
/* Submit cumulative counters at low frequency. 1=queued, 0=inactive, invalid or full.
   Source 1 is Osmium. Other producers should allocate distinct nonzero IDs. */
/* v2 adds observed screen bits since the prior sample (1 HUD, 2 pause, 4 mod UI,
   8 other/unknown), effective cap and requested scale. -1 means unavailable. */
uint32_t vita_submit_graphics_v2(uint32_t source,uint64_t swaps,uint64_t failures,uint32_t mask,uint32_t screens,int32_t cap,int32_t scale);
uint32_t vita_submit_graphics_v1(uint32_t source, uint64_t swaps, uint64_t failures, uint32_t hook_mask);
#endif
VitaMemorySnapshot vita_memory_snapshot(void);
#ifdef __cplusplus
}
#endif
#endif
