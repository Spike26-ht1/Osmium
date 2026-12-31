#include "block_entity_batch.hpp"
#include <cassert>
#include <cstdint>
#include <limits>

using namespace osmium::block_entity_batch;

static MeshView triangle(MaterialKey key, float x = 0.f) {
    static const Vertex verts[3] = {
        {{0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f}, 0xffffffffu, 4, 8},
        {{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {1.f, 0.f}, 0xffffffffu, 4, 8},
        {{0.f, 1.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 1.f}, 0xffffffffu, 4, 8}
    };
    static const uint32_t idx[3] = {0, 1, 2};
    MeshView m{};
    m.vertices = verts; m.vertex_count = 3; m.indices = idx; m.index_count = 3;
    m.key = key; m.transform.value[3] = x;
    m.type_verified = m.animation_inactive = true;
    m.geometry_verified = m.material_verified = true;
    return m;
}

int main() {
    const MaterialKey a{1, 2, 3, 4, 0, 7};
    const MaterialKey b{1, 2, 9, 4, 0, 7};
    Builder<6, 6, 2> batch;
    batch.begin(10, 20);
    assert(batch.current(10, 20));
    assert(!batch.current(11, 20));
    assert(!batch.current(10, 21));

    auto m1 = triangle(a);
    assert(batch.append(m1) == AppendResult::AppendedNewGroup);
    auto m2 = triangle(a, 5.f);
    assert(batch.append(m2) == AppendResult::AppendedToGroup);
    assert(batch.group_count() == 1);
    assert(batch.vertex_count() == 6 && batch.index_count() == 6);
    assert(batch.group(0)->vertex_count == 6 && batch.group(0)->index_count == 6);
    assert(batch.indices()[3] == 3 && batch.indices()[4] == 4 && batch.indices()[5] == 5);
    assert(batch.vertices()[3].position[0] == 5.f);

    auto m3 = triangle(b);
    assert(batch.append(m3) == AppendResult::VertexCapacity);
    assert(batch.group_count() == 1); // failure is transactional

    Builder<9, 9, 2> mixed;
    mixed.begin(1, 1);
    assert(mixed.append(triangle(a)) == AppendResult::AppendedNewGroup);
    assert(mixed.append(triangle(b)) == AppendResult::AppendedNewGroup);
    assert(mixed.group_count() == 2); // incompatible material never merges

    auto dynamic = triangle(a);
    dynamic.animation_inactive = false;
    const auto before = mixed.vertex_count();
    assert(mixed.append(dynamic) == AppendResult::NotEligible);
    assert(mixed.vertex_count() == before);

    auto invalid = triangle(a);
    static uint32_t bad_idx[3] = {0, 1, 3};
    invalid.indices = bad_idx;
    assert(mixed.append(invalid) == AppendResult::InvalidIndex);
    assert(mixed.vertex_count() == before);

    auto null_mesh = triangle(a);
    null_mesh.vertices = nullptr;
    assert(mixed.append(null_mesh) == AppendResult::InvalidInput);

    Builder<9, 9, 1> group_limited;
    group_limited.begin(1, 1);
    assert(group_limited.append(triangle(a)) == AppendResult::AppendedNewGroup);
    assert(group_limited.append(triangle(b)) == AppendResult::GroupCapacity);
    assert(group_limited.group_count() == 1);

    Builder<3, 3, 1> capacity;
    capacity.begin(1, 1);
    assert(capacity.append(triangle(a)) == AppendResult::AppendedNewGroup);
    assert(capacity.append(triangle(a)) == AppendResult::VertexCapacity);

    auto scaled = triangle(a);
    scaled.transform.value[0] = 2.f; // Non-rigid normal transform is rejected.
    Builder<9, 9, 2> rigid_check;
    rigid_check.begin(2, 3);
    assert(rigid_check.append(scaled) == AppendResult::InvalidInput);
    assert(rigid_check.vertex_count() == 0);

    auto nonfinite = triangle(a);
    static Vertex nan_vertex[3] = {
        {{std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f}, {0.f,1.f,0.f}, {0.f,0.f}},
        {{1.f,0.f,0.f}, {0.f,1.f,0.f}, {1.f,0.f}},
        {{0.f,1.f,0.f}, {0.f,1.f,0.f}, {0.f,1.f}}
    };
    nonfinite.vertices = nan_vertex;
    Builder<9, 9, 2> checked;
    checked.begin(2, 3);
    assert(checked.append(nonfinite) == AppendResult::InvalidInput);
    assert(checked.vertex_count() == 0 && checked.group_count() == 0);

    checked.clear();
    assert(!checked.current(2, 3));
    assert(checked.append(triangle(a)) == AppendResult::InvalidInput);
}
