#pragma once
#include <cstdint>

namespace osmium::ebe {

// Bounds expensive block-entity occlusion work on each render thread.
// The policy only declines an optimization; it never suppresses native rendering.
struct OcclusionBudget {
    static constexpr uint64_t window_ns = 32'000'000;
    static constexpr unsigned checks_per_window = 8;
    static constexpr unsigned cell_queries_per_check = 16;

    uint64_t window = ~uint64_t{0};
    unsigned used = 0;

    constexpr bool admit(uint64_t monotonic_ns) {
        const uint64_t current = monotonic_ns / window_ns;
        if (current != window) {
            window = current;
            used = 0;
        }
        if (used >= checks_per_window) return false;
        ++used;
        return true;
    }
};

constexpr bool eligible_for_static_path(bool verified_type,
                                        bool animation_active,
                                        bool material_verified,
                                        bool geometry_verified) {
    return verified_type && !animation_active &&
           material_verified && geometry_verified;
}

} // namespace osmium::ebe
