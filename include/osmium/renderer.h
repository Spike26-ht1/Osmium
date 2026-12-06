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
// Optional detailed attributes, in corner order (0,0),(1,0),(1,1),(0,1).
// Final baked RGBA per corner; UV rotation low 2 bits, mirror U bit 2.
// Diagonal 0: 0-2, 1: 1-3. Reserved bytes zero.
typedef struct OsmiumFaceDetailV1 {uint8_t rgba[4][4];uint8_t uv_transform,diagonal,reserved[2];} OsmiumFaceDetailV1;
typedef struct OsmiumSectionDetailedV1 {
    uint32_t struct_size;
    OsmiumSectionV1 section;
    const OsmiumFaceDetailV1* details; // 4096*6 interior faces, x fastest
} OsmiumSectionDetailedV1;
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
OSMIUM_API int osmium_renderer_submit_detailed(OsmiumRendererV1*,const OsmiumSectionDetailedV1*,uint32_t priority);
// Provider calls after block edits; invalidates all 27 halo-dependent keys.
OSMIUM_API int osmium_renderer_invalidate_neighborhood(OsmiumRendererV1*,uint64_t world,uint64_t generation,int32_t dimension,const int32_t origin[3]);
OSMIUM_API int osmium_renderer_invalidate(OsmiumRendererV1*,uint64_t world,uint64_t generation,int32_t dimension,const int32_t origin[3]);
// Returned handle belongs to caller; check its generation before use.
OSMIUM_API OsmiumMeshV1* osmium_renderer_take(OsmiumRendererV1*);
OSMIUM_API int osmium_renderer_mesh_view(const OsmiumMeshV1*,OsmiumMeshViewV1*);
OSMIUM_API void osmium_renderer_mesh_release(OsmiumMeshV1*);
OSMIUM_API int osmium_renderer_mesh_current(OsmiumRendererV1*,const OsmiumMeshV1*);
OSMIUM_API uint64_t osmium_renderer_instance_id(const OsmiumRendererV1*);
OSMIUM_API int osmium_renderer_stats(OsmiumRendererV1*,OsmiumRendererStatsV1*);
// Changes the concurrency of OWN worker pool only; never delays Minecraft's
// native chunk workers. Lowering limit lets already running jobs finish.
typedef struct OsmiumQueueStatsV1 {uint32_t struct_size,workers,active_limit;uint64_t packed_submissions,raw_submissions,queued_bytes,queued_raw_equivalent;} OsmiumQueueStatsV1;
OSMIUM_API int osmium_renderer_set_worker_limit(OsmiumRendererV1*,uint32_t limit);
OSMIUM_API int osmium_renderer_reprioritize(OsmiumRendererV1*,uint64_t world,int32_t dimension,const int32_t origin[3],uint32_t priority);
OSMIUM_API int osmium_renderer_queue_stats(OsmiumRendererV1*,OsmiumQueueStatsV1*);
OSMIUM_API int osmium_renderer_replacement_ready(void);

// Optional GLES3 backend (Android, or host with OSMIUM_HOST_GLES_TEST).
// Exclusive OFFSCREEN context: never use the game's current EGL context.
// All calls on creator thread. borrow_display=1 only uses an already
// initialized display and never terminates it; 0 is for standalone process.
typedef struct OsmiumGlesV1 OsmiumGlesV1;
typedef struct OsmiumGlesConfigV1 {
    uint32_t struct_size,width,height,texture_width,texture_height,texture_layers,borrow_display;
    uint64_t material_generation;
    const uint8_t* texture_rgba;size_t texture_bytes;
} OsmiumGlesConfigV1;
typedef struct OsmiumGlesFrameV1 {
    uint32_t struct_size,mesh_count,special_camera;
    uint64_t world_generation;
    int32_t dimension,relative_origin[3];
    float view_projection[16]; // column-major, relative to relative_origin
    float camera_relative[3],distance;
    OsmiumRendererV1* source;
    const OsmiumMeshV1* const* meshes;
} OsmiumGlesFrameV1;
typedef struct OsmiumGlesStatsV1 {
    uint32_t struct_size,sections,culled,vertices,indices,draws,opaque_indices,cutout_indices;
    uint64_t reserved_buffer_bytes,upload_bytes,texture_bytes,cpu_submit_us;
} OsmiumGlesStatsV1;
// Immutable texture array copied to GPU at creation. Max 16MiB texture data,
// 4MiB vertex/index uploads per frame; 3 fence-protected frame slots.
OSMIUM_API OsmiumGlesV1* osmium_renderer_gles_create(const OsmiumGlesConfigV1*);
// 1 drawn, 0 busy/fallback/incompatible, -1 GL/context failure.
// Optional RGBA readback is diagnostic, synchronous, and not for gameplay.
// Caller coordinates source changes with frames; no atomic game ownership.
OSMIUM_API int osmium_renderer_gles_draw(OsmiumGlesV1*,const OsmiumGlesFrameV1*,OsmiumGlesStatsV1*,uint8_t* rgba,size_t rgba_bytes);
OSMIUM_API int osmium_renderer_gles_destroy(OsmiumGlesV1*);
#ifdef __cplusplus
}
#endif
