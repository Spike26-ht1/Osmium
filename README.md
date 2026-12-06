# Osmium 1.0

<img src="assets/icon-preview.png" alt="Osmium fox" width="96">

Independent Android ARM64 native performance engine for Minecraft Bedrock, OpenGL ES. Original target 26.60; actual device tests on 26.66, ELF e96ddd68541814923c35460f8b99f27a66c51232. Functional equivalence to Sodium is a project goal, not a claim of parity; no Sodium or OptLevi source is used. OptLevi remains optional and interoperability is deferred.

## Current state
- Schema 12: exact-build native camera/RenderStage/RenderLevel, runtime-proven OreUI/UIScene routes, bounded full-section snapshots and release-mode telemetry reduction. No custom face/chunk suppression.
- Schema 11 rolls back visually incorrect leaf suppression and forced opacity, expands audited UI state reuse into HUD-classified gameplay, adds isolated HUD benchmark and conservative cave portal analysis. Native cave skips remain unintegrated.
- Schema 10: per-build face counters, live face vertex-delta samples, bounded opt-in same-state leaf face experiment, sampled cave queries, local RTTI HUD text resolution and overlay isolation. Device validation pending.
- Schema 9: native face scopes, bounded candidate mesh survey and optional SDK virtual text resolution. No unsupported native face deletion or cave culling claimed.
- Schema 8 validates installed hooks vs raw calls, eligible calls and observed effects. Native block lookup probe is passive; cave culling and native mesh planner remain unintegrated.
- Schema 7: native chunk-query cache experiment, conservative sampled cave connectivity preview (no chunk skips), optional HUD empty-text culling, front-end scissor/viewport cache trial and Monocraft pixel font. New features device-unverified.
- Terrain revision: experimental native chunk-builder hook with opt-in Fast Leaves (native non-transparent foliage path), per-mode build timing, and an independent conservative face planner. Exact target ELF ID gate and three unique signature checks; device validation pending. No custom terrain mesh replacement or chunk draw suppression.
- C Preloader lifecycle, external media logs and pause options screen validated by user on earlier builds.
- Nine state reuse slots exercised in game; 172093 skips and 73735 forwards, no sampled mismatches or swap failures in supplied test.
- Integrated engine revision: lightweight sampled workload catalogue, frame-local counter aggregation, fast disabled-state path, selective state-cache profile, per-profile timing/workload cohorts and incremental log writes. Device validation pending for new revisions. Prior integrated engine ran successfully; singleton indexed draw path is experimental and opt-in.
- Exact OreUI title route, terrain/chunk replacement, native memory pools, standalone loading, OptLevi compatibility and matched benchmark remain pending. Never suppress buffer orphaning or draws based on counters alone.

See [visibility engine](docs/VISIBILITY-ENGINE.md) and [foundation](docs/FOUNDATION.md). Version remains 1.0. The default CI builds the standalone ARM64 core and a separate Levi .levipack with `osmium_mod.so`; the standalone core is not an independently installable mod. Android API 28 for Levi; API 26 for core. Host: `cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure`. Original code MIT; Dear ImGui license included in package. No public release until verified.


Schema 14: experimental native perspective culler selection and native leaf preference; see [Native Culling](docs/NATIVE-CULLING.md).

Schema 15: both verified native coordinator paths and journaled reversible leaf preference.

Schema 16: [Chunk Lifecycle Bridge](docs/CHUNK-LIFECYCLE.md), bounded mod-owned snapshot queue, cancellation and reusable memory. Native publication/submission not yet resolved.

Schema 17: exact reuse of unchanged visibility graph, homogeneous section labeling and bounded boundary reachability storage.

Osmium Renderer 1.0 Alpha 1 — independent mesh construction, copied-data ABI and isolated GLES laboratory. Gameplay still uses RenderDragon. [Design](docs/OSMIUM-RENDERER.md).

Renderer Alpha 2: exact resident GPU batch reuse and opt-in native block-type/solid-query snapshot API; no RenderDragon substitution.

Renderer Alpha 4: native material reflection, copied draw records and camera-relative transform interface; independent backend remains separate from native terrain.