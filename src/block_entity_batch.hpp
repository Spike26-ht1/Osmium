#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace osmium::block_entity_batch {

// Internal staging format. It is deliberately independent of OpenGL and
// RenderDragon ABI; a native FrameBuilder adapter must convert/submit it.
struct MaterialKey {
    uint64_t pipeline = 0;
    uint64_t material = 0;
    uint64_t texture = 0;
    uint64_t sampler = 0;
    uint32_t render_pass = 0;
    uint32_t state = 0;

    constexpr bool operator==(const MaterialKey& other) const {
        return pipeline == other.pipeline && material == other.material &&
               texture == other.texture && sampler == other.sampler &&
               render_pass == other.render_pass && state == other.state;
    }
};

struct Vertex {
    float position[3]{};
    float normal[3]{};
    float uv[2]{};
    uint32_t color = 0xffffffffu;
    uint16_t block_light = 0;
    uint16_t sky_light = 0;
};

// Row-major affine 3x4 transform. No native matrix layout is assumed.
struct Transform3x4 {
    float value[12]{
        1.f, 0.f, 0.f, 0.f,
        0.f, 1.f, 0.f, 0.f,
        0.f, 0.f, 1.f, 0.f
    };

    bool finite() const {
        for (float v : value) if (!std::isfinite(v)) return false;
        return true;
    }

    // Direct normal transforms are valid only for rigid rotations/reflections.
    bool rigid() const {
        for (unsigned row = 0; row < 3; ++row) {
            for (unsigned other = 0; other < 3; ++other) {
                double dot = 0.0;
                for (unsigned col = 0; col < 3; ++col)
                    dot += double(value[row * 4 + col]) * value[other * 4 + col];
                const double expected = row == other ? 1.0 : 0.0;
                if (std::abs(dot - expected) > 0.001) return false;
            }
        }
        return true;
    }

    void point(const float in[3], float out[3]) const {
        out[0] = value[0] * in[0] + value[1] * in[1] + value[2] * in[2] + value[3];
        out[1] = value[4] * in[0] + value[5] * in[1] + value[6] * in[2] + value[7];
        out[2] = value[8] * in[0] + value[9] * in[1] + value[10] * in[2] + value[11];
    }

    void direction(const float in[3], float out[3]) const {
        out[0] = value[0] * in[0] + value[1] * in[1] + value[2] * in[2];
        out[1] = value[4] * in[0] + value[5] * in[1] + value[6] * in[2];
        out[2] = value[8] * in[0] + value[9] * in[1] + value[10] * in[2];
    }
};

struct MeshView {
    const Vertex* vertices = nullptr;
    uint32_t vertex_count = 0;
    const uint32_t* indices = nullptr;
    uint32_t index_count = 0;
    MaterialKey key{};
    Transform3x4 transform{};

    // All four must be established by a future verified native adapter.
    bool type_verified = false;
    bool animation_inactive = false;
    bool geometry_verified = false;
    bool material_verified = false;
};

enum class AppendResult : uint8_t {
    AppendedToGroup,
    AppendedNewGroup,
    NotEligible,
    InvalidInput,
    InvalidIndex,
    VertexCapacity,
    IndexCapacity,
    GroupCapacity
};

struct Group {
    MaterialKey key{};
    uint32_t first_vertex = 0;
    uint32_t vertex_count = 0;
    uint32_t first_index = 0;
    uint32_t index_count = 0;
};

template <std::size_t VertexCapacity = 8192,
          std::size_t IndexCapacity = 24576,
          std::size_t GroupCapacity = 128>
class Builder {
    static_assert(VertexCapacity > 0 && VertexCapacity <= UINT32_MAX);
    static_assert(IndexCapacity > 0 && IndexCapacity <= UINT32_MAX);
    static_assert(GroupCapacity > 0 && GroupCapacity <= UINT32_MAX);

public:
    void begin(uint64_t frame_token, uint64_t world_epoch) {
        vertex_used_ = 0;
        index_used_ = 0;
        group_used_ = 0;
        frame_token_ = frame_token;
        world_epoch_ = world_epoch;
        active_ = true;
    }

    void clear() {
        vertex_used_ = 0;
        index_used_ = 0;
        group_used_ = 0;
        frame_token_ = 0;
        world_epoch_ = 0;
        active_ = false;
    }

    bool current(uint64_t frame_token, uint64_t world_epoch) const {
        return active_ && frame_token_ == frame_token && world_epoch_ == world_epoch;
    }

