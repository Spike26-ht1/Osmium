# Osmium 1.1 Alpha 19

Alpha 20 retains Alpha 19 leaf face decisions while reusing the verified current-call block classification and bottom neighbor lookup, and skips zero-value shared counter writes. No cross-frame pointer cache. New mesh_reused_bottom counter records avoided duplicate lookups. The Osmium overlay omits redundant framebuffer binds when the current draw framebuffer is already zero; no native HUD batching yet. Cave graph tests now traverse section faces conservatively and require verified cave geometry, normal camera, current world epoch, known boundary, and unreachable section before rejection. Native section adapter is still pending, legacy selector remains observation-only. Native mode histogram is logged for normal/spectator comparisons; numeric modes are not interpreted as a proven camera type.

Alpha 19 removes the artificial lower leaf layer over recognized terrain or air, keeping the solid-face restoration. Unknown support remains conservatively protected. The previously experimental mode-3-to-1 chunk selector is quarantined and its menu entry hidden; native modes are forwarded and sampled. New host-only chunk visibility policy computes section portals and rejects cave candidates only with complete, current, unreachable proof and a below-camera margin. No native cave rejection yet. HUD phase probes observe unconsumed F1 releases and report successful-swap intervals and Osmium overlay CPU time, not native HUD GPU cost; keep the scene/settings identical. Solid restoration metrics now survive the diagnostic log filter. Device-only visual verification pending.

Alpha 18 addresses the observed hole in grass and missing trunk faces through cutout foliage. A verified solid face bordering a recognized vanilla leaf is restored only when requested by the native caller yet excluded by its face mask. Ground top, whitelisted opaque cubes and checked log names use a local mask copy; no forced pass admission or new opaque-mesh block types. Diagnostics: solid_leaf_faces_restored, ground_leaf_faces_restored, log_leaf_faces_restored. Alpha 17 log showed 19,360 requested bottom faces natively excluded, no air-bottom restorations and zero opaque faces skipped. Native Chunk Culling was active, so isolate Fast Leaves for visual validation.

Alpha 17 keeps one upward-facing lower shell layer over air as well as solid/unknown blocks; the fully surrounded core remains eligible in all six directions. If the native caller requests the bottom face of a verified vanilla leaf but its exclusion mask suppresses it over confirmed air, pass a local copy of the 16-byte mask/cache pair with only bit zero cleared. No forced pass admission or terrain edits. Counters: leaves_air_shell_preserved, leaves_bottom_native_excluded, leaves_bottom_restored. Host test simulates a 3x3x3 cube; visual validation remains pending.

Alpha 16 restores Alpha 14 per-face leaf culling after Alpha 15 retained all 4,749 candidates in the device test. Verified leaf legacy identity also matches distinct states of the same species. Upward faces of the lowest leaf layer above solid/unknown support are preserved while the core retains all six removal candidates. Native direction mapping is checked at startup; exterior and cache-boundary faces remain untouched. Counters: leaves_ground_preserved, leaves_family_matches, leaves_cache_edges. Ground protection is a targeted hypothesis, not verified on-device. Test with Native Chunk Culling and Chunk Mesh disabled to isolate leaf geometry.

Alpha 15 corrects Fast Leaves after the Alpha 14 device log reported 5,162 skipped faces and visual holes. The alpha-cutout material is preserved; both blocks must be entirely surrounded by matching leaf states before removing their shared face. Any open, unknown or out-of-cache neighbour preserves geometry. New counters: leaves_shared_candidates and leaves_boundary_preserved. Reload the world to rebuild meshes. Chunk Mesh and other modules are unchanged.

Alpha 14 consolidates the entity and block entity view distance, defaults Entity Culling to enabled for new settings, moves Entity Shadows to General and adds a beacon beam distance (Vanilla/16/32/48) in Advanced. Fast Leaves and Chunk Mesh are experimental and disabled by default. Both use native 26.71 terrain face admission masks before tessellation, scoped to the proven caller and its chunk cache. Fast Leaves only omits internal faces between identical vanilla leaf block states. Chunk Mesh only omits internal faces between whitelisted full opaque blocks. No vertex/index buffer rewrites. Existing meshes require native rebuilding; re-enter a world or generate new chunks. Frustum AABB policy is host-tested, but native frustum integration is not enabled without verified camera projection planes. Alpha 13 runtime counters reported 69,447 total occlusion skips and 952,873 native queries; Alpha 14 device testing confirmed leaf face omission, not visual correctness or opaque mesh savings.


Experimental Android ARM64 / GLES client for Bedrock 26.71 and LeviLauncher. Install only one Osmium version. Vita is optional for development.

## Rendering checks

Alpha 10 adds a world-render batch admission route. The exact native caller branches on its boolean return: true continues iteration and false queues fallback rendering. The experimental early rejection returns true without enqueuing only for validated camera, distance, type and bounds, preserving players and unverified subjects. It also retains the earlier dispatcher. entity_batch_* distinguishes batch calls, skips and sheep observations. This route is derived from disassembly and has not been tested on device. No block entity distance change is included.

Alpha 10 records native type samples and accepts a second eligibility check for the existing small passive type range when the category bit is missing. Players remain excluded. entity_passive_skips counts actual fallback skips. Unknown types without the mob bit are preserved.

Experimental entity distance mode filters the world list before renderer selection using the camera from that same render context. Compare entity_dispatch_native, entity_dispatch_24 and entity_dispatch_48 with entity_early_24 and entity_early_48. Other callers are forwarded unchanged. Native keeps the original behavior. Compare a visible mob at 35 blocks using Native, 24 and 48, then approach it again. Check animation, equipment, shadows and names. The counters entity_early_24 and entity_early_48 measure skipped callbacks, not GPU draws or unique actors. No occlusion or FPS gain is claimed.


The first load ignores previous native render options. Enable one at a time, apply and keep each scene visible for 15 seconds. Inspect Osmium/logs/osmium-diagnostic.log.

- Render Scale changes Android surface dimensions. Compare 100%, 75%, 100%. Check surface_actual_width/height, surface_geometry_matches and live_resize_confirmed. Verify touch alignment and HUD. Surface area alone cannot establish internal pass resolution.
- Beacon Culling skips beam segments past 16 horizontal blocks from the camera. Compare 8 and 24 blocks from an active beacon with HUD visible. Check beacon_verified, beacon_segments_skipped and rejection counts.
- Native Chunk Culling requests selector mode 1 only when the game requests mode 3. Check culler_calls, culler_verified, culler_already and culler_rejected while moving and rotating. A confirmed mode switch does not quantify geometry saved. Check for missing terrain. Disable and reload the world if needed.

## Credits
- [Spike26 / TikTok](https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s)
- [QYCottage / Discord](https://discord.gg/rMgdpTFFVg)
About artwork supplied by project owner, respective rights holders retain rights. MIT covers original source, not third-party artwork or separately licensed dependencies. Verify artwork permission before public redistribution.

## Build
Use GitHub Actions workflow for pinned Preloader, ImGui, Monocraft and Android NDK ARM64/API28. Host tests run first. No Minecraft binary redistributed. Native features require exact Build ID fe42af0577971740c92ff18cd32978ef4287d824.
