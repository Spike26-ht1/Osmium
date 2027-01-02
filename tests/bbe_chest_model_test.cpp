#include "platform/bbe_chest_model.hpp"

#include <cassert>

int main() {
    using namespace osmium::bbe;
    constexpr auto& model = kClosedSingleChest;

    static_assert(valid_model(model));
    static_assert(model.count == 3);
    static_assert(model.texture_width == 64 && model.texture_height == 64);

    const auto& body = model.cuboids[0];
    assert(body.min.x == 1 && body.max.x == 15);
    assert(body.min.y == 7 && body.max.y == 16);
    assert(body.hidden_faces == Top);

    const auto& lid = model.cuboids[1];
    assert(lid.min.y == 2 && lid.max.y == 7);
    assert(lid.hidden_faces == Bottom);

    const auto& latch = model.cuboids[2];
    assert(latch.min.x == 7 && latch.max.x == 9);
    assert(latch.min.z == 0 && latch.max.z == 1);
    assert(latch.hidden_faces == Back);

    for (std::uint8_t i = 0; i < model.count; ++i)
        assert(valid_cuboid(model.cuboids[i]));
}
