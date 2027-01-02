#pragma once

#include "bbe_chest_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace osmium::bbe {
struct Uv { float u; float v; };
struct AtlasRect { float u0; float v0; float u1; float v1; };
struct MappedQuad { Face face; bool visible; std::array<Uv, 4> uv; };
enum class ChestFacing : std::uint8_t { South, West, North, East };

namespace detail {
inline float component(const Vec3& p, unsigned axis) {
    switch (axis) { case 0: return p.x; case 1: return p.y; default: return p.z; }
}
inline bool finite(float value) { return std::isfinite(value); }
inline bool near(float a, float b, float epsilon) {
    return finite(a) && finite(b) && std::fabs(a - b) <= epsilon;
}
inline bool valid_atlas(const AtlasRect& atlas) {
    return finite(atlas.u0) && finite(atlas.v0) && finite(atlas.u1) && finite(atlas.v1)
        && !near(atlas.u0, atlas.u1, 1.0e-8f) && !near(atlas.v0, atlas.v1, 1.0e-8f);
}
inline bool identify_face(const Cuboid& cuboid, const std::array<Vec3, 4>& quad, Face& face, float epsilon) {
    const float low[3] = {cuboid.min.x, cuboid.min.y, cuboid.min.z};
    const float high[3] = {cuboid.max.x, cuboid.max.y, cuboid.max.z};
    int fixed_axis = -1;
    bool fixed_high = false;
    for (int axis = 0; axis < 3; ++axis) {
        bool all_low = true, all_high = true;
        for (const auto& point : quad) {
            const float value = component(point, static_cast<unsigned>(axis));
            all_low = all_low && near(value, low[axis], epsilon);
            all_high = all_high && near(value, high[axis], epsilon);
        }
        if (all_low || all_high) {
            if (fixed_axis != -1) return false;
            fixed_axis = axis;
            fixed_high = all_high;
        }
    }
    if (fixed_axis == -1) return false;
    const unsigned axis_a = static_cast<unsigned>((fixed_axis + 1) % 3);
    const unsigned axis_b = static_cast<unsigned>((fixed_axis + 2) % 3);
    bool seen[4]{};
    for (const auto& point : quad) {
        const float a = component(point, axis_a), b = component(point, axis_b);
        const bool a_low = near(a, low[axis_a], epsilon), a_high = near(a, high[axis_a], epsilon);
        const bool b_low = near(b, low[axis_b], epsilon), b_high = near(b, high[axis_b], epsilon);
        if ((!a_low && !a_high) || (!b_low && !b_high) || (a_low && a_high) || (b_low && b_high)) return false;
        const unsigned corner = (a_high ? 1u : 0u) | (b_high ? 2u : 0u);
        if (seen[corner]) return false;
        seen[corner] = true;
    }
    for (bool corner_seen : seen) if (!corner_seen) return false;
    switch (fixed_axis) {
    case 0: face = fixed_high ? XMax : XMin; break;
    case 1: face = fixed_high ? Bottom : Top; break;
    default: face = fixed_high ? Back : Front; break;
    }
    return true;
}
inline Uv texel(const Cuboid& cuboid, Face face, const Vec3& point) {
    const float x = point.x - cuboid.texture_origin.x;
    const float y = point.y - cuboid.texture_origin.y;
    const float z = point.z - cuboid.texture_origin.z;
    const float width = cuboid.texture_size.x, depth = cuboid.texture_size.z;
    const float u = cuboid.texture_u, v = cuboid.texture_v;
    switch (face) {
    case XMax: return {u + depth + width + z, v + depth + y};
    case XMin: return {u + depth - z, v + depth + y};
    case Top: return {u + depth + x, v + depth - z};
    case Bottom: return {u + depth + width + x, v + depth - z};
    case Front: return {u + depth + x, v + depth + y};
    case Back: return {u + depth + width + depth + width - x, v + depth + y};
    }
    return {};
}
} // namespace detail

// Bedrock's chest-facing convention; model Y points down while block Y points up.
inline Vec3 chest_model_to_block(Vec3 model_point, ChestFacing facing) {
    const Vec3 centered{(model_point.x - 8.0f) / 16.0f, (8.0f - model_point.y) / 16.0f,
                        (model_point.z - 8.0f) / 16.0f};
    Vec3 rotated{};
    switch (facing) {
    case ChestFacing::South: rotated = centered; break;
    case ChestFacing::West: rotated = {-centered.z, centered.y, centered.x}; break;
    case ChestFacing::North: rotated = {-centered.x, centered.y, -centered.z}; break;
    case ChestFacing::East: rotated = {centered.z, centered.y, -centered.x}; break;
    }
    return {rotated.x + 0.5f, rotated.y + 0.5f, rotated.z + 0.5f};
}
inline Vec3 chest_block_to_model(Vec3 block_point, ChestFacing facing) {
    const Vec3 centered{block_point.x - 0.5f, block_point.y - 0.5f, block_point.z - 0.5f};
    Vec3 unrotated{};
    switch (facing) {
    case ChestFacing::South: unrotated = centered; break;
    case ChestFacing::West: unrotated = {centered.z, centered.y, -centered.x}; break;
    case ChestFacing::North: unrotated = {-centered.x, centered.y, -centered.z}; break;
    case ChestFacing::East: unrotated = {-centered.z, centered.y, centered.x}; break;
    }
    return {unrotated.x * 16.0f + 8.0f, 8.0f - unrotated.y * 16.0f, unrotated.z * 16.0f + 8.0f};
}

