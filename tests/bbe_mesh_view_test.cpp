#include "platform/bbe_mesh_view.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace osmium::bbe;

namespace {
alignas(16) std::array<std::byte, 0x10000> fake_tessellator{};

constexpr std::uintptr_t kPositions = 0x1000;
constexpr std::uintptr_t kNormals = 0x3000;
constexpr std::uintptr_t kColors = 0x4000;
constexpr std::uintptr_t kPbr = 0x5000;
constexpr std::uintptr_t kUv0 = 0x6000;
constexpr std::uintptr_t kUv1 = 0x7000;
constexpr std::uintptr_t kUv2 = 0x8000;

void set_header(std::size_t offset, std::uintptr_t begin, std::size_t bytes, std::size_t capacity_bytes) {
    NativeVectorHeader header{};
    const auto base = reinterpret_cast<std::uintptr_t>(fake_tessellator.data());
    header.begin = base + begin;
    header.end = header.begin + bytes;
    header.capacity = header.begin + capacity_bytes;
    std::memcpy(fake_tessellator.data() + offset, &header, sizeof(header));
}

void set_counts(std::size_t vertices, bool colors, bool normals, bool pbr) {
    set_header(NativeMeshLayout::positions, kPositions, vertices * sizeof(Vec3), 256 * sizeof(Vec3));
    set_header(NativeMeshLayout::colors, kColors, (colors ? vertices : 0) * sizeof(std::uint32_t),
               256 * sizeof(std::uint32_t));
    set_header(NativeMeshLayout::normals, kNormals, (normals ? vertices : 0) * sizeof(float) * 4,
               256 * sizeof(float) * 4);
    for (std::size_t channel = 0; channel < NativeMeshLayout::texture_uv_channels; ++channel) {
        const std::uintptr_t offsets[] = {kUv0, kUv1, kUv2};
        set_header(NativeMeshLayout::texture_uv0 + channel * NativeMeshLayout::texture_uv_stride,
                   offsets[channel],
                   (channel == 0 ? vertices : 0) * sizeof(float) * 2,
                   256 * sizeof(float) * 2);
    }
    set_header(NativeMeshLayout::pbr_indices, kPbr, (pbr ? vertices : 0) * sizeof(std::uint16_t),
               256 * sizeof(std::uint16_t));
}

void set_test_vertices(std::size_t vertices) {
    auto* positions = reinterpret_cast<Vec3*>(fake_tessellator.data() + kPositions);
    auto* uv0 = reinterpret_cast<std::array<float, 2>*>(fake_tessellator.data() + kUv0);
    for (std::size_t i = 0; i < vertices; ++i) {
        positions[i] = {static_cast<float>(i), 2.0f, 3.0f};
        uv0[i] = {0.25f, 0.5f};
    }
}
}

int main() {
    const Vec3 transform_offset{2.5f, -3.0f, 0.75f};
    std::memcpy(fake_tessellator.data() + NativeMeshLayout::post_transform_offset,
                &transform_offset, sizeof(transform_offset));
    set_counts(8, true, true, true);
    set_test_vertices(8);
    NativeMeshView view(fake_tessellator.data());
    const auto before = view.snapshot();
    assert(before.valid);
    assert(before.counts.positions == 8);
    assert(before.counts.colors == 8);
    assert(before.counts.normals == 8);
    assert(before.counts.texture_uvs[0] == 8);
    assert(before.counts.texture_uvs[1] == 0);
    assert(before.counts.texture_uvs[2] == 0);
    assert(before.counts.pbr_indices == 8);
    assert(before.transform_offset_valid);
    assert(before.post_transform_offset.x == 2.5f);
    assert(before.post_transform_offset.y == -3.0f);
    assert(before.post_transform_offset.z == 0.75f);
    assert(mesh_positions(before).size() == 8);
    assert(mesh_uvs(before).size() == 8);
    assert(mesh_positions(before)[3].x == 3.0f);
    assert(mesh_uvs(before)[2][1] == 0.5f);

    set_counts(20, true, true, true);
    set_test_vertices(20);
    const auto after = view.snapshot();
    assert(after.valid);
    EmittedMeshRange range{};
    assert(validate_mesh_append(before, after, range) == MeshAppendStatus::Ok);
    assert(range.first_vertex == 8 && range.vertex_count == 12 && range.quad_count == 3);
    assert(range.colors_parallel && range.normals_parallel && range.pbr_parallel);
    assert(mesh_positions(after).size() == 20);
    assert(mesh_positions(after).data()[range.first_vertex].x == 8.0f);

    set_counts(19, true, true, true);
    auto broken = view.snapshot();
    assert(validate_mesh_append(before, broken, range) == MeshAppendStatus::IncompleteQuad);

    set_counts(20, true, true, true);
    set_header(NativeMeshLayout::texture_uv0, kUv0, 19 * sizeof(float) * 2, 256 * sizeof(float) * 2);
    broken = view.snapshot();
    assert(validate_mesh_append(before, broken, range) == MeshAppendStatus::UvPositionMismatch);

    set_counts(20, false, false, false);
    const auto sparse_before = view.snapshot();
    set_counts(32, false, false, false);
    const auto sparse_after = view.snapshot();
    assert(validate_mesh_append(sparse_before, sparse_after, range) == MeshAppendStatus::Ok);
    assert(!range.colors_parallel && !range.normals_parallel && !range.pbr_parallel);

    NativeMeshSnapshot invalid{};
    assert(validate_mesh_append(invalid, after, range) == MeshAppendStatus::InvalidSnapshot);
}