    AppendResult append(const MeshView& mesh) {
        if (!active_ || !mesh.vertices || !mesh.indices ||
            mesh.vertex_count == 0 || mesh.index_count == 0 ||
            mesh.index_count % 3u != 0 || !mesh.transform.finite() || !mesh.transform.rigid()) {
            return AppendResult::InvalidInput;
        }

        if (!mesh.type_verified || !mesh.animation_inactive ||
            !mesh.geometry_verified || !mesh.material_verified) {
            return AppendResult::NotEligible;
        }

        if (mesh.vertex_count > VertexCapacity - vertex_used_)
            return AppendResult::VertexCapacity;
        if (mesh.index_count > IndexCapacity - index_used_)
            return AppendResult::IndexCapacity;

        for (uint32_t i = 0; i < mesh.index_count; ++i)
            if (mesh.indices[i] >= mesh.vertex_count)
                return AppendResult::InvalidIndex;

        // Validate all source and transformed values before mutating the batch.
        for (uint32_t i = 0; i < mesh.vertex_count; ++i) {
            const auto& src = mesh.vertices[i];
            for (float v : src.position) if (!std::isfinite(v)) return AppendResult::InvalidInput;
            for (float v : src.normal) if (!std::isfinite(v)) return AppendResult::InvalidInput;
            for (float v : src.uv) if (!std::isfinite(v)) return AppendResult::InvalidInput;
            float p[3]{}, n[3]{};
            mesh.transform.point(src.position, p);
            mesh.transform.direction(src.normal, n);
            for (float v : p) if (!std::isfinite(v)) return AppendResult::InvalidInput;
            for (float v : n) if (!std::isfinite(v)) return AppendResult::InvalidInput;
        }

        std::size_t matching_group = group_used_;
        for (std::size_t i = 0; i < group_used_; ++i) {
            if (groups_[i].key == mesh.key) {
                matching_group = i;
                break;
            }
        }
        const bool merge = matching_group != group_used_;
        if (!merge && group_used_ == GroupCapacity)
            return AppendResult::GroupCapacity;

        const std::size_t old_vertex_used = vertex_used_;
        const std::size_t old_index_used = index_used_;
        const std::size_t new_vertex_used = old_vertex_used + mesh.vertex_count;
        const std::size_t new_index_used = old_index_used + mesh.index_count;
        const uint32_t base_vertex = static_cast<uint32_t>(old_vertex_used);
        const uint32_t base_index = static_cast<uint32_t>(old_index_used);

        for (uint32_t i = 0; i < mesh.vertex_count; ++i) {
            const auto& src = mesh.vertices[i];
            auto& dst = vertices_[old_vertex_used + i];
            dst = src;
            mesh.transform.point(src.position, dst.position);
            mesh.transform.direction(src.normal, dst.normal);
        }
        for (uint32_t i = 0; i < mesh.index_count; ++i)
            indices_[old_index_used + i] = base_vertex + mesh.indices[i];

        if (!merge) {
            groups_[group_used_++] = Group{
                mesh.key, base_vertex, mesh.vertex_count, base_index, mesh.index_count
            };
        } else {
            auto& group = groups_[matching_group];
            const std::size_t insert_vertex =
                static_cast<std::size_t>(group.first_vertex) + group.vertex_count;
            const std::size_t insert_index =
                static_cast<std::size_t>(group.first_index) + group.index_count;

            // Keep each material's vertices and indices contiguous even when
            // meshes with other materials were appended between its members.
            if (matching_group + 1 < group_used_) {
                std::rotate(vertices_.begin() + insert_vertex,
                            vertices_.begin() + old_vertex_used,
                            vertices_.begin() + new_vertex_used);
                std::rotate(indices_.begin() + insert_index,
                            indices_.begin() + old_index_used,
                            indices_.begin() + new_index_used);

                for (std::size_t i = insert_index + mesh.index_count;
                     i < new_index_used; ++i)
                    indices_[i] += mesh.vertex_count;
                for (uint32_t i = 0; i < mesh.index_count; ++i)
                    indices_[insert_index + i] =
                        static_cast<uint32_t>(insert_vertex) + mesh.indices[i];
                for (std::size_t i = matching_group + 1; i < group_used_; ++i) {
                    groups_[i].first_vertex += mesh.vertex_count;
                    groups_[i].first_index += mesh.index_count;
                }
            }

            group.vertex_count += mesh.vertex_count;
            group.index_count += mesh.index_count;
        }

        vertex_used_ = new_vertex_used;
        index_used_ = new_index_used;
        return merge ? AppendResult::AppendedToGroup : AppendResult::AppendedNewGroup;
    }

    const Group* group(std::size_t index) const {
        return index < group_used_ ? &groups_[index] : nullptr;
    }
    const Vertex* vertices() const { return vertices_.data(); }
    const uint32_t* indices() const { return indices_.data(); }
    std::size_t vertex_count() const { return vertex_used_; }
    std::size_t index_count() const { return index_used_; }
    std::size_t group_count() const { return group_used_; }

private:
    std::array<Vertex, VertexCapacity> vertices_{};
    std::array<uint32_t, IndexCapacity> indices_{};
    std::array<Group, GroupCapacity> groups_{};
    std::size_t vertex_used_ = 0;
    std::size_t index_used_ = 0;
    std::size_t group_used_ = 0;
    uint64_t frame_token_ = 0;
    uint64_t world_epoch_ = 0;
    bool active_ = false;
};

} // namespace osmium::block_entity_batch
