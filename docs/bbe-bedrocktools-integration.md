# BBE: proven Bedrock implementation reference and Osmium port

## Decision

Use [Better-Bedrock-Block-Entities](https://github.com/ashtonckj/Better-Bedrock-Block-Entities) as the primary implementation reference. Its source demonstrates a working design for baking static Block Entities into Bedrock terrain meshes. This replaces the previous proposed P0 of capturing native Chest Tessellator output.

The reference project is MIT-licensed and targets Bedrock 1.26.60, Windows x64, and the LeviLamina client. Osmium targets Bedrock 26.71, Android ARM64, and LeviLauncher/Preloader. The architecture is reusable; its signatures, layouts, renderer assumptions, and source code are not drop-in compatible. Preserve MIT attribution/license obligations if code is adapted; prefer a clean Osmium implementation based on the documented algorithm.

## Critical discovery: it does not capture native Block Entity geometry

The reference does not intercept a Chest render and record its emitted vertices. It procedurally describes the model as cuboids, then asks Bedrock's own block tessellator to tessellate those cuboids while a chunk mesh is being built.

Relevant source:
- `src/core/Model.cpp`, `src/core/Model.h`: procedural cuboid models and face/UV mapping. A vanilla single chest is represented by three cuboids (base, lid, latch); a double chest is a two-block model.
- `src/render/Emitter.cpp`, `src/render/Emitter.h`: `emitPart()` and `ShapeScope`. The code temporarily sets the BlockTessellator's current shape bounds/block/position, invokes native `tessellateBlockInWorld()`, then remaps UVs to the terrain atlas. Native tessellation supplies positions, light, AO and vertex format.
- `src/render/Renderer.cpp`: `BuildChunkHook`, `TessellateHook`, `PromoteMeshHook`, Block Actor render hooks, and queue filtering.
- `src/core/BakeRegistry.cpp`, `src/core/BakeRegistry.h`: static/animated state, mesh build tracking, on-screen confirmation, rebuild scheduling, retries and fallback.
- `src/render/Subject.cpp`: reads Block Entity state, model variants, pairing and the game's texture identity.
- `resource_packs/BetterBedrockBlockEntities/textures/terrain_texture.json`: registers the vanilla entity textures into the terrain atlas.

This is the key simplification: we do not need to discover how to copy the native Chest's finished vertex/index/material payload if we can accurately model the Chest and use the game's native block tessellator to generate its terrain-compatible vertex data.

## Reference pipeline

```text
Block Entity state -> procedural Shape/Part (value-owned model data)
                          |
RenderChunkBuilder::build |  thread-local meshing scope
                          v
BlockTessellator::tessellateInWorld(block, position)
                          |
             find registered Part at position
                          |
          ShapeScope sets current shape AABB
                          |
          native tessellateBlockInWorld()
                          |
      native positions + light + AO + vertex layout
                          |
        map generated quad back to model cuboid
                          |
     replace UV with terrain-atlas texture rectangle
                          |
     optional tint / PBR handle / moved normals
                          |
          record Part in this chunk geometry
                          |
RenderChunkInstanced::promoteSortedGeometry()
                          |
            confirm replacement mesh is shown
                          |
      suppress vanilla Block Entity render queue
```

Animated or unsupported Block Entities stay on the native rendering path. The vanilla renderer is not suppressed until the replacement chunk mesh is known to be on screen.

## What BedrockTools contributes

The supplied BedrockTools 1.5.18 SDK provides a compatible architectural starting point for Osmium:
- `TerrainBuild.cpp` hooks `RenderChunkGeometryBuild` and exposes a thread-local `RenderChunkBuilder*` + `RenderChunkGeometry*` scope.
- `requestRebuild()` / `flushRebuild()` schedule and trigger terrain rebuilds.
- `ChunkMesh.hpp` exposes `RenderChunkBuilder::tessellator()`, `RenderChunkBuilder::region()`, `RenderChunkGeometry::position()`, and MeshData positions/colors/UVs.

However, the current SDK wrapper is intentionally incomplete for this use. It does not expose the reference project's full BlockTessellator current-shape fields, native tessellation method, all MeshData channels, render-layer selection, atlas lookup, or mesh-promotion event. Those must be implemented or mapped against Osmium's exact 26.71 ARM64 binary before use.

## Existing Osmium code: what is useful and what is not

Useful:
- Exact-build validation and hook attachment infrastructure for 26.71.
- Block Entity identity/state callbacks and Chest/Shulker classification.
- Existing chunk-build and FrameBuilder observers as evidence for renderer lifecycle.
- Existing Chest texture-family catalog and texture documentation.
- BedrockTools' terrain build context and rebuild scheduling pattern.

Not the BBE insertion path:
- Instance Writer deduplication: not geometry insertion and not draw-call reduction proof.
- The observed Block Entity geometry ingress helper: transform/matrix composition, not a vertex/index/material payload.
- FrameBuilder `insert(RenderChunkGeometryDescription)` observer: useful lifecycle evidence, but its opaque description is not the route used by the reference implementation.
- Proposed Tessellator Begin/Color/Vertex capture: no longer the preferred route. Do not build a capture subsystem unless the native tessellator route proves unavailable.

An existing terrain tessellator UV capture prototype in `src/platform/culler.cpp` is inactive dead code: `install_terrain_writer()` is marked `[[maybe_unused]]` and is not called by `install_culler()`; its `CaptureScope` has no construction site. Do not count it as a working feature or wire it in blindly.

## Osmium implementation sequence

### P0 — Prove native chunk tessellation ingress for 26.71

Port the reference's two central hooks:
1. A verified detour around the 26.71 equivalent of `RenderChunkBuilder::build` / `RenderChunkGeometryBuild`, establishing a nested-safe thread-local chunk-build scope.
2. A verified detour around the 26.71 equivalent of `BlockTessellator::tessellateInWorld`, called during ordinary terrain tessellation.

Within the scope, identify a registered Chest by exact block position and exact Block identity/state. First implementation must be observational or emit only into a disposable/test path; never suppress native rendering yet.

Do not assume the Windows x64 method names, ABI, offsets, or signatures match Android ARM64. Prove the function prologues, call edges, argument registers, return behavior, object offsets and thread context against Build ID `fe42af0577971740c92ff18cd32978ef4287d824`.

### P1 — Implement a procedural single-Chest model

Start with one ordinary, closed, single vanilla Chest. Model the base, lid and latch as cuboids, using the reference model dimensions only as a hypothesis. Verify them against Bedrock 26.71 assets/model behavior.

Use native block tessellation to obtain vertex positions, lighting, AO and native vertex format. Map the generated quad corners to the model cuboid and calculate UVs from the correct Chest entity texture rectangle in the terrain atlas. Confirm texture atlas registration and texture lookup on Android.

Reject safely if:
- the cuboid does not produce complete quads;
- UV/position counts diverge;
- face mask semantics or ordering are unknown;
- atlas texture is missing;
- the native render layer/material is incompatible;
- any ABI, offset, state or lifetime proof is incomplete.

### P2 — Track the replacement mesh and handoff

Record which Chest Parts were inserted into each RenderChunkGeometry during the chunk build. Identify the equivalent of the reference's mesh-promotion/on-screen event. Only after the new geometry is actually active may the native Chest render entry be removed.

Do not rely on a time delay alone if a reliable on-screen confirmation hook can be proven.

### P3 — State transitions and invalidation

Port the reference state machine in a smaller Chest-only form:
- static closed Chest: eligible for baking;
- opening/closing: mark Part unwanted, request chunk rebuild, keep native rendering until the replacement state is active;
- open/animated/unsupported Chest: native fallback;
- closed again: publish static Part and rebuild;
- removal, block replacement, pairing/unpairing, dimension change, resource reload: invalidate stale Parts and rebuild affected sub-chunk.

Double chests must be explicitly excluded until single Chest handoff is correct. Never keep native pointers across worker lifetimes; use value-owned snapshots and carefully bounded identity checks.

### P4 — Measure

Measure actual native Block Entity draw submissions, CPU time spent preparing/rendering Block Entities, frame time and frame pacing. A reduction in writer calls or observer counters is not evidence of draw-call reduction.

## Stop conditions

Stop the procedural route and reassess only if exact 26.71 binary analysis shows one of these:
- no safe way to call native block tessellation with a temporary shape AABB during chunk build;
- required mesh channels/material/atlas data cannot be supplied through the native chunk tessellator;
- no safe way to confirm when the replacement mesh becomes active;
- the model cannot reproduce native Chest appearance adequately.

Do not return to open-ended geometry capture or writer dedup as the default fallback. The reference implementation has shown a much simpler architecture worth porting first.


## Implementation status in Osmium (2027-01-02)

The first independent implementation layers are now present on `development/26.71`:

- `src/platform/bbe_chest_model.hpp`: value-only descriptor for a closed, ordinary single chest (body, lid and latch cuboids; 64x64 texture metadata).
- `src/platform/bbe_chest_uv.hpp`: validates a complete axis-aligned quad, identifies its face, maps model-space texels into a caller-supplied terrain-atlas rectangle, preserves an explicitly flipped V range, and rejects malformed input without partially changing the output. It includes cardinal chest-facing transforms.
- `src/platform/bbe_chunk_scope.hpp`: nested-safe thread-local chunk-build context containing only the active geometry and builder references.
- `src/platform/culler.cpp`: installs a pass-through hook around the 26.71 ARM64 RenderChunkGeometryBuild wrapper only when the exact Build ID is accepted and the entry instructions plus its direct call to the inner build routine match. The hook establishes the thread-local scope while the native chunk build runs.

Host tests registered in CMake cover the model descriptor, UV mapping for all cuboid faces and all four horizontal facings, malformed-quad rejection, atlas V inversion, and nested scope restoration.

This remains an integration foundation, not a completed BBE feature. Osmium now has an exact-build pass-through hook for BlockTessellator::tessellateInWorld and a separately verified native tessellateBlockInWorld entry point. The live hook only observes calls; the procedural emitter is not invoked from it. The procedural components are now composed in `bbe_chest_baker.hpp`, which emits the three cuboids, validates each appended mesh range, remaps UV0, writes a PBR handle when that stream is active, collapses internal faces, and rolls back all seven vector tails on any failure. Its host test uses a fake native tessellator and does not exercise the actual game function. The baker is not yet called from the live chunk hook. Native Chest rendering remains untouched.

The next runtime milestone is a transaction-safe Chest emission path: identify eligible closed Chest states, emit each cuboid into the active chunk tessellator, validate appended positions/UVs, remap UVs, and roll back every modified mesh channel on any failure. Do not suppress native rendering until a complete emitted mesh is recorded and its promotion/on-screen activation is proven.


## Verified ARM64 integration progress (2027-01-02)

Target library Build ID: `fe42af0577971740c92ff18cd32978ef4287d824`.

Verified native entry points:
- Chunk geometry build wrapper: RVA `0x9F596B4`; its internal build call at `0x9F596FC` targets `0x9F4F120`. Osmium wraps this with a nested-safe thread-local `ScopedChunkBuild`.
- Block tessellation ingress: RVA `0xA0169CC`; argument shape is `(BlockTessellator*, Tessellator&, Block const&, BlockPos const&, bool)`. Six incoming call edges were matched in the target image.
- Native cuboid tessellator: RVA `0xA00FC14`; the verified caller passes `(BlockTessellator*, Tessellator&, Block const&, BlockPos const&, 0x3f, nullptr)`. Two direct call edges were confirmed.

The runtime hook at `0xA0169CC` is currently pass-through observation only. It counts calls occurring inside and outside the chunk-build scope. The resolved native emitter function is stored after instruction/call-edge verification, but the runtime does not yet invoke it for a real Chest.

Current-shape fields used by the emitter adapter:
- AABB: BlockTessellator + `0x5F0`, six floats.
- active flag: + `0x608`.
- block pointer: + `0x610`.
- BlockPos: + `0x618`.

The RAII `CurrentShapeScope` snapshots and restores all four fields. `NativeEmitter` validates the bounds and synchronously calls the resolved native cuboid tessellator. Its host test uses a fake BlockTessellator and a stub native function to assert the temporary state and restoration. The adapter is not yet wired into the live chunk hook.

### Native MeshData channels

The ARM64 vertex writer at RVA `0xA1EE040` confirms these vector locations relative to `Tessellator`:
- positions: +`0x10`, Vec3 (12-byte stride);
- normals: +`0x28`, Vec4 (16-byte stride);
- colors: +`0x70`, uint32 (4-byte stride);
- PBR texture indices: +`0x88`, uint16 (2-byte stride);
- texture UV channels: headers at +`0xA0`, +`0xB8`, +`0xD0`; each contains Vec2 elements (8-byte stride).
- post-transform offset: three floats at +`0x1CC`; getter at RVA `0xA1EFA48`, setter at RVA `0xA1EFA58`.

The read-only mesh snapshot now includes the verified post-transform offset. The UV mapper tries four possible vertex origins (chunk-local, world, and both plus the post-transform offset), reverses the chest's cardinal facing, and accepts only a complete quad that maps to one exact cuboid face. Host tests cover negative world coordinates, all four facings, and all four candidate origins.

`bbe_mesh_view.hpp` now exposes validated read-only spans and captures before/after vector counts. Its append validator rejects shrinking vectors, partial quads, UV0/position count divergence, and broken parallel-channel alignment. This is read-only inspection: Osmium does not yet rewrite vertex positions, UVs, normals, colors or PBR indices.

### Terrain atlas package

The repository now includes `resource_packs/OsmiumChestTerrainAtlas`, a minimal Bedrock resource pack that registers only `osmium_bbe_chest` in `atlas.terrain`, referencing the vanilla `textures/entity/chest/normal` path. It does not include or redistribute Mojang texture image files.

The packaging script generates `Osmium-BBE-Chest-Atlas-26.71.mcpack` beside the native `.levipack`. The resource pack must be imported separately by the launcher. Building and packaging the resource pack does not prove the running client loaded the atlas entry or disclose its UV rectangle to Osmium; texture lookup and live atlas verification remain open.

### Exact completion boundary

Implemented and CI-built:
- procedural closed single-Chest model descriptor;
- cuboid AABB derivation for four horizontal facings;
- axis-aligned quad-face identification and model-to-atlas UV calculation;
- thread-local chunk-build scope and verified pass-through tessellation observer;
- scoped native emitter adapter and fake-object restoration test;
- read-only native mesh channel view, position/UV spans, and append validation;
- post-transform offset snapshot at Tessellator +`0x1CC`;
- quad-origin recovery and face mapping for all four cardinal Chest facings;
- separate normal-Chest terrain-atlas resource pack, packaged as a separate `.mcpack`;
- `bbe_mesh_transaction.hpp`: rollback of positions, normals, colors, PBR and three UV vector tails after possible native vector reallocation;
- `bbe_chest_baker.hpp`: a standalone three-cuboid bake transaction which validates each output quad, remaps UV0, uses a verified atlas rectangle supplied by the caller, requires a PBR handle when that channel is emitted, and degenerates hidden internal faces.

The focused baker host test exercises 72 vertices (18 quads) for all four chest facings, atlas UV bounds, three hidden quads, native partial-emission failure, quad-mapping failure, rollback, and both absent and present PBR channels. This uses a stub native tessellator, not the Minecraft client.

Not implemented or validated in game:
- native chest block/entity identity and closed/static state registry;
- invocation of the tested baker from the active chunk tessellation hook;
- per-geometry emitted-part tracking and integration of the transaction with the live builder;
- resolving the live atlas rectangle and verifying that the resource pack loaded;
- use of the verified position mapper against real tessellator output during a live chunk build;
- confirmed mesh-promotion/on-screen handoff;
- suppression of vanilla Chest rendering;
- real draw-call/frame-time measurement.

Native Chest rendering remains fully enabled. Do not disable it until a replacement mesh is confirmed visible.
