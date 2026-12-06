#pragma once
#include "osmium/api.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { OSMIUM_NATIVE_RENDER_ABI=1, OSMIUM_NATIVE_RENDER_MAX_DRAWS=16 };
enum { OSMIUM_DRAW_MATERIAL=1, OSMIUM_DRAW_VP=2, OSMIUM_DRAW_MODEL=4, OSMIUM_DRAW_GRID=8, OSMIUM_DRAW_CAMERA_MATCH=16, OSMIUM_DRAW_TEXTURE_BINDINGS=32 };
typedef struct OsmiumNativeAttributeV1 {
    int32_t location,components,type,normalized,stride,integer,divisor;
    uint32_t buffer;
    uint64_t offset;
} OsmiumNativeAttributeV1;
typedef struct OsmiumNativeDrawV1 {
    uint32_t flags,route,program,framebuffer,vao,index_buffer,index_type,index_count,instances;
    uint64_t index_offset;
    uint32_t atlas,lightmap,blend,depth_test,depth_write,cull;
    int32_t atlas_unit,lightmap_unit,viewport[4],section_origin[3];
    float model[16],view_projection[16],view[16],projection[16],eye[3];
    OsmiumNativeAttributeV1 attributes[4]; // position, color, UV0, UV1
} OsmiumNativeDrawV1;
typedef struct OsmiumNativeRenderFrameV1 {
    uint32_t struct_size,abi,count,camera_confirmed;
    uint64_t serial,world_generation;
    float eye[3],view_projection[16];
    OsmiumNativeDrawV1 draws[OSMIUM_NATIVE_RENDER_MAX_DRAWS];
} OsmiumNativeRenderFrameV1;
// Bounded prefix of actual indexed triangles, expanded in draw order.
// Raw native vertex inputs and decoded packed RenderChunk UV/light levels.
// Not complete terrain, not a certified material or replacement.
enum { OSMIUM_NATIVE_SAMPLE_VERTICES=192 };
typedef struct OsmiumNativeVertexSampleV1 {
    uint32_t source_index;
    float position[3],color[4],atlas_uv[2],light_uv[2];
    uint16_t packed_uv[2],packed_light[2];
} OsmiumNativeVertexSampleV1;
typedef struct OsmiumNativeMeshSampleV1 {
    uint32_t struct_size,abi,count;
    uint64_t serial,world_generation;
    OsmiumNativeDrawV1 draw;
    OsmiumNativeVertexSampleV1 vertices[OSMIUM_NATIVE_SAMPLE_VERTICES];
} OsmiumNativeMeshSampleV1;
OSMIUM_API int osmium_renderer_native_mesh_sample(OsmiumNativeMeshSampleV1*);
typedef struct OsmiumNativeDrawMeshV1 OsmiumNativeDrawMeshV1;
typedef struct OsmiumNativeDrawMeshViewV1 {
    uint32_t struct_size,vertex_count,index_count;
    uint64_t serial,world_generation;
    OsmiumNativeDrawV1 draw;
    const OsmiumNativeVertexSampleV1* vertices;
    const uint32_t* indices;
} OsmiumNativeDrawMeshViewV1;
// Copies a complete observed draw, not a complete chunk. Historical
// snapshot only, independent of subsequent GL object deletion/reuse.
OSMIUM_API OsmiumNativeDrawMeshV1* osmium_renderer_native_draw_mesh(void);
OSMIUM_API int osmium_renderer_native_draw_mesh_view(const OsmiumNativeDrawMeshV1*,OsmiumNativeDrawMeshViewV1*);
OSMIUM_API void osmium_renderer_native_draw_mesh_release(OsmiumNativeDrawMeshV1*);
typedef struct OsmiumNativeTextureViewV1 {
    uint32_t struct_size,source,width,height,internal_format;
    int32_t min_filter,mag_filter,wrap_s,wrap_t;
    uint64_t serial,world_generation;
    const uint8_t* rgba;
    uint64_t bytes;
} OsmiumNativeTextureViewV1;
// 0 atlas, 1 lightmap. Level-zero RGBA8 copies associated with the same
// observed draw. No GL object lifetime or material-equivalence guarantee.
// Data lives until the owning draw handle is released.
OSMIUM_API int osmium_renderer_native_draw_texture(const OsmiumNativeDrawMeshV1*,uint32_t role,OsmiumNativeTextureViewV1*);
// Historical copies, not live GL resource ownership. IDs are context-local
// and may be reused; never bind or delete them from another context.
// Available in the supported Levi adapter.
OSMIUM_API int osmium_renderer_native_frame(OsmiumNativeRenderFrameV1*);
// Produce the independent renderer's relative view-projection transform
// from a verified camera-relative frame. No native pointers or GL calls.
// Available in core; caller must independently establish current frame identity.
OSMIUM_API int osmium_renderer_relative_matrix(const OsmiumNativeRenderFrameV1*,const int32_t origin[3],float out[16]);
#ifdef __cplusplus
}
#endif
