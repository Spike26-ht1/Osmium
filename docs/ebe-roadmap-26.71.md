# Osmium EBE implementation roadmap — Bedrock 26.71

Target: Android ARM64, `libminecraftpe.so` Build ID
`fe42af0577971740c92ff18cd32978ef4287d824`.

## Objective

Reduce Block Entity CPU/render submission overhead on low-end Android while keeping RenderDragon authoritative. The implementation must preserve vanilla output, animation, lighting, material state, transparency, render passes, and native fallback.

This roadmap is an implementation gate, not a claim that EBE batching is already active.

## Current verified state

- Seven Block Entity hooks are installed through exact build-specific proofs.
- Chest and Shulker Box share a verified native render helper.
- The native geometry ingress captures a 64-byte transform payload; it is not vertex/index/material geometry.
- The instance-writer observer now validates and captures both proven direct callsites (`0x989c244` and `0x989c910`); it remains pass-through only.
- At `0x989c244`, the writer stores the 64-byte transform in descriptor +`0x4e0`. At `0x989c910`, `x7=1` and `x6` supplies an additional 64-byte payload stored in descriptor +`0x4f8`; that payload's semantic type is still unknown.
- `block_entity_batch::Builder` is a bounded CPU staging structure and is not connected to RenderDragon submission.
- The current implementation does not reduce native draw submissions. No EBE performance gain is claimed.

## Phase 1 — Close the native data-flow contract

**Status: partially completed; device validation and lifecycle proof remain blocking.**

1. The two proven direct EBE callers are now enumerated: `0x989c244` and `0x989c910`. Both BL targets are checked at install time.
2. The first path uses `x7=0`; the second uses `x7=1` and passes an additional 64-byte source through `x6`. The source's semantic layout and lifetime remain unknown and must not be treated as mesh data.
3. Identify the virtual target reached through the shared native route and prove its implementation from disassembly and runtime observations.
4. Trace descriptor, transform buffer, auxiliary buffer, slot/index, and owner lifecycle through allocation, writes, frame consumption, reset, and reuse.
5. Establish whether Chest and Shulker instances share compatible geometry/material state or only share a writer.

**Exit criteria:** a written ABI/data-layout contract with exact instruction proofs, ownership, synchronization, frame lifetime, and explicit unknowns. No pointer may be retained beyond its proven lifetime.

## Phase 2 — Build a native-compatible EBE adapter

**Status: not started.**

1. Define a value-only adapter around the proven native contract.
2. Keep native objects and RenderDragon-owned pointers on their proven thread.
3. Validate geometry identity, material/texture, render pass, animation state, transform, lighting, opacity, and ordering before grouping.
4. Keep unsupported or ambiguous cases on the original native path.
5. Add host tests for grouping keys, capacity exhaustion, frame/world epoch changes, invalid payloads, and fallback.

**Exit criteria:** adapter can construct deterministic groups without modifying native submission and without changing rendered output.

## Phase 3 — Connect bounded batching to the native submission boundary

**Status: not started; depends on Phases 1–2.**

1. Connect the Builder only at the proven RenderDragon submission boundary.
2. Batch only contiguous compatible instances where native ordering and state equivalence are proven.
3. Preserve all original state transitions and provide immediate native fallback on any mismatch, overflow, stale epoch, or unsupported material.
4. Do not add a parallel GLES renderer or replace RenderDragon.
5. Keep the feature behind a runtime/build gate until device validation passes.

**Exit criteria:** instrumentation proves fewer redundant CPU submissions or state transitions for a controlled scene, while native fallback and visual parity remain intact.

## Phase 4 — Correctness and performance validation

**Status: not started.**

Test separately:
- Chest-only, Shulker-only, and mixed scenes.
- Static and animated states, open/closed transitions, multiple materials, lighting, transparency, and resource reload/world changes.
- Low-end PowerVR, Mali, and Adreno devices where available.
- Warm-up and steady-state CPU frame time, GPU frame time, frame pacing, submission count, and memory use.

Compare against the same vanilla scene and same device. Report median and tail frame times; do not use callback duration or FPS counters alone as proof.

**Exit criteria:** no visual regressions or crashes; reproducible reduction in the targeted CPU/submission metric; no material regression in frame pacing or memory.

## Phase 5 — Release

**Status: not started.**

- Disable diagnostic observers and remove temporary tracing from release configuration.
- Run all host tests, Vita API tests, ARM64 build, export checks, package integrity checks, and device smoke tests.
- Publish the exact commit, artifact, SHA-256, test results, and known limitations.

## Engineering rules

- Never invent symbols, offsets, signatures, instruction words, or object layouts.
- Any new hook requires exact Build ID, prologue, and caller/callsite validation.
- Observers must forward original arguments unchanged.
- No allocations, locks, or unbounded work in the hot render path.
- No native pointer crosses threads without a proven ownership/lifetime contract.
- Unknown data means native fallback, never speculative batching.
- One logical change per commit; retain tests and diagnostics until the production path is proven.
