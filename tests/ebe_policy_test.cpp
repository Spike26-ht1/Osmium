#include "ebe_policy.hpp"
#include <cassert>
#include <cstdint>

int main() {
    using osmium::ebe::OcclusionBudget;
    OcclusionBudget budget;
    constexpr uint64_t t = 100'000'000;

    for (unsigned i = 0; i < OcclusionBudget::checks_per_window; ++i)
        assert(budget.admit(t + i));
    assert(!budget.admit(t + 20));

    // A new 32 ms window replenishes the bounded work allowance.
    assert(budget.admit(t + OcclusionBudget::window_ns));

    assert(osmium::ebe::eligible_for_static_path(true, false, true, true));
    assert(!osmium::ebe::eligible_for_static_path(false, false, true, true));
    assert(!osmium::ebe::eligible_for_static_path(true, true, true, true));
    assert(!osmium::ebe::eligible_for_static_path(true, false, false, true));
    assert(!osmium::ebe::eligible_for_static_path(true, false, true, false));
}