// Maps a complete axis-aligned quad in unrotated 0..16 model coordinates.
inline bool map_chest_quad(const Cuboid& cuboid, const Model& model,
                           const std::array<Vec3, 4>& quad_in_model,
                           const AtlasRect& atlas, MappedQuad& mapped, float epsilon = 1.0e-3f) {
    if (!valid_model(model) || !detail::valid_atlas(atlas) || !(epsilon > 0.0f) || !detail::finite(epsilon))
        return false;
    if (!valid_cuboid(cuboid)) return false;
    Face face{};
    if (!detail::identify_face(cuboid, quad_in_model, face, epsilon)) return false;
    MappedQuad candidate{};
    candidate.face = face;
    candidate.visible = (cuboid.hidden_faces & static_cast<std::uint8_t>(face)) == 0;
    for (std::size_t i = 0; i < quad_in_model.size(); ++i) {
        const Uv pixel = detail::texel(cuboid, face, quad_in_model[i]);
        if (!detail::finite(pixel.u) || !detail::finite(pixel.v)
            || pixel.u < -epsilon || pixel.v < -epsilon
            || pixel.u > static_cast<float>(model.texture_width) + epsilon
            || pixel.v > static_cast<float>(model.texture_height) + epsilon) return false;
        const float u = pixel.u / static_cast<float>(model.texture_width);
        const float v = pixel.v / static_cast<float>(model.texture_height);
        candidate.uv[i] = {atlas.u0 + u * (atlas.u1 - atlas.u0), atlas.v0 + v * (atlas.v1 - atlas.v0)};
        if (!detail::finite(candidate.uv[i].u) || !detail::finite(candidate.uv[i].v)) return false;
    }
    mapped = candidate;
    return true;
}

// Rebases tessellator positions to the block origin, then reverses chest facing.
inline bool map_chest_quad_from_block_space(const Cuboid& cuboid, const Model& model,
                                            const std::array<Vec3, 4>& quad_in_block, ChestFacing facing,
                                            const AtlasRect& atlas, MappedQuad& mapped,
                                            float epsilon = 1.0e-3f) {
    std::array<Vec3, 4> quad_in_model{};
    for (std::size_t i = 0; i < quad_in_block.size(); ++i) {
        quad_in_model[i] = chest_block_to_model(quad_in_block[i], facing);
        if (!detail::finite(quad_in_model[i].x) || !detail::finite(quad_in_model[i].y)
            || !detail::finite(quad_in_model[i].z)) return false;
    }
    return map_chest_quad(cuboid, model, quad_in_model, atlas, mapped, epsilon);
}

inline float block_local_coordinate(std::int32_t value) noexcept {
    const auto remainder = value % 16;
    return static_cast<float>(remainder < 0 ? remainder + 16 : remainder);
}

// Vertex positions are not guaranteed to be expressed in block-local space.
// Try the four origins used by the game's chunk/tessellator coordinate paths,
// each paired with the verified Tessellator post-transform offset.
inline bool map_chest_quad_from_tessellator(const Cuboid& cuboid,
                                            const Model& model,
                                            const std::array<Vec3, 4>& vertices,
                                            const BlockPos& position,
                                            const Vec3& post_transform_offset,
                                            ChestFacing facing,
                                            const AtlasRect& atlas,
                                            MappedQuad& mapped) {
    const Vec3 local{block_local_coordinate(position.x),
                     block_local_coordinate(position.y),
                     block_local_coordinate(position.z)};
    const Vec3 world{static_cast<float>(position.x),
                     static_cast<float>(position.y),
                     static_cast<float>(position.z)};
    const Vec3 shift = post_transform_offset;
    const Vec3 origins[] = {
        local,
        world,
        {world.x + shift.x, world.y + shift.y, world.z + shift.z},
        {local.x + shift.x, local.y + shift.y, local.z + shift.z},
    };

    for (const auto& origin : origins) {
        const float reach = std::max({std::fabs(origin.x), std::fabs(origin.y), std::fabs(origin.z)});
        const float tolerance = std::clamp(reach * 0x1p-22f, 0.002f, 0.03f);
        std::array<Vec3, 4> block_space{};
        bool finite = true;
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            block_space[i] = {vertices[i].x - origin.x,
                              vertices[i].y - origin.y,
                              vertices[i].z - origin.z};
            finite = finite && detail::finite(block_space[i].x)
                             && detail::finite(block_space[i].y)
                             && detail::finite(block_space[i].z);
        }
        if (!finite) continue;
        MappedQuad candidate{};
        if (map_chest_quad_from_block_space(cuboid, model, block_space, facing,
                                             atlas, candidate, tolerance)) {
            mapped = candidate;
            return true;
        }
    }
    return false;
}
} // namespace osmium::bbe
