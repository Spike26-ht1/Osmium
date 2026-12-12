# Client 26 Foundation — diagnostic integration

Base: db34c4aa27f40ed9fda76a462c7062d9cc7d0b07. Target Android ARM64, MC 26.70 exact ELF Build ID c49cfa3e05869104c8915406b8865945b9d9c8a7. No new internal RVAs. No proprietary game binary in this change.

- Bounded synchronized hook registry for culler.cpp attach() only; failed targets quarantined against reinstallation, with Android log evidence. Does not cover unrelated hooks, prove atomic trampoline publication, or implement unhook.
- Protected particle reads, scoped TLS restoration, removal of unused actor type pointer, guards for null backend inputs and original slot, scissor fast path and relaxed telemetry.
- Framebuffer shadow is strictly observational. glBindFramebuffer and glDeleteFramebuffers observers require matching dynamic and EGL entry points and all three EGL lifecycle hooks; driver query is still authoritative. No glGetError consumption, no resource mutation. Same entry addresses do not establish full coverage. CMake option OFF by default; CI diagnostic build ON.
- Unit tests for duplicate and concurrent reservation, bounded capacity, failure, read/draw separation, comparison and invalidation.
- Entity occlusion is not implemented. Keep existing conservative distance policy; native actor visibility association remains unproven.
- Texture downscaling is not implemented. Client 25 reported 2137 external payloads and 1134 eligible, zero reduced. Do not modify TEX ownership, dimensions or allocator until creation/update/release contracts are established. libMallocRedirect is a dependency of the supplied ELF, not a reason to override malloc/free.

## Runtime acceptance

Compare the diagnostic build with Client 25 or a Client 26 build configured with OSMIUM_CLIENT26_FBO_AUDIT=OFF under identical world, graphics, resolution, motion and sampling conditions. Read fbo_audit_mask (3 = both hooks reported), fbo_bind_calls, fbo_delete_calls, fbo_matches, fbo_mismatches and fbo_unknown. Even zero mismatch does not prove coverage; test dynamic aliases, context recreation and graphics modes. Keep driver queries until coverage and correctness are established. Inspect frame times p50/p95/p99 and particle read overhead. No claim of FPS gain, full entity occlusion or texture memory savings.

Host tests and Android CI must pass; gameplay validation remains necessary. This is a diagnostic foundation, not a stable release.
