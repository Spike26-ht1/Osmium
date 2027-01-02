#pragma once

#include "bbe_chest_model.hpp"
#include "bbe_chest_uv.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace osmium::bbe {

struct BlockPos {
    std::int32_t x;
    std::int32_t y;
    std::int32_t z;
};

struct Aabb {
    Vec3 min;
    Vec3 max;
};

inline bool valid_aabb(const Aabb& box) noexcept {
    const float values[] = {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z};
    for (float value : values)
        if (!std::isfinite(value)) return false;
    return box.min.x < box.max.x && box.min.y < box.max.y && box.min.z < box.max.z;
}

inline bool chest_cuboid_aabb(const Cuboid& cuboid, ChestFacing facing, Aabb& output) noexcept {
    if (!valid_cuboid(cuboid)) return false;

    const float xs[] = {cuboid.min.x, cuboid.max.x};
    const float ys[] = {cuboid.min.y, cuboid.max.y};
    const float zs[] = {cuboid.min.z, cuboid.max.z};
    Aabb candidate{{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};

    for (float x : xs) {
        for (float y : ys) {
            for (float z : zs) {
                const Vec3 p = chest_model_to_block({x, y, z}, facing);
                candidate.min.x = std::min(candidate.min.x, p.x);
                candidate.min.y = std::min(candidate.min.y, p.y);
                candidate.min.z = std::min(candidate.min.z, p.z);
                candidate.max.x = std::max(candidate.max.x, p.x);
                candidate.max.y = std::max(candidate.max.y, p.y);
                candidate.max.z = std::max(candidate.max.z, p.z);
            }
        }
    }

    if (!valid_aabb(candidate)) return false;
    output = candidate;
    return true;
}


// Verified against Bedrock 26.71 ARM64 Build ID
// fe42af0577971740c92ff18cd32978ef4287d824.
// The native getter at 0xA00FA8C and its call sites use these fields.
struct CurrentShapeLayout {
    static constexpr std::size_t bounds = 0x5F0; // six floats: min[3], max[3]
    static constexpr std::size_t enabled = 0x608; // bool
    static constexpr std::size_t block = 0x610; // Block const*
    static constexpr std::size_t position = 0x618; // BlockPos (three int32)
    static constexpr std::size_t position_size = sizeof(BlockPos);
};

class CurrentShapeScope {
public:
    explicit CurrentShapeScope(void* block_tessellator) noexcept
        : owner_(block_tessellator) {
        if (!owner_) return;
        const auto* bytes = static_cast<const std::byte*>(owner_);
        std::memcpy(old_bounds_.data(), bytes + CurrentShapeLayout::bounds, old_bounds_.size());
        std::memcpy(&old_enabled_, bytes + CurrentShapeLayout::enabled, sizeof(old_enabled_));
        std::memcpy(&old_block_, bytes + CurrentShapeLayout::block, sizeof(old_block_));
        std::memcpy(old_position_.data(), bytes + CurrentShapeLayout::position, old_position_.size());
        valid_ = true;
    }

    ~CurrentShapeScope() {
        if (!valid_) return;
        auto* bytes = static_cast<std::byte*>(owner_);
        std::memcpy(bytes + CurrentShapeLayout::bounds, old_bounds_.data(), old_bounds_.size());
        std::memcpy(bytes + CurrentShapeLayout::enabled, &old_enabled_, sizeof(old_enabled_));
        std::memcpy(bytes + CurrentShapeLayout::block, &old_block_, sizeof(old_block_));
        std::memcpy(bytes + CurrentShapeLayout::position, old_position_.data(), old_position_.size());
    }

    CurrentShapeScope(const CurrentShapeScope&) = delete;
    CurrentShapeScope& operator=(const CurrentShapeScope&) = delete;

    bool select(const Aabb& bounds, const void* block, const BlockPos& position) noexcept {
        if (!valid_ || !block || !valid_aabb(bounds)) return false;
        auto* bytes = static_cast<std::byte*>(owner_);
        const std::uint8_t enabled = 1;
        std::memcpy(bytes + CurrentShapeLayout::bounds, &bounds, sizeof(bounds));
        std::memcpy(bytes + CurrentShapeLayout::block, &block, sizeof(block));
        std::memcpy(bytes + CurrentShapeLayout::position, &position, sizeof(position));
        std::memcpy(bytes + CurrentShapeLayout::enabled, &enabled, sizeof(enabled));
        selected_ = true;
        return true;
    }

    bool selected() const noexcept { return selected_; }

private:
    void* owner_ = nullptr;
    std::array<std::byte, sizeof(Aabb)> old_bounds_{};
    std::uint8_t old_enabled_ = 0;
    const void* old_block_ = nullptr;
    std::array<std::byte, CurrentShapeLayout::position_size> old_position_{};
    bool valid_ = false;
    bool selected_ = false;
};

// This matches the native BlockTessellator::tessellateBlockInWorld call at
// 0xA00FC14: (this, Tessellator&, Block const&, BlockPos const&, faceMask,
// optional). It is deliberately separate from tessellateInWorld.
using NativeTessellateBlockFn = bool (*)(
    void* block_tessellator,
    void* tessellator,
    const void* block,
    const BlockPos* position,
    std::uint32_t face_mask,
    const void* optional
);

class NativeEmitter {
public:
    explicit NativeEmitter(NativeTessellateBlockFn function) noexcept : function_(function) {}

    bool emit(void* block_tessellator,
              void* tessellator,
              const void* block,
              const BlockPos& position,
              const Aabb& bounds,
              std::uint32_t face_mask = 0x3fu) const {
        if (!function_ || !block_tessellator || !tessellator || !block
            || face_mask == 0 || (face_mask & ~0x3fu) != 0 || !valid_aabb(bounds))
            return false;

        CurrentShapeScope shape(block_tessellator);
        if (!shape.select(bounds, block, position)) return false;
        // The native call is synchronous; the position reference stays alive
        // until it returns. ShapeScope restores every overwritten field.
        return function_(block_tessellator, tessellator, block, &position, face_mask, nullptr);
    }

    bool emit_chest_part(void* block_tessellator,
                          void* tessellator,
                          const void* block,
                          const BlockPos& position,
                          const Model& model,
                          std::size_t part_index,
                          ChestFacing facing,
                          std::uint32_t face_mask = 0x3fu) const {
        if (!valid_model(model) || part_index >= model.count) return false;
        Aabb bounds{};
        if (!chest_cuboid_aabb(model.cuboids[part_index], facing, bounds)) return false;
        return emit(block_tessellator, tessellator, block, position, bounds, face_mask);
    }

private:
    NativeTessellateBlockFn function_ = nullptr;
};

} // namespace osmium::bbe
