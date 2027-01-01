# Block Entity hybrid renderer — Bedrock 26.71

**Architectural reference:** Better Block Entities (BBE), adapted to Bedrock/RenderDragon.  
**Project role:** Osmium is a native client-enhancement layer; it does not replace the Bedrock client or RenderDragon.  
**Target:** Android ARM64, `libminecraftpe.so` Build ID `fe42af0577971740c92ff18cd32978ef4287d824`.

## Objective

Adopt a hybrid Block Entity path:

- **Static and fully verified instances:** represent them as part of the normal chunk/terrain render data, so they can share the chunk's native submission path.
- **Animated, changing, unsupported, or uncertain instances:** keep the native Block Entity renderer.
- **Transitions:** restore native rendering before an animation or invalidation can make a static representation incorrect; only retire the native representation after a replacement is known to be present and valid.

RenderDragon remains responsible for materials, render state, command processing, and GPU submission. No parallel GLES renderer is part of this design.

This is an architectural target, not a claim that static Block Entity baking or draw-call reduction is already implemented.

## Current verified state

### Native Block Entity path

- Seven Block Entity hooks are installed for Bedrock 26.71 through exact, build-specific proofs.
- Chest and Shulker Box share a verified native helper at RVA `0x9fa1f64`.
- The shared helper dispatches through vtable slot `+0xc8`; the complete return ABI for globally hooking the individual virtual targets has not been proven, so those hooks remain withheld.
- The Block Entity geometry-ingress observer at RVA `0x989be5c` captures a 64-byte 4×4 transform input. It does **not** capture vertex/index geometry, material, texture, lighting, or a finished mesh.
- The native instance writer at RVA `0x9870768` has two verified direct callsites: `0x989c244` and `0x989c910`. The observed writer payloads are fixed 64-byte instance data copied into native descriptor buffers. Their lifetime and consumption contract are not a terrain-mesh insertion API.
- The Chest-only writer dedup experiment remains separate. The latest device log recorded 1,632,256 applied calls, 1,630,877 secondary payload skips, zero primary skips, 1,379 secondary writes, and 104,376,128 bytes of secondary stores avoided. This is a memory-write count, not evidence of fewer RenderDragon draw calls or higher FPS.

### Chunk and RenderDragon path

- Existing chunk hooks observe/affect visibility selection and chunk build scheduling. The verified `RenderChunkCoordinator::_launchVisibilityRebuild`, `LevelBuilder::scheduleChunkBuild`, and `scheduleChunkSort` paths are scheduling boundaries, not proven Block Entity mesh insertion points.
- The binary contains the `RenderChunkGeometryDescription` and `FrameBuilder::insert` template diagnostic string. A type-name or `__PRETTY_FUNCTION__` string does not prove the constructor, object layout, insert callsite, ownership, synchronization, or a safe detour.
- `block_entity_batch::Builder` is CPU-side bounded staging only. It is not connected to RenderDragon's frame builder and must not be described as active batching.

### Verified FrameBuilder boundary observer

The exact 26.71 binary exposes a verified wrapper for
`FrameBuilder::insert(RenderChunkGeometryDescription)`:

- Wrapper RVA `0x8d5818c`, with its first 12 instructions checked.
- Unique direct caller at `0x8d57fe4`, exact BL word `0x9400006a`, and decoded target checked.
- The instruction after the call at `0x8d57fe8` is checked as caller context.
- The exact `FrameBuilder.h`, template specialization, and
  `FrameBuilder - Insert` read-only strings are also checked.
- Pass-through signature: `void(FrameBuilder*, const RenderChunkGeometryDescription*)`.
  The observer counts calls and caller PCs, does not dereference the description,
  and forwards both arguments unchanged.

Enabled only with `OSMIUM_BBE_FRAMEBUILDER_AUDIT=ON` in the diagnostic
workflow. This proves an insertion boundary exists; it does **not** yet prove
that Chest geometry is present in the description, decode its fields, or alter
the chunk mesh. No native Block Entity draw is suppressed.

- `static_batch_backend=disabled` remains the correct runtime state until a native-compatible submission boundary is proven.

## Blocking evidence

