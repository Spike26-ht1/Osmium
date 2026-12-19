# Osmium 1.1 Alpha 1

Experimental Android ARM64 / GLES client for Bedrock 26.71 and LeviLauncher. Install only one Osmium version. Vita is optional for development.

## Device checks

1. Start with native FPS and pause limits. Enter a world and open the pause menu.
2. Set Dynamic FPS to 15, apply, wait 15 seconds, resume for 15 seconds. Repeat with global 30 and pause 45. The lower limit wins.
3. Compare paused, effective_cap, pause_sleeps and failed_swaps in logs/osmium-diagnostic.log. Sleep counts show limiter activity. Confirm presentation rate separately. Diagnostic snapshots run every five seconds for up to 120 samples.
4. Test sampler options separately. Change counts record parameter rewrites only.
5. Render Scale, Chunk and Beacon require verified native routes. They stay hidden on unsupported builds. Entity and Cave remain pending. Terrain downscaling was retired. Old settings are ignored.

## Credits
- [Spike26 / TikTok](https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s)
- [QYCottage / Discord](https://discord.gg/rMgdpTFFVg)
About artwork supplied by project owner, respective rights holders retain rights. MIT covers original source, not third-party artwork or separately licensed dependencies. Verify artwork permission before public redistribution.

## Build
Use GitHub Actions workflow for pinned Preloader, ImGui, Monocraft and Android NDK ARM64/API28. Host tests run first. No Minecraft binary redistributed. Native features require exact Build ID c49cfa3e05869104c8915406b8865945b9d9c8a7.
