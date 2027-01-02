#include "platform/bbe_mesh_view.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace osmium::bbe;

namespace {
alignas(16) std::array<std::byte, 0x140> fake_tessellator{};

void set_header(std::size_t offset, std::size_t bytes, std::size_t capacity_bytes) {
    NativeVectorHeader header{};
    const auto base = reinterpret_cast<std::uintptr_t>(fake_tessellator.data() + 0x120);
    header.begin = base;
    header.end = base + bytes;
    header.capacity = base + capacity_bytes;
    std::memcpy(fake_tessellator.data() + offset, &header, sizeof(header));
}

void set_counts(std::size_t vertices, bool colors, bool normals, bool pbr) {
    set_header(NativeMeshLayout::positions, vertices * sizeof(Vec3), 256 * sizeof(Vec3));
    set_header(NativeMeshLayout::colors, (colors ? vertices : 0) * sizeof(std::uint32_t),
               256 * sizeof(std::uint32_t));
    set_header(NativeMeshLayout::normals, (normals ? vertices : 0) * sizeof(float) * 4,
               256 * sizeof(float) * 4);
    for (std::size_t channel = 0; channel < NativeMeshLayout::texture_uv_channels; ++channel)
        set_header(NativeMeshLayout::texture_uv0 + channel * NativeMeshLayout::texture_uv_stride,
                   (channel == 0 ? vertices : 0) * sizeof(float) * 2,
                   256 * sizeof(float) * 2);
    set_header(NativeMeshLayout::pbr_indices, (pbr ? vertices : 0) * sizeof(std::uint16_t),
               256 * sizeof(std::uint16_t));
}
}

int main() {
    set_counts(8, true, true, true);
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

    set_counts(20, true, true, true);
    const auto after = view.snapshot();
    assert(after.valid);
    EmittedMeshRange range{};
    assert(validate_mesh_append(before, after, range) == MeshAppendStatus::Ok);
    assert(range.first_vertex == 8 && range.vertex_count == 12 && range.quad_count == 3);
    assert(range.colors_parallel && range.normals_parallel && range.pbr_parallel);

    set_counts(19, true, true, true);
    auto broken = view.snapshot();
    assert(validate_mesh_append(before, broken, range) == MeshAppendStatus::IncompleteQuad);

    set_counts(20, true, true, true);
    set_header(NativeMeshLayout::texture_uv0, 19 * sizeof(float) * 2, 256 * sizeof(float) * 2);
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
