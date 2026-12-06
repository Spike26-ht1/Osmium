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
