#pragma once

#include "bbe_chest_model.hpp"

#include <array>
#include <cmath>
#include <cstdint>

namespace osmium::bbe {

struct Uv {
    float u;
    float v;
};

// UV corners for the complete entity texture in the terrain atlas. The end
// coordinates may be lower than the origin when an atlas upload is vertically
// flipped; callers must pass the exact rectangle used by the client.
struct AtlasRect {
    float u0;
    float v0;
    float u1;
    float v1;
};

struct MappedQuad {
    Face face;
    bool visible;
    std::array<Uv, 4> uv;
};

namespace detail {

inline float component(const Vec3& p, unsigned axis) {
    switch (axis) {
    case 0: return p.x;
    case 1: return p.y;
    default: return p.z;
    }
}

inline bool finite(float value) {
    return std::isfinite(value);
}

inline bool near(float a, float b, float epsilon) {
    return finite(a) && finite(b) && std::fabs(a - b) <= epsilon;
}

inline bool valid_atlas(const AtlasRect& atlas) {
    return finite(atlas.u0) && finite(atlas.v0) && finite(atlas.u1) && finite(atlas.v1)
        && !near(atlas.u0, atlas.u1, 1.0e-8f)
        && !near(atlas.v0, atlas.v1, 1.0e-8f);
}

inline bool identify_face(const Cuboid& cuboid,
                          const std::array<Vec3, 4>& quad,
                          Face& face,
                          float epsilon) {
    const float low[3] = {cuboid.min.x, cuboid.min.y, cuboid.min.z};
    const float high[3] = {cuboid.max.x, cuboid.max.y, cuboid.max.z};
    int fixed_axis = -1;
    bool fixed_high = false;

    for (int axis = 0; axis < 3; ++axis) {
        bool all_low = true;
        bool all_high = true;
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
        const float a = component(point, axis_a);
        const float b = component(point, axis_b);
        const bool a_low = near(a, low[axis_a], epsilon);
        const bool a_high = near(a, high[axis_a], epsilon);
        const bool b_low = near(b, low[axis_b], epsilon);
        const bool b_high = near(b, high[axis_b], epsilon);
        if ((!a_low && !a_high) || (!b_low && !b_high) || (a_low && a_high) || (b_low && b_high))
            return false;
        const unsigned corner = (a_high ? 1u : 0u) | (b_high ? 2u : 0u);
        if (seen[corner]) return false;
        seen[corner] = true;
    }
    for (bool corner_seen : seen)
        if (!corner_seen) return false;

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
    const float width = cuboid.texture_size.x;
    const float depth = cuboid.texture_size.z;
    const float u = cuboid.texture_u;
    const float v = cuboid.texture_v;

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

// Maps one complete, axis-aligned tessellator quad. Positions must already be
// expressed relative to the chest's block origin, in the model's unrotated
// coordinate system (16 model pixels per block). It deliberately rejects
// partial, rotated, duplicated or otherwise ambiguous quads instead of
// generating a potentially corrupt texture mapping.
inline bool map_chest_quad(const Cuboid& cuboid,
                           const Model& model,
                           const std::array<Vec3, 4>& quad_in_block,
                           const AtlasRect& atlas,
                           MappedQuad& mapped,
                           float epsilon = 1.0e-3f) {
    if (!valid_model(model) || !detail::valid_atlas(atlas) || !(epsilon > 0.0f) || !detail::finite(epsilon))
        return false;
    if (!valid_cuboid(cuboid)) return false;

    Face face{};
    if (!detail::identify_face(cuboid, quad_in_block, face, epsilon)) return false;

    MappedQuad candidate{};
    candidate.face = face;
    candidate.visible = (cuboid.hidden_faces & static_cast<std::uint8_t>(face)) == 0;

    for (std::size_t i = 0; i < quad_in_block.size(); ++i) {
        const Uv pixel = detail::texel(cuboid, face, quad_in_block[i]);
        if (!detail::finite(pixel.u) || !detail::finite(pixel.v)
            || pixel.u < -epsilon || pixel.v < -epsilon
            || pixel.u > static_cast<float>(model.texture_width) + epsilon
            || pixel.v > static_cast<float>(model.texture_height) + epsilon)
            return false;
        const float u = pixel.u / static_cast<float>(model.texture_width);
        const float v = pixel.v / static_cast<float>(model.texture_height);
        candidate.uv[i] = {
            atlas.u0 + u * (atlas.u1 - atlas.u0),
            atlas.v0 + v * (atlas.v1 - atlas.v0),
        };
        if (!detail::finite(candidate.uv[i].u) || !detail::finite(candidate.uv[i].v)) return false;
    }

    mapped = candidate;
    return true;
}

} // namespace osmium::bbe
