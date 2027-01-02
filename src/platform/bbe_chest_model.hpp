#pragma once

#include <array>
#include <cstdint>

namespace osmium::bbe {

// Model-space coordinates use Bedrock's 16-pixel block convention.
// This is value-only data: it is safe to copy into a chunk-build scope.
struct Vec3 {
    float x;
    float y;
    float z;
};

struct BlockPos {
    std::int32_t x;
    std::int32_t y;
    std::int32_t z;
};

struct Cuboid {
    Vec3 min;
    Vec3 max;
    Vec3 texture_origin;
    Vec3 texture_size;
    float texture_u;
    float texture_v;
    std::uint8_t hidden_faces;
};

enum Face : std::uint8_t {
    XMax = 1u << 0,
    XMin = 1u << 1,
    Top = 1u << 2,
    Bottom = 1u << 3,
    Front = 1u << 4,
    Back = 1u << 5,
};

struct Model {
    std::array<Cuboid, 3> cuboids;
    std::uint8_t count;
    std::uint16_t texture_width;
    std::uint16_t texture_height;
};

// Closed, ordinary single chest. Coordinates and texture rectangles are
// expressed in the vanilla 64x64 chest texture's pixel space. The model is
// deliberately limited to static geometry; lid animation is native fallback.
inline constexpr Model kClosedSingleChest{
    {
        // Main body. The top face is hidden where the lid meets the body.
        Cuboid{{1, 7, 1}, {15, 16, 15}, {1, 6, 1}, {14, 10, 14}, 0, 19, Top},
        // Lid. Its bottom face is hidden against the body.
        Cuboid{{1, 2, 1}, {15, 7, 15}, {1, 2, 1}, {14, 5, 14}, 0, 0, Bottom},
        // Front latch. The back face is hidden inside the lid.
        Cuboid{{7, 5, 0}, {9, 9, 1}, {7, 5, 0}, {2, 4, 1}, 0, 0, Back},
    },
    3,
    64,
    64,
};

constexpr bool valid_cuboid(const Cuboid& c) {
    return c.min.x < c.max.x && c.min.y < c.max.y && c.min.z < c.max.z
        && c.texture_size.x > 0 && c.texture_size.y > 0 && c.texture_size.z > 0;
}

constexpr bool valid_model(const Model& model) {
    if (model.count == 0 || model.count > model.cuboids.size()
        || model.texture_width == 0 || model.texture_height == 0) return false;
    for (std::uint8_t i = 0; i < model.count; ++i)
        if (!valid_cuboid(model.cuboids[i])) return false;
    return true;
}

static_assert(valid_model(kClosedSingleChest));
static_assert(kClosedSingleChest.count == 3);

} // namespace osmium::bbe
