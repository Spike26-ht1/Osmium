#include "platform/bbe_mesh_transaction.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace osmium::bbe;

namespace {
alignas(16) std::array<std::byte, 0x14000> fake_tessellator{};
constexpr std::uintptr_t kPositions = 0x1000;
constexpr std::uintptr_t kNormals = 0x3000;
constexpr std::uintptr_t kColors = 0x4000;
constexpr std::uintptr_t kPbr = 0x5000;
constexpr std::uintptr_t kUv0 = 0x6000;
constexpr std::uintptr_t kUv1 = 0x7000;
constexpr std::uintptr_t kUv2 = 0x8000;
constexpr std::uintptr_t kMovedPositions = 0x9000;
constexpr std::uintptr_t kMovedNormals = 0xB000;
constexpr std::uintptr_t kMovedColors = 0xC000;
constexpr std::uintptr_t kMovedPbr = 0xD000;
constexpr std::uintptr_t kMovedUv0 = 0xE000;
constexpr std::uintptr_t kMovedUv1 = 0xF000;
constexpr std::uintptr_t kMovedUv2 = 0x10000;

void set_header(std::size_t offset, std::uintptr_t begin, std::size_t count,
                std::size_t element_size, std::size_t capacity_count) {
    NativeVectorHeader header{};
    const auto base = reinterpret_cast<std::uintptr_t>(fake_tessellator.data());
    header.begin = base + begin;
    header.end = header.begin + count * element_size;
    header.capacity = header.begin + capacity_count * element_size;
    std::memcpy(fake_tessellator.data() + offset, &header, sizeof(header));
}

void set_all(std::size_t count, bool moved) {
    const std::uintptr_t p[] = {kPositions,kNormals,kColors,kPbr,kUv0,kUv1,kUv2};
    const std::uintptr_t q[] = {kMovedPositions,kMovedNormals,kMovedColors,kMovedPbr,
                                kMovedUv0,kMovedUv1,kMovedUv2};
    const std::size_t offsets[] = {
        NativeMeshLayout::positions, NativeMeshLayout::normals, NativeMeshLayout::colors,
        NativeMeshLayout::pbr_indices, NativeMeshLayout::texture_uv0,
        NativeMeshLayout::texture_uv0 + NativeMeshLayout::texture_uv_stride,
        NativeMeshLayout::texture_uv0 + 2 * NativeMeshLayout::texture_uv_stride
    };
    const std::size_t sizes[] = {sizeof(Vec3),sizeof(std::array<float,4>),sizeof(std::uint32_t),
                                 sizeof(std::uint16_t),sizeof(std::array<float,2>),
                                 sizeof(std::array<float,2>),sizeof(std::array<float,2>)};
    for (std::size_t i=0;i<7;++i) set_header(offsets[i], moved?q[i]:p[i], count, sizes[i], 64);
}

NativeVectorHeader read_header(std::size_t offset) {
    NativeVectorHeader header{};
    std::memcpy(&header, fake_tessellator.data()+offset, sizeof(header));
    return header;
}
}

int main() {
    set_all(8, false);
    NativeMeshTransaction transaction(fake_tessellator.data());
    assert(transaction.valid());
    assert(transaction.before().counts.positions == 8);

    // Simulate the native std::vectors growing and relocating their allocations.
    set_all(20, true);
    assert(transaction.rollback());
    const auto after = NativeMeshView(fake_tessellator.data()).snapshot();
    assert(after.valid);
    assert(after.counts.positions == 8 && after.counts.normals == 8);
    assert(after.counts.colors == 8 && after.counts.pbr_indices == 8);
    assert(after.counts.texture_uvs[0] == 8);
    assert(after.counts.texture_uvs[1] == 8);
    assert(after.counts.texture_uvs[2] == 8);
    for (std::size_t i=0;i<7;++i) {
        const std::size_t offsets[] = {
            NativeMeshLayout::positions, NativeMeshLayout::normals, NativeMeshLayout::colors,
            NativeMeshLayout::pbr_indices, NativeMeshLayout::texture_uv0,
            NativeMeshLayout::texture_uv0 + NativeMeshLayout::texture_uv_stride,
            NativeMeshLayout::texture_uv0 + 2 * NativeMeshLayout::texture_uv_stride
        };
        const auto header = read_header(offsets[i]);
        assert(header.end - header.begin == 8 * (i==0?sizeof(Vec3):
            i==1?sizeof(std::array<float,4>):i==2?sizeof(std::uint32_t):
            i==3?sizeof(std::uint16_t):sizeof(std::array<float,2>)));
        assert(header.capacity - header.begin >= header.end - header.begin);
    }

    set_all(4, false);
    {
        NativeMeshTransaction automatic(fake_tessellator.data());
        assert(automatic.valid());
        set_all(12, true);
    }
    const auto auto_after = NativeMeshView(fake_tessellator.data()).snapshot();
    assert(auto_after.valid && auto_after.counts.positions == 4);
    assert(auto_after.counts.texture_uvs[0] == 4);

    set_all(4, false);
    {
        NativeMeshTransaction committed(fake_tessellator.data());
        assert(committed.valid());
        set_all(12, true);
        committed.commit();
    }
    const auto committed_after = NativeMeshView(fake_tessellator.data()).snapshot();
    assert(committed_after.valid && committed_after.counts.positions == 12);
    assert(committed_after.counts.texture_uvs[0] == 12);

    set_all(8, false);
    NativeMeshTransaction invalid(fake_tessellator.data());
    assert(invalid.valid());
    auto bad = read_header(NativeMeshLayout::positions);
    bad.capacity = bad.begin + 4 * sizeof(Vec3);
    std::memcpy(fake_tessellator.data()+NativeMeshLayout::positions, &bad, sizeof(bad));
    assert(!invalid.rollback());
}
