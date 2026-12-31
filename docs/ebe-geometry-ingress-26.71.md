# EBE geometry ingress audit — Bedrock 26.71

## ELF identity

This proof is tied to `libminecraftpe.so` Build ID
`fe42af0577971740c92ff18cd32978ef4287d824`.
The helper is at RVA `0x989be5c`. Its first ten instructions are checked
exactly at installation time:

```asm
sub sp, sp, #0x70
stp x29, x30, [sp, #0x50]
str x19, [sp, #0x60]
add x29, sp, #0x50
mrs x19, TPIDR_EL0
ldr x10, [x19, #0x28]
stur x10, [x29, #-0x8]
ldp x10, x11, [x2, #0xb0]
cmp x10, x11
b.eq 0x989beb0
```

Chest callsite RVAs:
`0x9fc27a0`, `0x9fc281c`, `0x9fc2898`, `0x9fc2c54`,
`0x9fc2cd0`, `0x9fc2d4c`, `0x9fc2dc8`, `0x9fc2e44`,
`0x9fc2ec0`, `0x9fc2f3c` (10 sites).
Shulker Box callsite RVAs:
`0x9fc3108`, `0x9fc3180`, `0x9fc3308`, `0x9fc3380`,
`0x9fc33f8` (5 sites).

Each edge is validated as an executable direct `BL` whose decoded target
equals `0x989be5c`. Any mismatch withholds hook installation.

## Capture contract

The helper compares words at `[x2+0xb0]` and `[x2+0xb8]`. On the
non-equal path it loads four 128-bit lanes from x5 at offsets `0x00`,
`0x10`, `0x20`, and `0x30`, then forwards them to its internal routine.
The audit reads one 64-byte snapshot from x5 for each exact caller site.

The six general-purpose arguments and scalar FP argument in `s0` are
forwarded unchanged to the original helper. Disassembly of the inner routine
shows the sixteen 32-bit values being composed as a 4×4 transform matrix.
The payload is therefore a transform input, not vertices, indices, material,
or a complete mesh. Destination ownership, synchronization, and RenderDragon
submission lifecycle remain unproven.

## Runtime behavior

- `OSMIUM_EBE_GEOMETRY_AUDIT` defaults to OFF.
- The hook installs only if the helper prologue and all fifteen direct BL
  edges validate against the exact 26.71 image.
- Capture is active only within the Chest/Shulker callback scope and for
  the fifteen proven return PCs.
- Fixed-size callback-local storage holds at most fifteen 64-byte payloads.
- The first readable payload for each site and object type is logged once
  using `__android_log_print` and `logs/osmium.log`.
- RenderDragon remains authoritative. No mesh substitution, batching
  submission, or draw-call suppression is enabled.

## Device validation

Use the workflow artifact named
`Osmium-1.2.0-26.71-arm64-ebe-geometry-ingress-audit`. Load several
stationary Chests and Shulker Boxes and inspect `logs/osmium.log` for
`EBE geometry ingress` and `EBE geometry payload`. A site with no
readable payload remains unknown; do not infer its layout from another site.

This is a geometry-ingress audit, not a batching backend. The payload
fields and the destination buffer / FrameBuilder lifetime must be proven
before using `block_entity_batch::Builder`.
