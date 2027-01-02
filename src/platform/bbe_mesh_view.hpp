#pragma once

#include "bbe_chest_model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace osmium::bbe {

// The Android 26.71 Tessellator owns MeshData inline at +0x8. These are
// absolute offsets from Tessellator, derived from the ARM64 vertex writer
// (0xA1EE040) and checked against the MeshData SDK layout.
struct NativeMeshLayout {
    static constexpr std::size_t positions = 0x10; // MeshData + 0x08, Vec3
    static constexpr std::size_t colors = 0x70; // MeshData + 0x68, uint32
    static constexpr std::size_t normals = 0x88; // MeshData + 0x80, Vec4
    static constexpr std::size_t texture_uv0 = 0xA0; // MeshData + 0x98, Vec2[0]
    static constexpr std::size_t texture_uv_stride = 0x18; // three vector headers
    static constexpr std::size_t texture_uv_channels = 3;
    static constexpr std::size_t pbr_indices = 0xE8; // MeshData + 0xE0, uint16
};

struct NativeVectorHeader {
    std::uintptr_t begin = 0;
    std::uintptr_t end = 0;
    std::uintptr_t capacity = 0;
};

struct NativeMeshCounts {
    std::size_t positions = 0;
    std::size_t colors = 0;
    std::size_t normals = 0;
    std::array<std::size_t, NativeMeshLayout::texture_uv_channels> texture_uvs{};
    std::size_t pbr_indices = 0;
};

struct NativeMeshSnapshot {
    NativeMeshCounts counts{};
    bool valid = false;
};

enum class MeshAppendStatus : std::uint8_t {
    Ok,
    InvalidSnapshot,
    ShrunkChannel,
    IncompleteQuad,
    UvPositionMismatch,
    ParallelChannelMismatch
};

struct EmittedMeshRange {
    std::size_t first_vertex = 0;
    std::size_t vertex_count = 0;
    std::size_t quad_count = 0;
    bool colors_parallel = false;
    bool normals_parallel = false;
    bool pbr_parallel = false;
};

namespace detail {

inline bool read_vector_header(const void* tessellator,
                               std::size_t offset,
                               NativeVectorHeader& output) noexcept {
    if (!tessellator) return false;
    std::memcpy(&output, static_cast<const std::byte*>(tessellator) + offset, sizeof(output));
    if (output.begin == 0 || output.end == 0 || output.capacity == 0)
        return output.begin == 0 && output.end == 0 && output.capacity == 0;
    return output.begin <= output.end && output.end <= output.capacity;
}

template <typename T>
inline bool vector_count(const void* tessellator, std::size_t offset, std::size_t& count) noexcept {
    NativeVectorHeader header{};
    if (!read_vector_header(tessellator, offset, header)) return false;
    if (header.begin == 0) {
        count = 0;
        return true;
    }
    const std::uintptr_t bytes = header.end - header.begin;
    if (bytes % sizeof(T) != 0) return false;
    count = static_cast<std::size_t>(bytes / sizeof(T));
    return true;
}

} // namespace detail

class NativeMeshView {
public:
    explicit NativeMeshView(const void* tessellator) noexcept : tessellator_(tessellator) {}

    NativeMeshSnapshot snapshot() const noexcept {
        NativeMeshSnapshot result{};
        if (!tessellator_) return result;

        auto& counts = result.counts;
        if (!detail::vector_count<Vec3>(tessellator_, NativeMeshLayout::positions, counts.positions)
            || !detail::vector_count<std::uint32_t>(tessellator_, NativeMeshLayout::colors, counts.colors)
            || !detail::vector_count<std::array<float, 4>>(tessellator_, NativeMeshLayout::normals, counts.normals)
            || !detail::vector_count<std::uint16_t>(tessellator_, NativeMeshLayout::pbr_indices, counts.pbr_indices))
            return result;

        for (std::size_t channel = 0; channel < NativeMeshLayout::texture_uv_channels; ++channel) {
            if (!detail::vector_count<std::array<float, 2>>(
                    tessellator_, NativeMeshLayout::texture_uv0 + channel * NativeMeshLayout::texture_uv_stride,
                    counts.texture_uvs[channel]))
                return result;
        }
        result.valid = true;
        return result;
    }

private:
    const void* tessellator_ = nullptr;
};

inline MeshAppendStatus validate_mesh_append(const NativeMeshSnapshot& before,
                                              const NativeMeshSnapshot& after,
                                              EmittedMeshRange& range) noexcept {
    if (!before.valid || !after.valid) return MeshAppendStatus::InvalidSnapshot;

    const auto& b = before.counts;
    const auto& a = after.counts;
    if (a.positions < b.positions || a.colors < b.colors || a.normals < b.normals
        || a.pbr_indices < b.pbr_indices)
        return MeshAppendStatus::ShrunkChannel;
    for (std::size_t i = 0; i < a.texture_uvs.size(); ++i)
        if (a.texture_uvs[i] < b.texture_uvs[i]) return MeshAppendStatus::ShrunkChannel;

    const std::size_t vertices = a.positions - b.positions;
    if (vertices == 0 || (vertices % 4) != 0) return MeshAppendStatus::IncompleteQuad;
    if (a.texture_uvs[0] != a.positions) return MeshAppendStatus::UvPositionMismatch;

    const bool colors_parallel = b.colors == b.positions;
    const bool normals_parallel = b.normals == b.positions;
    const bool pbr_parallel = b.pbr_indices == b.positions;
    if ((colors_parallel && a.colors != a.positions)
        || (normals_parallel && a.normals != a.positions)
        || (pbr_parallel && a.pbr_indices != a.positions))
        return MeshAppendStatus::ParallelChannelMismatch;

    range = {b.positions, vertices, vertices / 4, colors_parallel, normals_parallel, pbr_parallel};
    return MeshAppendStatus::Ok;
}

} // namespace osmium::bbe
