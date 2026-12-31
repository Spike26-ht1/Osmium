#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace osmium::block_entity_capture {

enum class DrawApi : uint8_t {
    Elements = 1,
    Arrays = 2,
    RangeElements = 3,
    ElementsInstanced = 4,
    ArraysInstanced = 5
};

struct Site {
    uintptr_t return_pc = 0;
    DrawApi api = DrawApi::Elements;
    uint32_t mode = 0;
    uint32_t index_type = 0;
    uint64_t calls = 0;
    uint64_t elements = 0;
    uint64_t instances = 0;
};

template <std::size_t SiteCapacity = 8>
class Capture {
    static_assert(SiteCapacity > 0);

    static constexpr uint64_t add_saturated(uint64_t a, uint64_t b) {
        return b > std::numeric_limits<uint64_t>::max() - a
            ? std::numeric_limits<uint64_t>::max() : a + b;
    }

public:
    bool record(uintptr_t return_pc, DrawApi api, uint32_t mode,
                uint32_t index_type, int64_t elements, int64_t instances = 1) {
        if (!return_pc || elements <= 0 || instances <= 0) return false;

        const bool indexed = api == DrawApi::Elements ||
                             api == DrawApi::RangeElements ||
                             api == DrawApi::ElementsInstanced;
        const bool arrays = api == DrawApi::Arrays ||
                            api == DrawApi::ArraysInstanced;
        if (!indexed && !arrays) return false;

        const auto count = static_cast<uint64_t>(elements);
        const auto instance_count = static_cast<uint64_t>(instances);
        if (count > std::numeric_limits<uint64_t>::max() / instance_count) return false;
        const auto total = count * instance_count;

        draw_calls_ = add_saturated(draw_calls_, 1);
        instances_ = add_saturated(instances_, instance_count);
        if (indexed) {
            indexed_calls_ = add_saturated(indexed_calls_, 1);
            index_count_ = add_saturated(index_count_, total);
        } else {
            array_calls_ = add_saturated(array_calls_, 1);
            vertex_count_ = add_saturated(vertex_count_, total);
        }

        for (std::size_t i = 0; i < site_used_; ++i) {
            auto& site = sites_[i];
            if (site.return_pc == return_pc && site.api == api &&
                site.mode == mode && site.index_type == index_type) {
                site.calls = add_saturated(site.calls, 1);
                site.elements = add_saturated(site.elements, total);
                site.instances = add_saturated(site.instances, instance_count);
                return true;
            }
        }

        if (site_used_ == SiteCapacity) {
            site_overflow_ = add_saturated(site_overflow_, 1);
            return true;
        }

        sites_[site_used_++] = Site{return_pc, api, mode, index_type, 1, total, instance_count};
        return true;
    }

    uint64_t draw_calls() const { return draw_calls_; }
    uint64_t indexed_calls() const { return indexed_calls_; }
    uint64_t array_calls() const { return array_calls_; }
    uint64_t index_count() const { return index_count_; }
    uint64_t vertex_count() const { return vertex_count_; }
    uint64_t instances() const { return instances_; }
    uint64_t site_overflow() const { return site_overflow_; }
    std::size_t site_count() const { return site_used_; }
    const Site* site(std::size_t index) const {
        return index < site_used_ ? &sites_[index] : nullptr;
    }

private:
    std::array<Site, SiteCapacity> sites_{};
    std::size_t site_used_ = 0;
    uint64_t draw_calls_ = 0;
    uint64_t indexed_calls_ = 0;
    uint64_t array_calls_ = 0;
    uint64_t index_count_ = 0;
    uint64_t vertex_count_ = 0;
    uint64_t instances_ = 0;
    uint64_t site_overflow_ = 0;
};

} // namespace osmium::block_entity_capture