A safe BBE-style implementation still needs all of the following for a standard Chest:

1. A verified way to identify the Block Entity's stable world/chunk identity and distinguish static from animated states.
2. Complete model geometry, including vertex/index format and coordinate convention—not only the current 4×4 transform.
3. Exact material/pipeline, texture-atlas, sampler, render-pass, transparency, lighting, and ambient-occlusion equivalence with the native path.
4. The actual chunk geometry producer and its native RenderDragon insertion contract, including object layout, call ABI, thread, ownership, and lifetime.
5. Chunk rebuild, block update, animation, resource reload, world unload, and epoch invalidation behavior.
6. A way to ensure the replacement is committed before suppressing the original native draw, with no duplicate or invisible frame during transitions.

Unknown information means native fallback. No offsets, signatures, vtable slots, or field layouts may be inferred from names or adjacent code.

## Implementation sequence

### Stage 1 — Capture the Chest's native behavior

Use the pass-through audit build to observe, without replacing native operations:

- shared native-route calls;
- geometry-ingress callsites and 64-byte transform payloads;
- instance-writer grouping by descriptor/buffer identity, owner transitions, slot ranges, and transform changes;
- GL draw submission callsites reached from Chest rendering.

Run controlled scenes in this order: one closed standard Chest at rest; the same Chest opening and closing; then a double Chest; then other variants. Keep Shulker Box as an independent control. Preserve the complete `logs/osmium.log` and Logcat `Osmium` output. Do not use this instrumented build to benchmark FPS.

### Stage 2 — Prove static/dynamic state and geometry

Correlate callback identity, world epoch, transform changes, and draw-call sites. A transform that happens to remain unchanged in one sample is not sufficient proof of a static state. Establish repeatable behavior across multiple frames and transitions.

Recover model data and render metadata from exact native producer/consumer paths. No CPU staging is allowed to masquerade as a mesh until vertex/index/material data is actually present.

### Stage 3 — Prove RenderDragon chunk insertion

Trace the real `RenderChunkGeometryDescription` producer and consumer. Validate the `FrameBuilder` interface, layout, lifetime, ordering, render thread, and native fallback using exact instructions from the same Build ID. Do not hook based solely on RTTI or strings.

### Stage 4 — Implement Chest-only hybrid representation

Only after Stages 1–3:

- build a bounded, value-owned static Chest representation;
- admit only a fully verified vanilla Chest configuration;
- retain native rendering for animation and every unsupported condition;
- invalidate on world/chunk/resource generation changes;
- publish the replacement before retiring the native draw;
- restore native drawing before static data becomes stale or animation starts.

Start with the smallest verifiable standard Chest case. Double chests, custom resource packs, and uncertain materials remain native until independently proven.

### Stage 5 — Measure and widen

Compare an identical vanilla scene and Osmium scene on the same device. Record Block Entity draw submissions, CPU frame time, GPU frame time, frame pacing, memory, and visual parity. Report median and tail frame times. Dedup byte counts alone are not a performance result.

Only widen to other Block Entity types after the Chest path is correct and measurably beneficial.

## Test-build contract

The dedicated Block Entity hybrid audit build enables pass-through observers for native route, transform ingress, instance writes, and GL draw submission. It disables the Chest writer dedup experiment so the native writer remains authoritative during capture. It is a diagnostic/test package, not a release benchmark.

Required output: complete logs, Build ID confirmation, exact test scene description, and whether the Chest was stationary or opening/closing. Do not report a successful BBE renderer until a static replacement is actually inserted into native chunk geometry and the original native draw is correctly retired.

## Safety and implementation rules

- Keep `src/main.cpp` unchanged unless explicitly authorized.
- No invented offsets, symbols, function signatures, object layouts, or callsite proofs.
- Every new hook must check the exact Build ID, prologue, and all relevant call edges.
- Observers forward original arguments unchanged.
- No allocations, locks, or unbounded work in render hot paths.
- Do not send RenderDragon-owned pointers to worker threads without a proven lifetime/thread-safety contract.
- Keep native rendering as the fallback on every unknown, stale, overflowing, or unsupported path.
- One logical change per commit; retain tests and ARM64/package integrity checks.
