# Block Entity virtual render route audit — Bedrock 26.71

This stage extends the already-installed Block Entity callbacks and shared native helper observer. It does not restart entity detection, replace RenderDragon, suppress rendering, or submit replacement geometry.

## Existing path retained

The seven verified Block Entity renderer hooks remain installed by `install_block2671`. Chest and Shulker callbacks already reach the shared native helper at RVA `0x9fa1f64` through the exact callsites:
- Chest: BL at `0x9fb10c0`, return PC `0x9fb10c4`.
- Shulker Box: BL at `0x9fbfa94`, return PC `0x9fbfa98`.

Inside the shared helper, the ELF disassembly shows:
- `ldr x8, [x21]` where `x21` holds the third helper argument;
- `ldr x8, [x8, #0xc8]`;
- `blr x8` at RVA `0x9fa1fbc`.

The observed device log reports the following virtual targets:
- Chest: `0x9fc26e8`.
- Shulker Box: `0x9fc2ffc`.

These match the targets in the supplied `libminecraftpe.so` with Build ID `fe42af0577971740c92ff18cd32978ef4287d824`.

## New pass-through observers

The diagnostic build now validates the first 12 instructions at both virtual target RVAs and installs separate pass-through observers:
- `block_chest_virtual_render_audit` at `0x9fc26e8`.
- `block_shulker_virtual_render_audit` at `0x9fc2ffc`.

The shared helper places its vtable receiver in x0 and the first helper argument in x1 before the indirect call. The wrappers forward those two registers unchanged to their originals. They only count and log calls whose return PC is the exact indirect-call continuation `base + 0x9fa1fc4`; unrelated calls to the same targets are forwarded without sampling.

The current C++ type is a two-pointer, void-returning pass-through. It is supported by the call-site register setup and the target entry disassembly, but remains a narrow ABI contract: do not add argument interpretation, pointer dereferences, cancellation, or replacement behavior until the complete function ABI and object semantics are established.

## Expected log records

- `Block virtual render hooks chest=1 shulker=1 proof=1 mask=0x3 forwarding_only=1`
- `Block virtual render type=chest ... caller=shared_helper ...`
- `Block virtual render type=shulker_box ... caller=shared_helper ...`

The metrics string also exposes `block_virtual_hook_mask`, `block_virtual_chest_calls`, and `block_virtual_shulker_calls`.

## Boundary and next implementation step

This is a deeper observation point in the already-active render path, not a batching implementation. The target functions have not yet been proven to expose stable mesh/material data suitable for extraction. The next step is to inspect their full control flow and call graph, identify the concrete RenderDragon submission object and lifetime, and only then design a bounded adapter for the existing CPU batch builder. RenderDragon remains authoritative throughout.
