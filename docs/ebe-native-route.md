# EBE native route probe — Bedrock 26.71

## Evidence from the device log

The previous OSMIUM_EBE_SUBMISSION_AUDIT build ran the verified Chest and Shulker Box callbacks, but all five intercepted public GLES draw APIs reported zero submissions inside those callbacks. This does not mean that the objects produced no geometry: the log only proves that those calls did not pass through the intercepted entry points during the callback scope.

Observed callback CPU samples from the submitted log:

| Type | Sample 1 | Sample 64 | Sample 256 | Sample 1024 |
|---|---:|---:|---:|---:|
| Shulker Box | 1,332,385 ns | 36,269 ns | 23,385 ns | 20,846 ns |
| Chest | 86,885 ns | 4,038 ns | 3,538 ns | 3,539 ns |

These are durations of the native callback invocations recorded by the audit, not whole-frame GPU timings. They do not establish that CPU or GPU rendering is the bottleneck.

## Exact shared path in the supplied ELF

Target identity: libminecraftpe.so Build ID fe42af0577971740c92ff18cd32978ef4287d824.

Disassembly of the verified Chest and Shulker Box native renderers shows both call the same helper:

- Shared helper RVA: 0x9fa1f64
- Chest caller BL RVA: 0x9fb10c0, instruction 0x97ffc3a9
- Shulker caller BL RVA: 0x9fbfa94, instruction 0x97ff8934

Both BL immediates resolve to the same helper RVA. The shared helper's first 12 instructions are validated at installation time. The native route observer installs only when the exact prologue and both direct call targets match.

## What the route observer records

For invocations originating from those two exact return PCs, the wrapper records:
- type and call count;
- the third argument as a transient context address;
- its vtable pointer and the function pointer at vtable byte offset 0xc8;
- the first two 64-bit words at the first argument address.

All reads use the existing guarded process-memory reader. No pointer is retained after the call. All six original arguments are forwarded unchanged to the native helper. Calls from other sites are forwarded without additional capture.

The audit build disables the global GLES glDraw* hooks. The new observer is a single exact-callsite hook and does not add global GLES dispatch overhead. The context base is published atomically before installing the hook; the runtime observer uses acquire loads when matching the two known return PCs.

## Boundary

The virtual target at vtable+0xc8 is a candidate route, not yet identified as FrameBuilder::_insert. The logged pointer and the two argument words must be matched against the exact 26.71 implementation before reading a variant, extracting geometry, or changing any RenderDragon command.

This is not yet a baked EBE renderer and does not batch geometry. RenderDragon remains authoritative. The next implementation step is to identify the runtime virtual target and the object/variant contract, then build the adapter around that verified contract. No direct GLES draw replacement is permitted.
