# Vita 0.12.0 | Visibility diagnostics

Run Vita alone. Keep a sheep, a chest and a dropped item in view and walk away from them. Send vita-runtime.log. No menu toggles are required. This observer forwards all rendering. The visibility rows count sampled calls per route, never unique entities. The bands compare actor positions against the camera in the same context. Chest transform magnitudes are candidates whose coordinate space needs confirmation. No visibility decision is changed. Unknown identity, missing camera and unsupported build remain separate from measured distances.


Primary purpose: correlate evidence from the game binary and runtime to support independent mods. Performance counters remain optional context and the existing v1/v2 ABI is retained.

The Android worker exports vita-symbols-BUILDID-SESSION.tsv alongside the class catalog. It reads the same file reported by the loader (or the existing matching-build fallback) and refuses mismatched Build IDs or machine types. It records named dynamic and, if available, static symbols, functions, objects, TLS, imports, binding, visibility, section index, ELF virtual value and size, plus segment evidence and conservative namespace hints. ELF values are not runtime pointers. Imported entries do not identify definitions in this binary. An executable segment does not prove a function ran or establish its calling convention.

The output caps named rows at 300000 and data at 64 MiB, with skipped counts in the final footer. Missing footer means the export may be incomplete. No arbitrary memory scan or game function execution. Subsystem hints are intentionally conservative; stripped functions, live class layouts, task execution and verified event sources remain unresolved. The current file supplied for 26.71 has Build ID fe42af0577971740c92ff18cd32978ef4287d824 and 81940 defined dynamic FUNC entries by readelf. The only ChunkSource name found is an undefined TLS initialization reference, not a terrain generation function.

Host usage: vita symbols ELF BUILD_ID OUTPUT. Test Android by installing Vita alone and sending vita-runtime.log and the new symbols TSV (compress it first). No Osmium changes in this release.

# Vita 0.6.0 | Osmium 1.1 preparation

Osmium 1.0.3 can send v2 observations using the same five-second sampling cadence. Older clients can keep using v1. Read graphics_summary for the weighted successful swap rate, the slowest interval, failure deltas and counter resets for source 1. The final summary covers only the observed period. Raw samples remain available for other sources.

For swap_interval, screens_seen combines observed flags since the last submission. 1 means HUD, 2 pause, 4 Osmium panel, 8 other or unrecognized. Zero means no evidence. Multiple flags may coexist. cap_at_end and requested_scale_at_end are snapshots of Osmium settings, not proof of the applied resolution. A reported swap is a successful API return. This is not a per-frame latency trace. No inference of chunk work, combat or explosions is made. This graphics event API does not require private game hooks.

Test with a short pause and the Osmium panel, then resume gameplay. Compare intervals with matching screen flags and caps. Use the latest graphics_summary if the session ended early.

# Vita API 0.5.0 | Android ARM64 development preview

The catalog now appends root and subsystem_hint to the three original TSV columns. Hints come from exact leading Itanium components in the observed catalog. Unknown encodings stay unknown. A candidate does not establish gameplay activity.

## First consumer test

Install Vita 0.5.0 and Osmium diagnostic 1.0.2 together. Compare the two logs after one minute in a world. Osmium checks an already loaded Vita at startup and each diagnostic snapshot, about every five seconds when frames are presented. It remains usable alone. not_visible can indicate load order or loader isolation. incompatible means an ABI or export check failed. graphics_mask=31 means all five graphics symbols were observed. queued=1 means Vita accepted the snapshot.

In vita-runtime.log look for event=graphics_sample source=1. Counters come from Osmium and are cumulative. Compare successive samples within the same session. A rising swaps counter shows successful presentation calls observed by Osmium. It does not measure GPU time. hook_mask belongs to the producer. Vita 0.8 adds only the public GLES draw observers described below. Private Minecraft modules remain subject to their own existing checks.

## SDK

Use vita_submit_graphics_v1 with a nonzero source ID, two cumulative counters and a producer-defined hook mask. A bounded queue of 64 samples is drained by the monitor every five seconds for 120 cycles. Entries use monotonic time since enable, including catalog work. Overflow is logged. An abrupt process exit may lose pending samples. No text input or per-touch data is collected.

## Earlier milestones

Original Rust core and small Android C++ Preloader lifecycle bridge. Targets Minecraft Bedrock Android ARM64, LeviLauncher 1.7.8 testing, API level 28+. The launcher compatibility target is not a claim of device validation.

## Android test
Import the VitaAPI .levipack in LeviLauncher. Use your own valid game installation. Initially test Vita alone, enter a world, play for about one minute, then exit. The report is in the app's external media directory under VitaAPI/logs/vita-runtime.log when Android provides it. Fallback is the mod root logs/vita-runtime.log, then Android logcat (tag VitaAPI). The exact destination is logged. Logs contain local metrics only, no network upload. The monitor stops after 120 samples or disable/unload. RSS, virtual memory, CPU time and threads refer to the whole game process; RSS is not VRAM.

