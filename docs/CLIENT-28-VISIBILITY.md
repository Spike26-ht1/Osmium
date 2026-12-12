# Client 28 Visibility — native bridge and shared geometry kernel

ELF Build ID c49cfa3e05869104c8915406b8865945b9d9c8a7. Rechecked with readelf and LLVM disassembly. BedrockTools v1.5.12 c03d3ae0c9022557de0acdf0d94e373e0b9e0579 is reference only. Native accessors 0xf563b64 load +0x230, 0xf567c80 load +0x238, 0xf576d4c load +0x228. No third-party code copied.

Actor dispatcher wrapper 0xa0d9788 preserves x0,x1,x2, inserts constant x3 and shifts x3,x4,w5. Body 0xa0d97a0 passes x2 to Actor type accessor via 0xa0d97f0. 16 direct BL callers checked. Body has actor state writes and dispatch cleanup; never omit it. Observer forwards six original arguments, samples 1/64 when diagnostics enabled and world active, uses existing checked process_vm_readv, logs at most 32 detailed samples per process. No retained actor pointers or persistent IDs. AABB/position tests establish plausibility, not lifetime. Swap epoch is not proof of frame ownership.

Shared geometric kernel: a certified opaque loaded cuboid strictly between eye and subject AABB proves full occlusion if every projected corner lies in its interior section. Both actor and block_actor use the same policy. Unknown inputs keep; budget 64 walls. Synthetic tests. Native observer passes uncertified input and never skips. No async worker before snapshot ownership established.

BlockSourceGetBlock 0xfc9f8c4 checks height and virtual chunk lookup, with fallback block when unavailable. BlockSourceIsSolidBlockingBlock 0xfca1bf8 tail-dispatches via vtable+0x1c0, no direct BL references found. Neither proves visual opacity or loaded-world freshness. BlockActor dispatcher not verified; no new hooks for these. Both live occlusion modules and texture downscaling remain blocked. Existing distance policy unchanged. No FPS claim.

Test with diagnostic logging ON and distance culling OFF, no other graphical mods, then walk near/far mobs and chests; inspect latest.log visibility_valid_bounds, visibility_position_disagree, visibility_camera_same/unknown, visibility_read_fail, and Android logcat Osmium visibility sample lines. Counters are calls, not unique entities.
