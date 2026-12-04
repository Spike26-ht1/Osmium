# Osmium 1.0

<img src="assets/icon-preview.png" alt="Osmium fox" width="96">

**Development draft — world optimization and workload diagnostics; see [optimization test](docs/OPTIMIZATION-TEST.md).**

Osmium is an independent native performance project for Minecraft Bedrock 26.60 on Android ARM64 (OpenGL ES). Its goal is functional parity with the performance features of Sodium where applicable to Bedrock, without copying its source, shaders or implementation. OptLevi is the optional shader companion on Levi Launcher.

## Current execution test
- C lifecycle adapter, shared Android C++ runtime, no ImGui in the test package.
- Periodic runtime diagnostics, native Build ID, read-only EGL presentation timing, media logs with rotation and retries.
- See [execution test](docs/EXECUTION-TEST.md). The prior menu source is retained but not compiled into this package.

## Earlier implementation (retained source)
- Independent GLES3 ImGui settings screen with real touch controls, optional launcher HUD button and Levi module settings fallback.
- Android app-specific external media diagnostics and persistent requested options.
- Native library filename: `osmium_mod.so` (no lib prefix).
- Capability-gated engine with manual and automatic option selection.
- Batch frustum visibility, bounded CPU scratch reuse, stable job prioritization and integrated frame recording.
- Diagnostic counters for each operation; no live optimization hooks yet.
- C++20 shared library with a versioned C ABI.
- Bounded, thread-safe frame-time recorder (caller supplies measured milliseconds).
- Conservative AABB/frustum visibility predicate for future terrain integration.
- Read-only OpenGL ES context probe on Android.
- Host unit tests and Android ARM64 CI build recipe.

The option engine is tested through a simulated host. These are standalone primitives, not active game optimizations. A Levi lifecycle adapter and package recipe target the documented Preloader revision 26ff71e (as used by OptLevi); device loading has not yet been verified. RenderDragon hooks, exact game build detection and OptLevi interoperability remain unimplemented. No FPS gains are claimed.

## Build
Host:
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Android (NDK installed, ANDROID_NDK_HOME set):
```sh
cmake -S . -B build-android -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release
cmake --build build-android
```
The standalone library uses Android API 26; the separate Levi candidate uses API 28 and is packaged by CI. See [menu test](docs/MENU-TEST.md).

## Design
See [foundation](docs/FOUNDATION.md), [integration contract](docs/INTEGRATION.md) and [validation plan](docs/VALIDATION.md).

Version stays **1.0** throughout draft development; maturity is tracked separately from version. No release tag until device validation.

Original source: MIT (see LICENSE). No Sodium or OptLevi source included. Artwork previews supplied by the project owner; artwork rights are separate from the code license and require confirmation before redistribution as a release.
