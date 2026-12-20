# Osmium 1.1 Alpha 11

Alpha 11 keeps confirmed Alpha 10 entity-distance admission. It adds a separate actor-shadow record admission gate (shadow toggle; distance follows same mob eligibility and bounds) and a conservative Block View Distance setting for seven verified block-actor renderer entries. The latter requires matching world/render-origin coordinates. Both are experimental until Android testing. Occlusion behind opaque terrain remains unconnected to live world block queries; do not confuse distance rejection with occlusion.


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
