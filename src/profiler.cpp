#include "osmium/api.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <numeric>
namespace {
constexpr size_t capacity = 240;
std::array<double, capacity> frames{};
size_t count = 0, next = 0;
std::mutex guard;
}
void osmium_reset_frames() {
    std::lock_guard lock(guard);
    count = next = 0;
}
int osmium_record_frame(double ms) {
    if (!std::isfinite(ms) || ms <= 0 || ms > 60000) return 0;
    std::lock_guard lock(guard);
    frames[next] = ms;
    next = (next + 1) % capacity;
    count = std::min(count + 1, capacity);
    return 1;
}
OsmiumFrameStats osmium_frame_stats() {
    std::array<double, capacity> copy{};
    size_t n;
    {
        std::lock_guard lock(guard);
        n = count;
        std::copy_n(frames.begin(), n, copy.begin());
    }
    if (!n) return {};
    std::sort(copy.begin(), copy.begin() + n);
    const size_t rank = (99 * n + 99) / 100;
    return {static_cast<uint32_t>(n),
            std::accumulate(copy.begin(), copy.begin() + n, 0.0) / n,
            copy[rank - 1], copy[n - 1]};
}
