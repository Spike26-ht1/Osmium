# Vita API 0.1 — developer foundation

Standalone Rust crate, initially maintained under Osmium's development branch for shared testing. Not a LeviLauncher mod yet. No game binary, addresses, or proprietary data are bundled. Use locally with your own game installation and diagnostics.

- ELF64 little endian inspector: ARM64 machine, GNU Build ID, load segments, dynamic symbol totals, vtable/RTTI symbol counts, optional filtered symbol candidates.
- Exact Build ID verification for ARM64; this does not validate ABI or authorize hooks.
- Log audit: installed/unavailable hooks and last diagnostic sample.
- Process-local RSS, virtual memory, thread count through a versioned C ABI (whole process; not per-mod or GPU memory).
- Offline inspector returns link-time virtual values, not runtime addresses. Symbols may be imported or unavailable, and RTTI/vtable counts do not represent all classes.

```sh
cargo test
cargo run -- inspect /path/to/libminecraftpe.so
cargo run -- inspect /path/to/libminecraftpe.so RenderChunk
cargo run -- verify /path/to/libminecraftpe.so fe42af0577971740c92ff18cd32978ef4287d824
cargo run -- audit-log /path/to/osmium-diagnostic.log
cargo run -- memory
cargo build --release
```

Android integration is a future step: build the Rust cdylib for aarch64-linux-android with the Android NDK linker, then connect a Preloader-compatible C/C++ lifecycle adapter. No hook installation or unknown memory dereferences in 0.1. Future registry stores verified symbol provenance, ABI, build identity, hook outcomes and timing per module. Interface discovery and class layouts need independent validation; there is no universal reflection API.

The memory command measures the CLI process; link the C ABI within the mod process to measure that process. Sample at a bounded cadence.
