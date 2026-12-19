# Osmium 1.1 Alpha 4

Experimental Android ARM64 / GLES client for Bedrock 26.71 and LeviLauncher. Install only one Osmium version. Vita is optional for development.

## Rendering checks

The first load ignores previous native render options. Enable one at a time, apply and keep each scene visible for 15 seconds. Inspect Osmium/logs/osmium-diagnostic.log.

- Render Scale changes Android surface dimensions. Compare 100%, 75%, 100%. Check surface_actual_width/height, surface_geometry_matches and live_resize_confirmed. Verify touch alignment and HUD. Surface area alone cannot establish internal pass resolution.
- Beacon Culling skips beam segments past 16 horizontal blocks from the camera. Compare 8 and 24 blocks from an active beacon with HUD visible. Check beacon_verified, beacon_segments_skipped and rejection counts.
- Native Chunk Culling requests selector mode 1 only when the game requests mode 3. Check culler_calls, culler_verified, culler_already and culler_rejected while moving and rotating. A confirmed mode switch does not quantify geometry saved. Check for missing terrain. Disable and reload the world if needed.
- Entity distance culling (Native / 48 / 24 blocks) is experimental and opt-in. It preserves the outer actor renderer and native pass selectors, players, unknown categories, special passes and uncertain camera contexts. Compare a group of mobs at 15 and 35 blocks with a 24-block setting, then switch back to Native. Alpha 4 correlates fresh world-camera snapshots across render threads only when the actor packet confirms the coordinate system; uncertain snapshots are rejected. Check entity_camera_shared, entity_camera_relative, entity_camera_basis_rejected, entity_distance_verified, entity_render_skips, entity_world_context_match, entity_player_protected and rejection metrics. This is not occlusion culling; block entities, items outside the verified mob category, and Cave Culling remain pending. Test without Vita hooks active. No terrain downscaling. No frame rate benchmark required.

## Credits
- [Spike26 / TikTok](https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s)
- [QYCottage / Discord](https://discord.gg/rMgdpTFFVg)
About artwork supplied by project owner, respective rights holders retain rights. MIT covers original source, not third-party artwork or separately licensed dependencies. Verify artwork permission before public redistribution.

## Build
Use GitHub Actions workflow for pinned Preloader, ImGui, Monocraft and Android NDK ARM64/API28. Host tests run first. No Minecraft binary redistributed. Native features require exact Build ID fe42af0577971740c92ff18cd32978ef4287d824.
