# BBE: BedrockTools integration map

## Scope

Implement a Chest-first hybrid Block Entity renderer for Minecraft Bedrock 26.71 on Android. Static Chest geometry may be moved into the native terrain/chunk mesh only after the complete geometry and material contract is proven. Animated, unsupported, stale, or unverified cases must remain on the native Block Entity renderer.

This document is an implementation map, not a claim that terrain insertion is already working.

## What BedrockTools 1.5.18 gives us

The supplied `BedrockTools-1.5.18.zip` contains a useful native-mod reference implementation:

- `src/core/TerrainBuild.cpp` resolves and hooks `RenderChunkGeometryBuild`.
- During the original chunk build it exposes a thread-local `Build{builder, geometry}` through `terrain::current()`.
- `requestRebuild()` schedules invalidation and `flushRebuild()` calls `RenderChunkCoordinatorSetAllDirty` for the active renderer's chunk coordinators.
- `include/bedrocktools/sdk/render/ChunkMesh.hpp` exposes `RenderChunkBuilder::tessellator()`, `RenderChunkBuilder::region()`, `RenderChunkGeometry::position()`, and `MeshData` accessors for positions, colors, and texture UVs.
- The SDK contains signature definitions for `TessellatorBegin`, `TessellatorColor`, `TessellatorVertex`, and immediate mesh rendering. BedrockTools modules use these for custom UI/world overlays.

Important boundary: this is a chunk-build scope and invalidation reference, not a complete BBE adapter. The exposed `MeshData` wrapper does not define a complete index-buffer, material, sampler, render-pass, lighting, or ownership contract. Immediate overlay rendering is not equivalent to inserting geometry into a terrain mesh.

## Existing Osmium pieces

The current `development/26.71` branch already has separate observations for:

1. Block Entity callbacks and native render forwarding (Chest and Shulker paths).
2. Block geometry ingress payloads. The ingress helper currently observed is a transform/matrix path; its payload is not yet proven to be vertex/index/material geometry.
3. Instance writer calls and descriptor buffers. This is not terrain geometry and writer dedup is not a substitute for BBE.
4. An abandoned terrain tessellator UV/vertex capture prototype exists, but it is currently dead code: `install_terrain_writer()` is marked `[[maybe_unused]]` and is never called by `install_culler()`, and its `CaptureScope` has no construction site. It must not be counted as an active capture path.
5. FrameBuilder chunk-geometry insertion observation. Its payload remains opaque and the observer is non-mutating.

These scopes must remain separate until an explicit correlation proves they describe the same Chest geometry.

## Target architecture

```text
Native Chest render callback
  -> scoped Chest identity / world epoch / animation state
  -> observe Tessellator begin, color, UV and vertex emissions
  -> copy bounded value snapshots (no retained native pointers)
  -> identify complete topology, material, texture, light and render pass
  -> cache immutable Chest mesh data by verified block state
  -> native RenderChunkGeometryBuild scope (BedrockTools TerrainBuild pattern)
  -> append through a verified native chunk-mesh adapter
  -> publish rebuilt chunk mesh
  -> only then suppress the separate static Chest submission
```

Animated or invalidated Chests return to the native renderer. No native Chest submission is suppressed before a replacement mesh is proven visible and correct.

## Implementation sequence

### P0 — Correlate Tessellator output

Add a bounded, observation-only capture scoped to the exact Chest callback. Reuse the existing proven 26.71 tessellator hook infrastructure where possible. Capture numeric values only: positions, UVs, colors, begin mode, and exact return-PC/callsite identity. Keep the original native functions untouched.

Acceptance:
- Chest callbacks produce correlated tessellator events.
- Non-Chest and non-world calls are excluded.
- No pointer is retained beyond the callback.
- Native rendering remains unchanged.

### P1 — Recover the complete mesh contract

Determine topology/index source, vertex layout, texture/material identity, render pass, lighting/AO, buffer ownership and lifetime. Do not infer these from positions/UV/colors alone.

Acceptance:
- A captured Chest mesh can be reconstructed without guessing.
- Material and pass identity are exact.
- Unsupported or incomplete captures reject cleanly.

### P2 — Build the native chunk adapter

Use the BedrockTools `TerrainBuild` pattern to obtain the active `RenderChunkBuilder` and `RenderChunkGeometry` during native chunk builds. Implement a separate adapter only after P1 is complete. Do not call immediate overlay rendering as a replacement for terrain insertion.

Acceptance:
- One closed vanilla Chest is inserted into the correct chunk mesh.
- Texture, lighting, AO, transparency and culling match native output.
- No duplicate or missing Chest appears during rebuilds.

### P3 — Hybrid state and invalidation

Cache static geometry using value-owned data and verified state keys. Request native chunk rebuilds when a Chest opens, closes, changes state, is removed, or its chunk/world changes. Animated and unsupported states use native rendering.

Acceptance:
- No stale mesh after state or chunk changes.
- No double rendering or visible gap during transitions.
- All uncertain cases use native fallback.

### P4 — Measure the real outcome

Measure actual native draw submissions and frame time. Writer-call deduplication, CPU bytes avoided, or observer counts are not draw-call reduction.

Acceptance:
- Repeatable reduction in relevant native draw submissions.
- No regression in frame pacing or visual correctness.
- Device validation is recorded separately from CI build success.

## Version and proof constraints

- Target: Minecraft Bedrock 26.71, ARM64.
- Supplied binary Build ID: `fe42af0577971740c92ff18cd32978ef4287d824`.
- BedrockTools 1.5.18 is a reference SDK, not automatic proof that every signature or offset matches 26.71.
- Every signature, ABI, offset, callsite and object lifetime used by the adapter must be checked against the exact target binary.
- Never pass BlockSource, BlockEntity, RenderChunkBuilder, Tessellator, renderer, or other native pointers to worker threads without proven lifetime/thread-safety.
- Keep the native path as fallback until replacement geometry is fully validated.

## Workstream rule

Do not spend another implementation cycle on instance-writer dedup unless it is independently justified by measured CPU cost. The BBE critical path is geometry capture -> complete material/topology contract -> chunk insertion -> invalidation -> hybrid transition -> draw-call/frame-time measurement.
