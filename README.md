# Osmium 1.0

Android ARM64 / Minecraft Bedrock 26.70 / LeviLauncher / OpenGL ES.
Independent from OptLevi. Manual settings, native defaults. This branch
is a functional-only runtime baseline, not an alternative renderer.

## Retained

- Native chunk selector (verified mode selection, not independent mesh occlusion).
- Beacon segment culling (not generic Block Actor culling).
- EGL surface scaling 50%/75% (not internal world resolution).
- Existing FPS HUD, presentation caps, VSync and texture/sampler filter
  controls. Filters change future intercepted requests, not dimensions.
- Diagnostic logs and bilingual UI.

The latest Client 28 logs recorded 9,518 verified chunk selections,
532 omitted beacon segments, and a confirmed 824x360 surface from
1650x720. These are observed effects, not a controlled FPS comparison.

## Excluded from runtime

Entity/Block Actor occlusion, particle distance (pending revalidation),
experimental FBO cache, texture audit/reduction, buffer reuse and live
state experiments. Legacy saved settings cannot activate them. Historical
research remains in the source history and some inactive compatibility
code remains in the tree; no controls expose these modules.

## Next: texture downscaling

Only enable after a native texture creation and update contract is
verified. Actual dimension/byte changes are required, not filter changes.
No allocator replacement, guessed offsets, or mutation of borrowed
payloads. Existing loaded textures require a proven recreation path;
do not promise live retroactive changes without it.

Original experimental branch remains unchanged. This package uses the
same mod identity and entry filename; do not install it alongside the
experimental Osmium build.

## Texture Downscaling — experimental CPU test package

This test branch preserves the stable fork. Performance > Texture Downscaling (CPU test) enables the verified generic native TEX queue observer; default off, new configuration key. Processes at most 16 eligible loads outside world and 32 while world is active per process. Safe copy via process_vm_readv, exact dimensions and byte lengths, no native pointer retained, native command forwarded unchanged. Output is an independent 50% CPU image, discarded after measurement. Not terrain-certified and no GPU uploads are changed. No GPU memory or FPS improvement expected. The existing loaded resources are untouched. Turn on before loading a world or trigger a normal resource reload. For aggregate counters enable diagnostic logging. See docs/1.0-TEXTURE-COPY-TEST.md.

## Experimental native terrain atlas (26.70)
Default off; Performance > Terrain Texture Downscaling; Apply then restart Minecraft to rebuild resources. Uses exact-build native atlas area-budget path, not CPU-only copies. Baseline native allocation then a bounded replan before publication; target 25% base area, native mip selection and metadata retained. Existing published atlas is not patched. If validation rejects, restore original budget. Native allocation counters are not GPU confirmation. Expect possible temporary loading overhead. Test visual appearance before benchmarking. See docs/TERRAIN-ATLAS-NATIVE.md.
