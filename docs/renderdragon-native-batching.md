# RenderDragon native batching research — Bedrock 26.71

## Verified target identity

The inspected `libminecraftpe.so` is ELF64 AArch64 with Build ID:

`fe42af0577971740c92ff18cd32978ef4287d824`

This matches the existing Osmium semantic proof target for Bedrock 26.71.

## What the binary confirms

The binary contains RenderDragon frame-builder type strings for:

- `mce::framebuilder::RenderBatchActorDescription`
- `mce::framebuilder::RenderMeshFallbackDescription`
- `mce::framebuilder::RenderBlockSelectionOverlayBlockEntityDescription`
- `mce::framebuilder::RenderChunkGeometryDescription`

It also contains `BgfxFrameBuilder` and its virtual `_insert` overloads in type-name strings.

These are evidence that the native RenderDragon frame-builder has command types relevant to batched actors and mesh fallback. The strings alone do **not** identify a safe callable address, calling convention, object layout, field offsets, ownership contract, or insertion thread. No Osmium hook is installed against these names.

## Required proof before native submission

1. Locate exact constructor/call sites for the descriptions using the same Build ID.
2. Recover the description layout and lifetime from all producer/consumer accesses.
3. Prove which description type is used by Block Entity renderers (not merely by actors or UI overlays).
4. Prove the frame-builder instance is valid on the render thread and the insert call can be safely intercepted.
5. Establish texture/material, render pass, lighting, animation, and invalidation semantics.
6. Verify batch ordering and fallback behavior under transparency, special render passes, world unload, and resource reload.

Do not submit through direct GLES draws. The target keeps RenderDragon responsible for GPU state and command execution.

## CPU mesh staging added

`src/block_entity_batch.hpp` provides a bounded, allocation-free staging builder. It merges adjacent meshes only when all material/pipeline/texture/sampler/pass/state identifiers match, preserves order, applies a validated affine transform, and rejects dynamic or unverified input. Its output is CPU-owned geometry; it is not a native RenderDragon command and is not connected to a game hook yet.

The staging builder is deliberately not enabled by the live culler. A verified native adapter must feed it and submit its ranges through the native frame-builder before it can replace any native draw.
