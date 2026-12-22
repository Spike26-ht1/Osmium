#pragma once
#include <string_view>
namespace osmium {
inline constexpr bool diagnostic_field(std::string_view k) noexcept {
 return k.starts_with("hud_")||k.starts_with("cave_")||k.starts_with("chunk_")||k.starts_with("mesh_")||k.starts_with("leaves_")||k.starts_with("solid_leaf_")||k.starts_with("ground_leaf_")||k.starts_with("log_leaf_")||k.starts_with("occlusion_")||k.starts_with("block_")||k.starts_with("shadow_")||k.starts_with("entity_")||k.starts_with("world_camera_")||k.starts_with("world_render_camera_")||k.starts_with("actor_render_")||k.starts_with("beacon_")||k.starts_with("culler_")||k.starts_with("surface_")||
 k.starts_with("live_resize_")||k=="live_surface_bindings"||k=="live_surface_hooks"||
 k=="native_scale_request"||k=="native_scale_effective"||k=="native_build_id"||k=="native_probe_state"||k=="native_probe_attempts"||k=="culler_build_match"||
 k=="native_hook_attempts"||k=="native_hook_successes"||k=="culler_hook_mask"||k=="culler_proof"||
 k=="beacon_hooks"||k=="surface_geometry_hook"||
 k=="surface_geometry_verified"||k=="surface_actual_width"||k=="surface_actual_height"||k=="surface_raster_hooks";
}
}
