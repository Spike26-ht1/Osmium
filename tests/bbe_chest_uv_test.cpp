#include "platform/bbe_chest_uv.hpp"

#include <array>
#include <cassert>
#include <cmath>

using namespace osmium::bbe;

static std::array<Vec3, 4> face_quad(const Cuboid& c, Face face) {
    const float x0 = c.min.x, x1 = c.max.x;
    const float y0 = c.min.y, y1 = c.max.y;
    const float z0 = c.min.z, z1 = c.max.z;
    switch (face) {
    case XMax: return {{{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}}};
    case XMin: return {{{x0,y0,z1},{x0,y1,z1},{x0,y1,z0},{x0,y0,z0}}};
    case Top: return {{{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}};
    case Bottom: return {{{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}}};
    case Front: return {{{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}}};
    case Back: return {{{x1,y0,z1},{x1,y1,z1},{x0,y1,z1},{x0,y0,z1}}};
    }
    return {};
}

int main() {
    constexpr auto& model = kClosedSingleChest;
    constexpr AtlasRect atlas{0.25f, 0.125f, 0.5f, 0.375f};
    constexpr Face faces[] = {XMax, XMin, Top, Bottom, Front, Back};

    static_assert(valid_model(model));
    for (std::uint8_t part = 0; part < model.count; ++part) {
        const auto& cuboid = model.cuboids[part];
        for (Face face : faces) {
            MappedQuad mapped{};
            const auto quad = face_quad(cuboid, face);
            assert(map_chest_quad(cuboid, model, quad, atlas, mapped));
            assert(mapped.face == face);
            const bool expected_visible = (cuboid.hidden_faces & static_cast<std::uint8_t>(face)) == 0;
            assert(mapped.visible == expected_visible);
            for (const auto& uv : mapped.uv) {
                assert(std::isfinite(uv.u) && std::isfinite(uv.v));
                assert(uv.u >= atlas.u0 && uv.u <= atlas.u1);
                assert(uv.v >= atlas.v0 && uv.v <= atlas.v1);
            }
        }
    }

    // Preserve a vertically flipped atlas rectangle instead of assuming the
    // renderer's V convention.
    constexpr AtlasRect flipped_v{0.25f, 0.375f, 0.5f, 0.125f};
    MappedQuad flipped{};
    assert(map_chest_quad(model.cuboids[0], model, face_quad(model.cuboids[0], Front), flipped_v, flipped));
    assert(flipped.uv[0].v >= flipped_v.v1 && flipped.uv[0].v <= flipped_v.v0);

    // Malformed quads fail closed and do not partially overwrite the output.
    MappedQuad sentinel{Back, false, {{{9.0f, 9.0f}, {9.0f, 9.0f}, {9.0f, 9.0f}, {9.0f, 9.0f}}}};
    auto invalid = face_quad(model.cuboids[0], Front);
    invalid[3] = invalid[2];
    assert(!map_chest_quad(model.cuboids[0], model, invalid, atlas, sentinel));
    assert(sentinel.face == Back && sentinel.uv[0].u == 9.0f);

    invalid = face_quad(model.cuboids[0], Front);
    invalid[0].y += 0.25f;
    assert(!map_chest_quad(model.cuboids[0], model, invalid, atlas, sentinel));

    constexpr AtlasRect invalid_atlas{0.25f, 0.25f, 0.25f, 0.5f};
    assert(!map_chest_quad(model.cuboids[0], model, face_quad(model.cuboids[0], Front), invalid_atlas, sentinel));
    return 0;
}
