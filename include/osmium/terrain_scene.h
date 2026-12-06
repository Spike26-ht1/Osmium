#pragma once
#include "osmium/api.h"
#include "osmium/native_render.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { OSMIUM_TERRAIN_OPAQUE=0, OSMIUM_TERRAIN_CUTOUT=1, OSMIUM_TERRAIN_TRANSLUCENT=2 };
enum { OSMIUM_TERRAIN_SCENE_ABI=1 };
typedef struct OsmiumTerrainVertexV1 {float position[3],uv[2],light_uv[2];uint8_t color[4];} OsmiumTerrainVertexV1;
typedef struct OsmiumTerrainMaterialV1 {
    uint32_t struct_size,id,pass,atlas_width,atlas_height,light_width,light_height;
    uint64_t epoch;
    float alpha_cutoff;
    uint32_t two_sided,linear_filter;
    const uint8_t* atlas_rgba;
    size_t atlas_bytes;
    const uint8_t* light_rgba;
    size_t light_bytes;
} OsmiumTerrainMaterialV1;
// Exact local indexed geometry from an independent builder or a verified
// provider. One section may have multiple parts. Publication is atomic.
typedef struct OsmiumTerrainPartV1 {
    uint32_t material,vertex_count,index_count;
    const OsmiumTerrainVertexV1* vertices;
    const uint32_t* indices;
} OsmiumTerrainPartV1;
typedef struct OsmiumTerrainPublicationV1 {
    uint32_t struct_size,part_count;
    uint64_t world,generation,material_epoch;
    int32_t dimension,origin[3];
    const OsmiumTerrainPartV1* parts;
} OsmiumTerrainPublicationV1;
typedef struct OsmiumTerrainCameraV1 {
    uint32_t struct_size,special;
    uint64_t world,material_epoch;
    int32_t dimension,relative_origin[3];
    float vp[16],eye[3],forward[3],distance; // eye relative to origin
} OsmiumTerrainCameraV1;
typedef struct OsmiumTerrainSceneV1 OsmiumTerrainSceneV1;
typedef struct OsmiumTerrainFrameV1 OsmiumTerrainFrameV1;
typedef struct OsmiumTerrainDrawViewV1 {
    uint32_t struct_size,pass,material,vertex_count,index_count;
    int32_t origin[3];
    const OsmiumTerrainVertexV1* vertices;
    const uint32_t* indices;
    // For translucent commands, index_count=3 and indices point to one triangle.
} OsmiumTerrainDrawViewV1;
OSMIUM_API OsmiumTerrainSceneV1* osmium_terrain_scene_create(size_t cpu_limit,uint32_t section_limit);
OSMIUM_API void osmium_terrain_scene_destroy(OsmiumTerrainSceneV1*);
OSMIUM_API int osmium_terrain_scene_reset(OsmiumTerrainSceneV1*,uint64_t world,uint64_t material_epoch);
OSMIUM_API int osmium_terrain_scene_material(OsmiumTerrainSceneV1*,const OsmiumTerrainMaterialV1*);
OSMIUM_API int osmium_terrain_scene_publish(OsmiumTerrainSceneV1*,const OsmiumTerrainPublicationV1*);
OSMIUM_API int osmium_terrain_scene_invalidate(OsmiumTerrainSceneV1*,uint64_t world,uint64_t generation,int32_t dimension,const int32_t origin[3]);
// Historical immutable frame. Producer must coordinate live changes and
// GPU submission. This ABI grants no native draw ownership.
OSMIUM_API OsmiumTerrainFrameV1* osmium_terrain_scene_frame(OsmiumTerrainSceneV1*,const OsmiumTerrainCameraV1*);
OSMIUM_API int osmium_terrain_frame_camera(const OsmiumTerrainFrameV1*,OsmiumTerrainCameraV1*,uint64_t* owner,uint64_t* revision);
OSMIUM_API uint32_t osmium_terrain_frame_count(const OsmiumTerrainFrameV1*);
OSMIUM_API int osmium_terrain_frame_draw(const OsmiumTerrainFrameV1*,uint32_t,OsmiumTerrainDrawViewV1*);
OSMIUM_API int osmium_terrain_frame_material(const OsmiumTerrainFrameV1*,uint32_t id,OsmiumTerrainMaterialV1*);
OSMIUM_API int osmium_terrain_frame_current(OsmiumTerrainSceneV1*,const OsmiumTerrainFrameV1*);
OSMIUM_API void osmium_terrain_frame_release(OsmiumTerrainFrameV1*);
// Converts exact copied native vertices, with no material/shape inference.
// Caller supplies certified material and publication identity separately.
OSMIUM_API int osmium_terrain_import_vertices(const OsmiumNativeDrawMeshViewV1*,OsmiumTerrainVertexV1*,uint32_t capacity);
// Complete section manifest from a verified native publication owner.
// The caller, not a sampled draw or this helper, establishes completeness
// and current chunk identity. A single observed draw is NOT such proof.
typedef struct OsmiumTerrainNativePartV1 {
    uint32_t material;
    const OsmiumNativeDrawMeshViewV1* draw;
} OsmiumTerrainNativePartV1;
typedef struct OsmiumTerrainNativePublicationV1 {
    uint32_t struct_size,part_count;
    uint64_t world,generation,material_epoch;
    int32_t dimension,origin[3];
    const OsmiumTerrainNativePartV1* parts;
} OsmiumTerrainNativePublicationV1;
OSMIUM_API int osmium_terrain_scene_publish_native(OsmiumTerrainSceneV1*,const OsmiumTerrainNativePublicationV1*);
// Register the copied image pair only after the caller certifies simple
// atlas*color*lightmap material semantics. Pass/cutoff/sidedness are explicit,
// not guessed from blend flags. Native mipmaps/animation not supported here.
OSMIUM_API int osmium_terrain_import_material(OsmiumTerrainSceneV1*,const OsmiumNativeDrawMeshViewV1*,const OsmiumNativeTextureViewV1* atlas,const OsmiumNativeTextureViewV1* light,uint64_t material_epoch,uint32_t material_id,uint32_t pass,float cutoff,uint32_t two_sided);
// Owned offscreen EGL target; native game ownership not granted.
// Creator thread only. No other current context allowed.
typedef struct OsmiumTerrainGpuV1 OsmiumTerrainGpuV1;
typedef struct OsmiumTerrainGpuConfigV1 {uint32_t struct_size,width,height,borrow_display;size_t texture_limit;} OsmiumTerrainGpuConfigV1;
typedef struct OsmiumTerrainGpuStatsV1 {
    uint32_t struct_size,draws,vertices,indices,opaque_draws,cutout_draws,translucent_draws;
    uint64_t upload_bytes,buffer_bytes,texture_bytes;
} OsmiumTerrainGpuStatsV1;
OSMIUM_API OsmiumTerrainGpuV1* osmium_terrain_gpu_create(const OsmiumTerrainGpuConfigV1*);
OSMIUM_API int osmium_terrain_gpu_render(OsmiumTerrainGpuV1*,OsmiumTerrainSceneV1*,const OsmiumTerrainFrameV1*,OsmiumTerrainGpuStatsV1*,uint8_t* rgba,size_t rgba_bytes);
OSMIUM_API int osmium_terrain_gpu_destroy(OsmiumTerrainGpuV1*);
#ifdef __cplusplus
}
#endif
