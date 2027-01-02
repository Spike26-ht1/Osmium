#pragma once

#include "bbe_mesh_view.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace osmium::bbe {

// Transactional tail rollback for Bedrock's vector-backed Tessellator streams.
// It restores logical sizes, not allocations: if native vector growth moved a
// stream, the new begin/capacity remain valid and only its end pointer moves.
class NativeMeshTransaction {
public:
    explicit NativeMeshTransaction(void* tessellator) noexcept
        : tessellator_(tessellator), before_(NativeMeshView(tessellator).snapshot()) {}

    ~NativeMeshTransaction() {
        if (active_ && !committed_) (void)rollback();
    }

    NativeMeshTransaction(const NativeMeshTransaction&) = delete;
    NativeMeshTransaction& operator=(const NativeMeshTransaction&) = delete;

    bool valid() const noexcept { return tessellator_ != nullptr && before_.valid; }
    const NativeMeshSnapshot& before() const noexcept { return before_; }

    void commit() noexcept {
        committed_ = true;
        active_ = false;
    }

    bool rollback() noexcept {
        if (!valid() || committed_) return false;
        if (!active_) return rolled_back_;

        struct Entry {
            std::size_t offset;
            std::size_t element_size;
            std::size_t count;
            NativeVectorHeader header;
        };
        std::array<Entry, 7> entries{{
            {NativeMeshLayout::positions, sizeof(Vec3), before_.counts.positions, {}},
            {NativeMeshLayout::normals, sizeof(std::array<float, 4>), before_.counts.normals, {}},
            {NativeMeshLayout::colors, sizeof(std::uint32_t), before_.counts.colors, {}},
            {NativeMeshLayout::pbr_indices, sizeof(std::uint16_t), before_.counts.pbr_indices, {}},
            {NativeMeshLayout::texture_uv0, sizeof(std::array<float, 2>), before_.counts.texture_uvs[0], {}},
            {NativeMeshLayout::texture_uv0 + NativeMeshLayout::texture_uv_stride,
             sizeof(std::array<float, 2>), before_.counts.texture_uvs[1], {}},
            {NativeMeshLayout::texture_uv0 + 2 * NativeMeshLayout::texture_uv_stride,
             sizeof(std::array<float, 2>), before_.counts.texture_uvs[2], {}},
        }};

        auto* bytes = static_cast<std::byte*>(tessellator_);
        for (auto& entry : entries) {
            if (!detail::read_vector_header(tessellator_, entry.offset, entry.header)) return false;
            const auto& header = entry.header;
            if (header.begin == 0) {
                if (entry.count != 0) return false;
                continue;
            }
            const auto used_bytes = header.end - header.begin;
            const auto capacity_bytes = header.capacity - header.begin;
            if ((used_bytes % entry.element_size) != 0
                || (capacity_bytes % entry.element_size) != 0
                || used_bytes > capacity_bytes
                || entry.count > capacity_bytes / entry.element_size)
                return false;
        }

        // All streams have been checked. Resize only the end pointer, after
        // any native growth/reallocation, leaving capacity and allocation intact.
        for (const auto& entry : entries) {
            if (entry.header.begin == 0) continue;
            const std::uintptr_t restored_end =
                entry.header.begin + entry.count * entry.element_size;
            std::memcpy(bytes + entry.offset + sizeof(std::uintptr_t),
                        &restored_end, sizeof(restored_end));
        }

        const auto after = NativeMeshView(tessellator_).snapshot();
        if (!after.valid || after.counts.positions != before_.counts.positions
            || after.counts.normals != before_.counts.normals
            || after.counts.colors != before_.counts.colors
            || after.counts.pbr_indices != before_.counts.pbr_indices
            || after.counts.texture_uvs != before_.counts.texture_uvs)
            return false;

        active_ = false;
        rolled_back_ = true;
        return true;
    }

private:
    void* tessellator_ = nullptr;
    NativeMeshSnapshot before_{};
    bool active_ = true;
    bool committed_ = false;
    bool rolled_back_ = false;
};

} // namespace osmium::bbe
