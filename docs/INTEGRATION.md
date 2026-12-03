# Integration contract (proposed)

The exported C ABI in include/osmium/api.h currently exposes independent functions only. It is not a Levi loader ABI. No constructor, automatic hooks or offsets are installed.

Before adding adapters, establish exact Minecraft build identity, verified loader ABI, supported native function signatures, thread ownership, render context lifetime and shutdown order. Disable unverified capabilities. The GLES probe must be called on the render thread with its current context; it must not create a context. The profiler accepts measured frame durations, not FPS estimates. Frustum test requires valid world-space inward planes and matching AABB coordinate space; invalid input fails open.

OptLevi interoperability: negotiate an explicit API revision and capabilities; no shared ownership of GL resources without a documented lifecycle; no redundant state cache assumptions. Standalone Osmium never requires OptLevi. Actual integration is pending investigation.

Native loading must use an authorized, compatible host mechanism; no arbitrary injection or game-file redistribution is included.
