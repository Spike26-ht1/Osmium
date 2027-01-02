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
            assert(map_chest_quad(cuboid, model, face_quad(cuboid, face), atlas, mapped));
            assert(mapped.face == face);
            assert(mapped.visible == ((cuboid.hidden_faces & static_cast<std::uint8_t>(face)) == 0));
            for (const auto& uv : mapped.uv) {
                assert(std::isfinite(uv.u) && std::isfinite(uv.v));
                assert(uv.u >= atlas.u0 && uv.u <= atlas.u1);
                assert(uv.v >= atlas.v0 && uv.v <= atlas.v1);
            }
        }
    }

    constexpr ChestFacing facings[] = {
        ChestFacing::South, ChestFacing::West, ChestFacing::North, ChestFacing::East,
    };
    for (ChestFacing facing : facings) {
        for (std::uint8_t part = 0; part < model.count; ++part) {
            const auto& cuboid = model.cuboids[part];
            for (Face face : faces) {
                const auto model_quad = face_quad(cuboid, face);
                std::array<Vec3, 4> block_quad{};
                for (std::size_t i = 0; i < model_quad.size(); ++i) {
                    const auto block_point = chest_model_to_block(model_quad[i], facing);
                    const auto restored = chest_block_to_model(block_point, facing);
                    assert(std::fabs(restored.x - model_quad[i].x) < 1.0e-4f);
                    assert(std::fabs(restored.y - model_quad[i].y) < 1.0e-4f);
                    assert(std::fabs(restored.z - model_quad[i].z) < 1.0e-4f);
                    block_quad[i] = block_point;
                }
                MappedQuad mapped{};
                assert(map_chest_quad_from_block_space(cuboid, model, block_quad, facing, atlas, mapped));
                assert(mapped.face == face);
                assert(mapped.visible == ((cuboid.hidden_faces & static_cast<std::uint8_t>(face)) == 0));
                for (const auto& uv : mapped.uv) {
                    assert(std::isfinite(uv.u) && std::isfinite(uv.v));
                    assert(uv.u >= atlas.u0 && uv.u <= atlas.u1);
                    assert(uv.v >= atlas.v0 && uv.v <= atlas.v1);
                }
            }
        }
    }

    // Position mapping under the four coordinate origins used by chunk meshing.
    constexpr BlockPos block_pos{-37, 68, 19};
    constexpr Vec3 transform_offset{3.25f, -1.5f, 0.75f};
    const Vec3 local_origin{block_local_coordinate(block_pos.x),
                            block_local_coordinate(block_pos.y),
                            block_local_coordinate(block_pos.z)};
    const Vec3 world_origin{static_cast<float>(block_pos.x),
                            static_cast<float>(block_pos.y),
                            static_cast<float>(block_pos.z)};
    const Vec3 origins[] = {
        local_origin,
        world_origin,
        {world_origin.x + transform_offset.x, world_origin.y + transform_offset.y,
         world_origin.z + transform_offset.z},
        {local_origin.x + transform_offset.x, local_origin.y + transform_offset.y,
         local_origin.z + transform_offset.z},
    };
    for (ChestFacing facing : facings) {
        for (std::uint8_t part = 0; part < model.count; ++part) {
            for (Face face : faces) {
                const auto model_quad = face_quad(model.cuboids[part], face);
                std::array<Vec3, 4> block_quad{};
                for (std::size_t i = 0; i < model_quad.size(); ++i)
                    block_quad[i] = chest_model_to_block(model_quad[i], facing);
                for (const auto& origin : origins) {
                    std::array<Vec3, 4> native_vertices{};
                    for (std::size_t i = 0; i < native_vertices.size(); ++i) {
                        native_vertices[i] = {block_quad[i].x + origin.x,
                                              block_quad[i].y + origin.y,
                                              block_quad[i].z + origin.z};
                    }
                    MappedQuad mapped{};
                    assert(map_chest_quad_from_tessellator(
                        model.cuboids[part], model, native_vertices, block_pos,
                        transform_offset, facing, atlas, mapped));
                    assert(mapped.face == face);
                }
            }
        }
    }
    assert(block_local_coordinate(-1) == 15.0f);
    assert(block_local_coordinate(-16) == 0.0f);
    assert(block_local_coordinate(-17) == 15.0f);

    constexpr AtlasRect flipped_v{0.25f, 0.375f, 0.5f, 0.125f};
    MappedQuad flipped{};
    assert(map_chest_quad(model.cuboids[0], model, face_quad(model.cuboids[0], Front), flipped_v, flipped));
    assert(flipped.uv[0].v >= flipped_v.v1 && flipped.uv[0].v <= flipped_v.v0);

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
