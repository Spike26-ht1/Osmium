# Validation

Host tests cover ABI/version, bounded profiling, concurrent sampling, invalid input and conservative frustum visibility. Android CI cross-compiles the library; this is not a device test.

Before a release: verify actual Levi ABI and independent host; run on Bedrock 26.60 ARM64 and real GLES devices; test lifecycle and resource reload; verify shader/pack compatibility and OptLevi coexistence; compare identical scenes against Vanilla using FPS, frame time percentiles, CPU/GPU load and memory. Record device, driver, render distance, settings and thermal conditions. No claims until measured. Preserve game behavior and image quality by default.
