#include "platform/bbe_native_emitter.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace osmium::bbe;

namespace {
alignas(16) std::array<std::byte, 0x640> fake_tessellator{};
int fake_tessellator_stream = 0;
int fake_block = 0;
bool native_called = false;

void write_old_state() {
    auto* bytes = fake_tessellator.data();
    const Aabb bounds{{-1.0f, -2.0f, -3.0f}, {4.0f, 5.0f, 6.0f}};
    const std::uint8_t enabled = 0;
    const void* block = reinterpret_cast<const void*>(std::uintptr_t{0x12345678});
    const BlockPos position{17, -9, 31};
    std::memcpy(bytes + CurrentShapeLayout::bounds, &bounds, sizeof(bounds));
    std::memcpy(bytes + CurrentShapeLayout::enabled, &enabled, sizeof(enabled));
    std::memcpy(bytes + CurrentShapeLayout::block, &block, sizeof(block));
    std::memcpy(bytes + CurrentShapeLayout::position, &position, sizeof(position));
}

bool fake_native_emit(void* self, void* stream, const void* block,
                      const BlockPos* position, std::uint32_t mask, const void* optional) {
    assert(self == fake_tessellator.data());
    assert(stream == &fake_tessellator_stream);
    assert(block == &fake_block);
    assert(position != nullptr && position->x == 7 && position->y == 8 && position->z == 9);
    assert(mask == 0x3fu);
    assert(optional == nullptr);

    const auto* bytes = static_cast<const std::byte*>(self);
    Aabb actual{};
    std::uint8_t enabled = 0;
    const void* actual_block = nullptr;
    BlockPos actual_position{};
    std::memcpy(&actual, bytes + CurrentShapeLayout::bounds, sizeof(actual));
    std::memcpy(&enabled, bytes + CurrentShapeLayout::enabled, sizeof(enabled));
    std::memcpy(&actual_block, bytes + CurrentShapeLayout::block, sizeof(actual_block));
    std::memcpy(&actual_position, bytes + CurrentShapeLayout::position, sizeof(actual_position));

    assert(actual.min.x == 0.125f && actual.min.y == 0.25f && actual.min.z == 0.375f);
    assert(actual.max.x == 0.875f && actual.max.y == 0.75f && actual.max.z == 0.625f);
    assert(enabled == 1);
    assert(actual_block == &fake_block);
    assert(actual_position.x == 7 && actual_position.y == 8 && actual_position.z == 9);
    native_called = true;
    return true;
}

void test_chest_cuboid_bounds() {
    constexpr auto& model = kClosedSingleChest;
    constexpr ChestFacing facings[] = {
        ChestFacing::South, ChestFacing::West, ChestFacing::North, ChestFacing::East,
    };
    for (auto facing : facings) {
        for (std::uint8_t part = 0; part < model.count; ++part) {
            Aabb bounds{};
            assert(chest_cuboid_aabb(model.cuboids[part], facing, bounds));
            assert(valid_aabb(bounds));
            assert(bounds.min.x >= 0.0f && bounds.max.x <= 1.0f);
            assert(bounds.min.y >= 0.0f && bounds.max.y <= 1.0f);
            assert(bounds.min.z >= 0.0f && bounds.max.z <= 1.0f);
            assert(std::fabs((bounds.max.x - bounds.min.x)
                           - (bounds.max.z - bounds.min.z)) < 1.0e-5f
                   || part == 2);
        }
    }

    Aabb sentinel{{9, 9, 9}, {10, 10, 10}};
    const auto before = sentinel;
    const Cuboid invalid{{1, 1, 1}, {1, 2, 2}, {0, 0, 0}, {1, 1, 1}, 0, 0, 0};
    assert(!chest_cuboid_aabb(invalid, ChestFacing::South, sentinel));
    assert(sentinel.min.x == before.min.x && sentinel.max.x == before.max.x);
}

} // namespace

int main() {
    write_old_state();
    const auto before = fake_tessellator;
    const Aabb bounds{{0.125f, 0.25f, 0.375f}, {0.875f, 0.75f, 0.625f}};
    const BlockPos position{7, 8, 9};
    {
        CurrentShapeScope scope(fake_tessellator.data());
        assert(scope.select(bounds, &fake_block, position));
        assert(scope.selected());
    }
    assert(fake_tessellator == before);

    NativeEmitter emitter(&fake_native_emit);
    native_called = false;
    assert(emitter.emit(fake_tessellator.data(), &fake_tessellator_stream,
                        &fake_block, position, bounds));
    assert(native_called);
    assert(fake_tessellator == before);

    NativeEmitter unavailable(nullptr);
    assert(!unavailable.emit(fake_tessellator.data(), &fake_tessellator_stream,
                             &fake_block, position, bounds));
    const Aabb invalid_bounds{{1, 0, 0}, {0, 1, 1}};
    assert(!emitter.emit(fake_tessellator.data(), &fake_tessellator_stream,
                         &fake_block, position, invalid_bounds));
    assert(!emitter.emit(fake_tessellator.data(), &fake_tessellator_stream,
                         &fake_block, position, bounds, 0));
    assert(fake_tessellator == before);

    test_chest_cuboid_bounds();
}
