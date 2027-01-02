#pragma once

#include "bbe_chest_model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <span>

namespace osmium::bbe {

// Absolute offsets from Tessellator in Bedrock 26.71 ARM64.
// Vertex-writer disassembly at 0xA1EE040 confirms element widths and
// append sites; the base vector fields agree with BedrockTools MeshData.
struct NativeMeshLayout {
    static constexpr std::size_t positions = 0x10; // Vec3, 12 bytes
    static constexpr std::size_t normals = 0x28; // Vec4, 16 bytes
    static constexpr std::size_t colors = 0x70; // uint32, 4 bytes
    static constexpr std::size_t pbr_indices = 0x88; // uint16, 2 bytes
    static constexpr std::size_t texture_uv0 = 0xA0; // Vec2, 8 bytes
    static constexpr std::size_t texture_uv_stride = 0x18; // vector header
    static constexpr std::size_t texture_uv_channels = 3;
    static constexpr std::size_t post_transform_offset = 0x1CC;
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

struct NativeMeshStreams {
    const Vec3* positions = nullptr;
    const std::array<float, 4>* normals = nullptr;
    const std::uint32_t* colors = nullptr;
    std::array<const std::array<float, 2>*, NativeMeshLayout::texture_uv_channels> texture_uvs{};
    const std::uint16_t* pbr_indices = nullptr;
};

struct NativeMeshSnapshot {
    NativeMeshCounts counts{};
    NativeMeshStreams streams{};
    Vec3 post_transform_offset{};
    bool transform_offset_valid = false;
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

inline bool read_vector_header(const void* tessellator, std::size_t offset,
                               NativeVectorHeader& output) noexcept {
    if (!tessellator) return false;
    std::memcpy(&output, static_cast<const std::byte*>(tessellator) + offset, sizeof(output));
    const bool all_null = output.begin == 0 && output.end == 0 && output.capacity == 0;
    if (all_null) return true;
    if (output.begin == 0 || output.end == 0 || output.capacity == 0) return false;
    if (output.begin > output.end || output.end > output.capacity) return false;
    return true;
}

template <typename T>
inline bool read_vector(const void* tessellator, std::size_t offset,
                        const T*& data, std::size_t& count) noexcept {
    NativeVectorHeader header{};
    if (!read_vector_header(tessellator, offset, header)) return false;
    if (header.begin == 0) {
        data = nullptr;
        count = 0;
        return true;
    }

    const auto used_bytes = header.end - header.begin;
    const auto capacity_bytes = header.capacity - header.begin;
    if ((used_bytes % sizeof(T)) != 0 || (capacity_bytes % sizeof(T)) != 0
        || (header.begin % alignof(T)) != 0)
        return false;

    const auto used = static_cast<std::size_t>(used_bytes);
    if (used > capacity_bytes || used / sizeof(T) > static_cast<std::size_t>(-1) / sizeof(T))
        return false;

    data = reinterpret_cast<const T*>(header.begin);
    count = used / sizeof(T);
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
        auto& streams = result.streams;
        if (!detail::read_vector(tessellator_, NativeMeshLayout::positions,
                                 streams.positions, counts.positions)
            || !detail::read_vector(tessellator_, NativeMeshLayout::normals,
                                    streams.normals, counts.normals)
            || !detail::read_vector(tessellator_, NativeMeshLayout::colors,
                                    streams.colors, counts.colors)
            || !detail::read_vector(tessellator_, NativeMeshLayout::pbr_indices,
                                    streams.pbr_indices, counts.pbr_indices))
            return result;

        for (std::size_t channel = 0; channel < NativeMeshLayout::texture_uv_channels; ++channel) {
            if (!detail::read_vector(
                    tessellator_,
                    NativeMeshLayout::texture_uv0 + channel * NativeMeshLayout::texture_uv_stride,
                    streams.texture_uvs[channel], counts.texture_uvs[channel]))
                return result;
        }
        std::memcpy(&result.post_transform_offset,
                    static_cast<const std::byte*>(tessellator_) + NativeMeshLayout::post_transform_offset,
                    sizeof(result.post_transform_offset));
        result.transform_offset_valid =
            std::isfinite(result.post_transform_offset.x)
            && std::isfinite(result.post_transform_offset.y)
            && std::isfinite(result.post_transform_offset.z);
        result.valid = true;
        return result;
    }

private:
    const void* tessellator_ = nullptr;
};

inline std::span<const Vec3> mesh_positions(const NativeMeshSnapshot& mesh) noexcept {
    if (!mesh.valid || (!mesh.streams.positions && mesh.counts.positions != 0)) return {};
    return {mesh.streams.positions, mesh.counts.positions};
}

inline std::span<const std::array<float, 2>> mesh_uvs(const NativeMeshSnapshot& mesh,
                                                      std::size_t channel = 0) noexcept {
    if (!mesh.valid || channel >= NativeMeshLayout::texture_uv_channels
        || (!mesh.streams.texture_uvs[channel] && mesh.counts.texture_uvs[channel] != 0))
        return {};
    return {mesh.streams.texture_uvs[channel], mesh.counts.texture_uvs[channel]};
}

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
    if (b.texture_uvs[0] != b.positions || a.texture_uvs[0] != a.positions)
        return MeshAppendStatus::UvPositionMismatch;

    const bool colors_parallel = a.colors == a.positions;
    const bool normals_parallel = a.normals == a.positions;
    const bool pbr_parallel = a.pbr_indices == a.positions;
    const bool colors_consistent = b.colors == 0 || b.colors == b.positions;
    const bool normals_consistent = b.normals == 0 || b.normals == b.positions;
    const bool pbr_consistent = b.pbr_indices == 0 || b.pbr_indices == b.positions;
    const bool colors_after_consistent = a.colors == 0 || colors_parallel;
    const bool normals_after_consistent = a.normals == 0 || normals_parallel;
    const bool pbr_after_consistent = a.pbr_indices == 0 || pbr_parallel;
    if (!colors_consistent || !normals_consistent || !pbr_consistent
        || !colors_after_consistent || !normals_after_consistent || !pbr_after_consistent)
        return MeshAppendStatus::ParallelChannelMismatch;

    range = {b.positions, vertices, vertices / 4, colors_parallel, normals_parallel, pbr_parallel};
    return MeshAppendStatus::Ok;
}

} // namespace osmium::bbe
