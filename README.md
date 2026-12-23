# Osmium

Osmium is an independent native optimization project for Minecraft Bedrock Edition on Android.

It is designed to improve the game's performance by reducing unnecessary CPU and GPU work, optimizing rendering operations, and managing graphics resources more efficiently — while preserving the original Minecraft gameplay and visual behavior wherever possible.

Osmium is written for Android ARM64 and uses native C++ components with OpenGL ES integration.

## Project principles

- Optimize real work performed by the game, not just the FPS counter.
- Preserve Vanilla behavior and visual correctness.
- Keep implementations specific to verified Minecraft builds.
- Do not rely on invented offsets, symbols, or undocumented assumptions.
- Include only modules that have been tested and are confirmed to work in official releases.

Experimental or non-functional modules remain in development and are not included in a release.

## Target

- Minecraft Bedrock Edition 26.71
- Android ARM64
- Native library: `osmium_mod.so`

## Release candidate

Osmium 1.1.0-rc2 is a release candidate for Bedrock 26.71. It is not a final stable release until the packaged build has completed device validation.

HUD Performance and Chunk Mesh Optimization remain experimental and are disabled in this release candidate. Periodic Vita snapshots and detailed frame metrics are compiled out of release builds; detailed diagnostics remain opt-in for development.

## Runtime logging

Release builds use a lightweight logger limited to module lifecycle events and relevant warnings/errors. It does not collect frame metrics, run periodic snapshots, query Vita API, or write logs during normal gameplay.

The bounded log is stored at `data/logs/osmium.log` inside the Preloader module data directory and is also sent to Android Logcat under the `Osmium` tag. The file is capped at 64 KiB and is reset when the next session starts after reaching that limit.

## License

See the repository license file for licensing terms.
