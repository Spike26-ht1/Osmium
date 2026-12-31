# EBE geometry and native instance path — Bedrock 26.71

## ELF identity

This proof is tied to `libminecraftpe.so` Build ID
`fe42af0577971740c92ff18cd32978ef4287d824`.

The helper at RVA `0x989be5c` is reached from ten exact Chest callsites and
five exact Shulker Box callsites. The installer validates its first ten
instructions and all fifteen direct `BL` edges before attaching the
pass-through observer.

## What the 64-byte input actually is

The helper compares values at `[x2+0xb0]` and `[x2+0xb8]`. When they
differ, it reads four 128-bit lanes from x5 (64 bytes). Disassembly of the
inner routine shows those sixteen floats being composed as a 4×4 transform
matrix. Therefore this payload is a transform input; it is **not** a vertex
buffer, index buffer, material key, or complete mesh.

The observer snapshots the first 64-byte transform input per proven caller
site for provenance and forwards all original arguments unchanged.

## Native instance writer

The matrix path reaches native writer RVA `0x9870768` from two EBE callsites:
`0x989c244` (return PC `0x989c248`) and `0x989c910` (return PC
`0x989c914`). Both direct `BL` edges and the writer prologue are verified
against the exact ELF at install time.

At this callsite, the native caller supplies:
- x0: a 72-byte-stride owner record;
- w1: an index into the 16-byte pointer-entry range stored at owner + `0x30`;
- w2: the destination transform slot;
- w3: flags with bit 0 set;
- x4: the composed 64-byte transform matrix;
- w5: a per-entry value;
- x6 and x7: zero.

The writer resolves the selected descriptor pointer and reads only the
pointer identities at descriptor + `0x4e0` and descriptor + `0x4f8`.
Its disassembly writes 64 bytes per selected transform slot to the native
buffers. The audit does not dereference or modify those buffers.

## Runtime audit behavior

- `OSMIUM_EBE_GEOMETRY_AUDIT` and `OSMIUM_EBE_INSTANCE_AUDIT` default to OFF.
- The instance observer is installed only if the geometry hook is proven
  and active, the writer prologue matches, and the exact EBE direct callsite
  resolves to the writer.
- Runtime capture is constrained by the Chest/Shulker callback TLS scope and
  the two exact return PCs. The first callsite writes the 64-byte transform
  to the descriptor's `+0x4e0` buffer. The second has `x7=1`, supplies an
  additional 64-byte source through `x6`, and writes it to the descriptor's
  `+0x4f8` buffer. The observer records identities and transform metadata;
  it does not dereference or modify the additional source payload. Other
  calls to the same writer are forwarded without capture.
- A fixed table of 32 groups aggregates numeric pointer identities by world
  epoch, descriptor, and the two native buffer identities. It records call
  counts, callback transitions, owner transitions, transform transitions,
  model indices, and destination slot ranges.
- The table never retains a pointer for later dereferencing. All live reads
  are guarded through the existing process-memory reader.
- Every original native writer call and all its arguments are forwarded
  unchanged. No descriptor, transform, index, flag, buffer contents,
  RenderDragon state, or draw command is modified.
- The global GLES submission audit remains OFF.

## Interpretation

A group seen across both Chest and Shulker callbacks is evidence that the
same descriptor/buffer identity is reused across those callback types; it
is not by itself proof that replacing native submissions is safe or faster.
Repeated slot ranges may show RenderDragon already performs per-resource
instance writes. A custom batching path must not be added until ownership,
frame lifetime, synchronization, material compatibility, and native
submission semantics are independently established.

## One-time device test

Install artifact
`Osmium-1.2.0-26.71-arm64-ebe-native-instance-audit`, load a scene with
multiple Chests and Shulker Boxes, and collect `logs/osmium.log` once.
Verify both:
- `EBE geometry ingress ... hook=1`;
- `EBE instance writer ... proof=1 hook=1`.

Then inspect `EBE instance group`, `EBE instance callback`, and the final
`block_instance_*` status fields. If either hook is not confirmed, the
runtime sample is inconclusive; do not extrapolate from the static proof.