The bridge observes loaded modules and reads GNU Build ID notes strictly within readable loader-described segments. It logs whether the game, Preloader and allocator libraries are observed. Identity state 2 means matching the previously observed 26.71 Build ID only; state 1 means another Build ID; state 0 means unavailable or ambiguous. This does **not** certify C++ ABI, private class layouts, hook addresses, or API compatibility. The identity observer installs no hooks and calls no private Minecraft functions. The separate geometry observer wraps public GLES draws. No FPS benefit claimed.

## Offline CLI
From this directory:
```sh
cargo test
cargo run -- inspect /path/to/libminecraftpe.so
cargo run -- inspect /path/to/libminecraftpe.so RenderChunk
cargo run -- verify /path/to/libminecraftpe.so fe42af0577971740c92ff18cd32978ef4287d824
cargo run -- classes /path/to/libminecraftpe.so fe42af0577971740c92ff18cd32978ef4287d824 classes.tsv
cargo run -- audit-log /path/to/osmium-diagnostic.log
cargo run -- memory
```

The offline class catalog combines defined Itanium RTTI/vtable symbol names, caps at 8192 distinct candidates, and refuses a mismatched build ID or ELF architecture. It writes only a new file. It cannot recover stripped classes or prove class layouts. Symbol values are link-time virtual addresses, never verified runtime function pointers. The CLI memory command measures itself; Android calls the same Rust ABI within the actual game.

## Development order
1. Runtime Bridge: pinned Preloader header dependency; lifecycle, game ID, monitor and log.
2. Symbol Resolver: offline ELF inspection and filtering; live resolution / version-specific ABI validation pending.
3. Class Registry: offline candidate catalog, not a live reflection API.
4. Hook Registry: planned; fail closed until provenance and ABI validated.
5. Memory Engine: process metrics C API; allocation attribution pending.
6. Interface API: ABI 1 memory + identity; game interfaces pending.
7. Runtime Monitor: bounded process sampling; render performance counters pending.

Architecture references only: Bedrock Tools (separation of modules/events), Preloader Android (public loading contract and pinned SDK dependency), Minsa (typed metadata and registry organization), LeviLamina (lifecycle/interface separation). No implementation code from these projects is copied. No Minecraft binaries bundled.

## 0.2.1 runtime evidence
The supplied 0.2.0 device log confirms game Build ID detection, allocator and Preloader presence, and completion of all 120 samples. This validates the passive monitor on that session only.

0.2.1 records monotonic elapsed milliseconds for each sample and audits five public EGL/GLES symbol names through the existing dynamic-loader scope. Each result records the owning module; availability does not prove the game uses that function or validate a hook ABI. No target is called or patched. Missing symbols remain unavailable. Runtime resolution of private Minecraft symbols remains pending.

## 0.2.2 integration checkpoint (2026-12-18)
Device log 0.2.1 confirms all five graphics symbols in libEGL.so/libGLESv2.so and the expected game Build ID. There are 58 samples through 285078 ms; no shutdown line, so cause of termination is unknown.

New additive Android C ABI: vita_symbol_observation(id), IDs documented in include/vita_api.h. Returns a synchronized copy of the observed owner and availability, never a callable pointer. Invalid IDs return zero. Disable clears observations. Consumers must treat unknown/unavailable as disabled and independently validate hook ABI and actual usage. This prepares Osmium integration; Osmium has not yet been changed to consume it. Private Minecraft symbol resolution, class layouts and hook installation remain pending.

## Vita 0.3.0 — runtime module inventory
Vita is a reusable development toolkit for future mods; Osmium is its first intended consumer.
This release inventories up to 1024 loaded modules, with observed base address, GNU Build ID when readable, and load-segment count. Repeats every 30 seconds for the existing bounded ten-minute session; logs additions and modules no longer observed. Sampling can miss short-lived modules. Truncated snapshots never imply removals.
The five previously validated graphics symbol names are rechecked every 30 seconds, with actual resolved addresses in logcat via __android_log_print and the file log. Addresses are session-local observations, never reusable offsets. hook_installed=0 is explicit: no hook is installed by that symbol audit.
Class candidates remain offline RTTI/vtable evidence. Game event interception and live graphics resource enumeration are not implemented. Logs explicitly report these coverage gaps. A loaded module is not evidence that every function in it executes.
### Device test
Replace the old Vita package with 0.3.0. Start the game, remain in menu 30 seconds, enter a world and play for 90 seconds, return to menu and wait 30 seconds. Send VitaAPI/logs/vita-runtime.log and describe any crash or pause. Run initially without additional mods to establish a baseline. No FPS gain is claimed.

