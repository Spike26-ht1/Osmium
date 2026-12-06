#pragma once
#include "osmium/api.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// ABI 1 is a mod-owned copied-data format, not a Minecraft layout.
enum { OSMIUM_RENDERER_ABI=1, OSMIUM_VOXEL_COUNT=5832 };
enum { OSMIUM_UNKNOWN=0, OSMIUM_AIR=1, OSMIUM_OPAQUE_CUBE=2, OSMIUM_CUTOUT_CUBE=3, OSMIUM_UNSUPPORTED=4 };
enum { OSMIUM_FACE_REPEAT=1, OSMIUM_SNAPSHOT_CERTIFIED=1 };
enum { OSMIUM_MESH_OK=0, OSMIUM_MESH_FALLBACK=1 };
typedef struct OsmiumFaceV1 {uint16_t layer;uint8_t flags,reserved;uint8_t rgba[4];} OsmiumFaceV1;
// Face order -X,+X,-Y,+Y,-Z,+Z. Uniform baked tint/light.
// Provider must mark unsupported UV, AO, models, animation and liquids.
typedef struct OsmiumVoxelV1 {uint8_t kind,reserved[3];OsmiumFaceV1 face[6];} OsmiumVoxelV1;
typedef struct OsmiumSectionV1 {
    uint32_t struct_size,flags;
    uint64_t world_generation,build_generation,material_generation;
    int32_t dimension,origin[3];
    uint32_t texture_layers;
    // x fastest, 18^3 including halo, interior [1,16].
    const OsmiumVoxelV1* voxels;
} OsmiumSectionV1;
typedef struct OsmiumVertexV1 {uint8_t x,y,z,u,v,face;uint16_t layer;uint8_t rgba[4];} OsmiumVertexV1;
typedef struct OsmiumMeshViewV1 {
    uint32_t struct_size,status;
    uint64_t world_generation,build_generation,material_generation;
    int32_t dimension,origin[3];
    uint32_t vertices,indices,opaque_indices,cutout_indices,visible_faces,hidden_faces,quads,halo_complete;
    const OsmiumVertexV1* vertex_data;const uint32_t* index_data;
} OsmiumMeshViewV1;
typedef struct OsmiumRendererStatsV1 {
    uint32_t struct_size,pending,ready,building,slots;
    uint64_t submitted,completed,obsolete,rejected,cpu_bytes;
} OsmiumRendererStatsV1;
typedef struct OsmiumRendererV1 OsmiumRendererV1;
typedef struct OsmiumMeshV1 OsmiumMeshV1;
OSMIUM_API uint32_t osmium_renderer_abi(void);
OSMIUM_API OsmiumRendererV1* osmium_renderer_create(uint32_t workers);
OSMIUM_API void osmium_renderer_destroy(OsmiumRendererV1*);
OSMIUM_API int osmium_renderer_begin_world(OsmiumRendererV1*,uint64_t generation);
// Data copied synchronously. Globally increasing build_generation in world.
// Smaller priority is earlier; 16 live keys, 1 or 2 workers.
OSMIUM_API int osmium_renderer_submit(OsmiumRendererV1*,const OsmiumSectionV1*,uint32_t priority);
OSMIUM_API int osmium_renderer_invalidate(OsmiumRendererV1*,uint64_t world,uint64_t generation,int32_t dimension,const int32_t origin[3]);
// Returned handle belongs to caller; check its generation before use.
OSMIUM_API OsmiumMeshV1* osmium_renderer_take(OsmiumRendererV1*);
OSMIUM_API int osmium_renderer_mesh_view(const OsmiumMeshV1*,OsmiumMeshViewV1*);
OSMIUM_API void osmium_renderer_mesh_release(OsmiumMeshV1*);
OSMIUM_API int osmium_renderer_stats(OsmiumRendererV1*,OsmiumRendererStatsV1*);
OSMIUM_API int osmium_renderer_replacement_ready(void);
#ifdef __cplusplus
}
#endif
