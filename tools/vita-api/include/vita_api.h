#ifndef VITA_API_H
#define VITA_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t valid; uint32_t reserved; uint64_t rss_kib; uint64_t virtual_kib; uint64_t threads; } VitaMemorySnapshot;
enum { VITA_RSS_VALID=1, VITA_VIRTUAL_VALID=2, VITA_THREADS_VALID=4 };
uint32_t vita_api_version(void);
VitaMemorySnapshot vita_memory_snapshot(void);
#ifdef __cplusplus
}
#endif
#endif
