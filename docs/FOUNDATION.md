# Foundation — Osmium 1.0

Target: Minecraft Bedrock 26.60, Android ARM64, OpenGL ES. Scope: graphics, CPU and memory. Hybrid renderer; preserve Vanilla appearance by default; manual and automatic configuration; original interface integrated with Vanilla. Minimal dependencies. Both Levi Launcher and independent native integration are intended; neither is validated yet.

Core: lifecycle and dispatch. ONI: verified native capabilities and adapters. ORE: terrain, visibility, mesh, buffers, GPU state, entities and materials. OSE: scheduling, allocation, caching, world workload and resource lifetime. OPE: measurements and diagnostics. OCE: configuration and Hybrid UI.

Sodium is a functional goal only. No copying, translating or deriving from Sodium implementation, shaders or assets; retain source provenance and audit dependencies. No OptLevi code reuse. OptLevi remains an optional, independent shader companion on Levi. Osmium must operate without it. No gameplay rule changes or thermal protection bypass.

Progressive intervention: measure first, optimize existing components, then replace individual components only when native contracts and benchmarks justify it. Each feature must fail safely and be individually disableable. Functional parity is a goal, not a promise of identical techniques or FPS.

Version: 1.0 throughout the test draft, status tracked separately. No installable release until validated.
