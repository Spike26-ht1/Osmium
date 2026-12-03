# 1.0 — Integrated options draft

A host creates one engine, reports verified capabilities, configures requested options, then calls the engine from the correct serialized owner thread. Capabilities start disabled. This API is a host contract, not evidence that Minecraft provides the callbacks.

Options: batch conservative visibility; bounded reusable CPU scratch; urgency/distance ordering for independent jobs only; bounded global frame profiler. Auto selects a conservative scratch limit based on a host-supplied memory-class hint; no graphics-quality changes. Manual options replace auto values. Diagnostics report real calls and requested/effective flags. Frame profiler remains global, not per engine.

Test all options in one run: compare baseline, all supported options, and disabled options. Validate no false culls, stable tie order, unchanged dependent job ordering (only independent jobs may be passed), budget enforcement, frame capture and fallback. For actual game tests, record a common scene with OptLevi absent and present; verify resource reload and pause/resume. Do not claim FPS gains from host tests.

Levi Android public path: https://levimc.org/tutorials/develop/first-android-mod/ — Preloader SDK lifecycle and .levipack. SDK integration is separate and pending dependency/license and version verification. Do not publish this shared library as a playable mod.
