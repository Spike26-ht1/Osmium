# Block Entity submission audit

This stage observes public OpenGL ES draw entry points only while one of the
seven already-verified Bedrock 26.71 Block Entity renderer callbacks invokes
its native renderer.

## What it records

- Resolved address and hook result for glDrawElements, glDrawArrays,
  glDrawRangeElements, glDrawElementsInstanced, and glDrawArraysInstanced.
- Per Block Entity type: native renderer CPU duration, draw-call count,
  indexed/array calls, submitted index/vertex counts, instance count.
- Up to eight distinct return-address call sites per type, grouped by API,
  primitive mode, and index type.

The capture is fixed-capacity and thread-local during each native renderer
invocation. It stores numeric counters and return addresses only. It does not
read client vertex/index pointers, map GL buffers, issue GL queries, reorder
draws, modify resources, or keep native object pointers after the callback.

## Safety boundary

Every API hook requires the exact same address from dlsym(libGLESv2.so, name)
and eglGetProcAddress(name), followed by the existing hook registry and a
non-null original function. Failed resolution or hook installation leaves that
API untouched. Each wrapper passes every argument unchanged to the original.

This is observation, not geometry extraction and not batching. Draw-site
counts alone do not prove material/texture/uniform compatibility, vertex
layout, buffer lifetime, smooth-lighting semantics, or a valid RenderDragon
FrameBuilder adapter. The native renderer remains authoritative. No draw is
suppressed or replaced.

## Interpreting the log

"Block draw API hook ... applied=1" confirms the observer was installed.
"Block submission capture ... draw_calls=N" reports the calls observed inside
that specific native renderer invocation. first_pc is an absolute return
address for that process; it is not a fabricated RVA. block_gl_audit_mask
uses bits 1, 2, 4, 8, and 16 for the five APIs in the order listed above.

A zero draw count means either the renderer used a different graphics route,
the corresponding GL entry point was not intercepted, or the draw occurred
outside the callback scope. It must not be interpreted as a renderer that
submits no geometry.

## App log visibility

The audit's install/resolve/failure records and periodic per-type capture
records are mirrored to the Osmium file logger as well as Android Logcat.
This is required because a saved `osmium.log` does not necessarily contain
Logcat-only records. An absent audit line in an older file is therefore not
proof that the GLES observer was not installed. From the file-logger change
onward, expect one of these records: audit disabled, audit unavailable with
the raster hook state, per-API resolve/hook results, and the installed mask.
Periodic capture appears at the first sample and then at bounded checkpoints.



## Result from the latest device run

The latest uploaded log recorded Chest and Shulker Box callbacks but all five intercepted GLES draw APIs reported zero calls at samples 1, 64, 256, and 1024. Therefore, the callback-scoped GLES observer did not see the actual draw submissions. This is consistent with a deferred/native submission route, but does not prove which internal path is used.

The global GLES observer is no longer enabled in the next diagnostic build. It is replaced by the exact-callsite native route probe documented in [ebe-native-route.md](ebe-native-route.md). The original GLES observer remains opt-in and OFF by default.