## 0.4.0 — connect class catalog to running game
The worker now attempts a one-time catalog export from the exact path reported by the dynamic loader. It requires ARM64 ELF and a Build ID matching the observed game before creating output. No game function or guessed address is executed.
If the loader path is not a regular readable file (for example an APK member), the fallback is libminecraftpe.so placed next to vita-runtime.log. Supply only the file from the exact installation being tested. Mismatched builds are rejected.
Successful output is vita-classes-BUILDID-SESSION.tsv in the log directory. The file contains bounded RTTI/vtable class candidates, not live instances, fields or event signatures. Logs record status codes and failures explicitly. The export performs file IO and bounded allocations on the worker before telemetry begins; device cost remains to be measured. Shutdown joins the worker and may wait for this one-time export.
This is a reusable Vita feature for future mods. Osmium remains unchanged pending validated native integration. The screenshot's package filename mentioning 26.70 must not override the observed game's 26.71 Build ID.

## Previous 0.8 geometry observation (26.71)
- Exact Build ID and GLES import stub proofs gate the observer. It forwards glDrawArrays/glDrawElements unchanged. Only calls whose return address is in the verified game text are counted as game draws; other callers are counted separately. Neither counter covers every rendering route.
- Counts record submitted vertex/index references and triangle upper bounds. Primitive restart, clipping, instancing and visibility may change actual output. Instanced or alternate draw APIs are outside this observer.
- One sample every 4096 game draws, at most 32 samples per drain, records active attribute slots, component counts/types, stride, normalization, program and buffer names. Queries run on the calling GL thread. No mapping or copying GPU memory, no coordinate reconstruction from buffer names, no inferred terrain/entity labels.
- vita_analyze_mesh_v1 accepts caller-owned CPU XYZ positions and triangle indices. It computes bounds, degenerate triangles and six axis-normal counts plus non-axis triangles. Logs tag the producer-declared kind. The API does not discover the game mesh producer automatically. The caller must supply valid readable arrays and verified semantics.
- The GLES observer is experimental and introduces draw-hook/query overhead. Keep it for SDK testing; Osmium release remains independent. ABI 1 remains compatible.

## Native subject recognition (0.9.0, 26.71)
- The 0.8 device test installed both GLES observers but observed zero draw callbacks. Disable those observers in this build. Native subject routes are checked independently of GLES.
- Observe two actor render-pass functions, including exact caller edges and validated position/AABB/category accessors. Sample positions and AABBs at 1/128 eligible passes. Preserve all original calls. Calls are not unique entities and may include non-world rendering. No distance or occlusion decision is made.
- Seven block renderer routes gated by relocated vtable slots, exact constructor references and asset strings: banner, bell, chest, conduit, enchanting table, shulker box and sign. Sample the actual renderer vtable at 1/64 eligible calls. Types describe renderer families, not instance IDs. Beacon already has its own verified Osmium hook; avoid a second hook. No guessed block-entity coordinates or mesh association.
- vita_subject_stats_v1 returns per-route counters. ABI 1 and vita_analyze_mesh_v1 remain available. All hooks forward unchanged, self-pin and stop collecting on disable. Bounded queues and safe reads; no gameplay modifications.

## Native terrain geometry (0.10.0 experimental, 26.71)

Exact build ID and instruction proof required. Two independent read-only native hooks observe the XYZ/UV writer and the RenderChunk index-buffer creation edge. Three straight-line sequences of four writer calls from a verified block texture routine yield sampled candidate quads. Their normals use an inferred diagonal, not the actual mesh topology. The index buffer prefix is sampled independently; no correlation to vertex arrays or chunk position is claimed. Generic writer samples are explicitly unclassified. Each route has a bounded queue quota, no game data writes and no retained index pointer. All native calls are forwarded. Runtime confirmation is required; geometry coverage and performance benefit are not established. The 0.9 subject routes remain enabled.

## Native CPU mesh geometry (0.11.0 experimental, 26.71)

Device test 0.10.0: 6245 valid vertex samples, seven valid block candidate quads, zero callbacks at the old RenderChunk index buffer edge. This update disables that unproductive hook. Six additional block face candidate sequences are proven by direct caller edges from the native block texture routine, plus the actual vertex writer call sequences; normals are geometric estimates until index topology is correlated. Native CPU packer reads position (12-byte XYZ) and index (4-byte integer) vectors from the same object. The runtime observer validates both extents and every sampled index before gathering corresponding positions with bounded process_vm_readv. Mode 2 triangle group normals are sampled using the native grouping rule. Other modes remain raw, not assumed triangle lists. Native packer samples are unclassified by producer; no entire chunk or block identity is claimed. The observer does not modify game geometry. Generic vertex sample rate is reduced eightfold and per-face queue limits preserve diverse samples. Runtime validation remains necessary.

Fallback: after a sampled block-face writer completes, inspect the proven builder aggregate at builder+8. The same array layout is independently checked by the native finalizer, packer and storage instructions. This is explicitly labeled block_writer_partial, not a finished mesh. Its counters are separate; incomplete index buffers are never treated as completed topology.
