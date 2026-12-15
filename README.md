# Osmium 1.0 Release

Independent Minecraft Bedrock 26.70 optimization mod for Android ARM64 / LeviLauncher / OpenGL ES. Original Osmium code is MIT licensed; community contributions welcome. Not affiliated with Mojang. No Catalisty code used.

## Features
- Render Scale: native 100%, 75%, 66%, 55%, 50%, 45%. Android/EGL presentation surface, not proven internal scene resolution. Device size and aspect guards may reject a setting.
- Native Chunk Culling: native selector, not independent mesh occlusion.
- Beacon Culling: distance-based beam segment omission.
- Terrain Texture Downscaling: native atlas packing, off by default. Enable/disable then restart Minecraft to rebuild/restore. Log measured 1024x512 -> 512x256 and 2,785,280 -> 524,288 allocated bytes; mip count 4 -> 1. GPU memory and FPS not independently verified. Visual quality may change.
- Optional simple FPS HUD, FPS limits, VSync and sampler controls.

No periodic diagnostics, disk logs, process sampler or frame-time statistics. Minimal startup and critical logcat retained. Experimental source remains for research but not installed. Existing 50/75 presets migrate. No new native offsets. Install only one Osmium version. Compatibility with other renderer mods not established.

## Community
- [Spike26 / TikTok](https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s)
- [Qyocontage community / Discord](https://discord.gg/rMgdpTFFVg)
About artwork supplied by project owner, respective rights holders retain rights. MIT covers original source, not third-party artwork or separately licensed dependencies. Verify artwork permission before public redistribution.

## Build
Use GitHub Actions workflow for pinned Preloader, ImGui, Monocraft and Android NDK ARM64/API28. Host tests run first. No Minecraft binary redistributed. Native features require exact Build ID c49cfa3e05869104c8915406b8865945b9d9c8a7.
