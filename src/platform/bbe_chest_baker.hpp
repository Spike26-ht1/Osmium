#pragma once

#include "bbe_mesh_transaction.hpp"
#include "bbe_native_emitter.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace osmium::bbe {

enum class ChestBakeStatus : std::uint8_t {
    Ok,
    InvalidInput,
    InvalidMesh,
    NativeEmissionFailed,
    InvalidAppend,
    MissingTransformOffset,
    AtlasMappingFailed,
    MissingPbrHandle,
    RollbackFailed
};

struct ChestBakeOptions {
    AtlasRect atlas{};
    std::uint16_t pbr_handle = 0;
    bool pbr_handle_valid = false;
};

// Emits a static closed single Chest into the active chunk tessellator.
// This helper is deliberately not installed into the render hook yet:
// callers must first prove Chest identity/state and provide a live atlas
// rectangle and PBR handle. All partial writes are rolled back on failure.
inline ChestBakeStatus bake_closed_single_chest(
    void* block_tessellator,
    void* tessellator,
    const void* chest_block,
    const BlockPos& position,
    ChestFacing facing,
    const ChestBakeOptions& options,
    NativeTessellateBlockFn native_tessellate
) {
    if (!block_tessellator || !tessellator || !chest_block
        || !valid_model(kClosedSingleChest) || !native_tessellate)
        return ChestBakeStatus::InvalidInput;

    NativeMeshTransaction transaction(tessellator);
    if (!transaction.valid()) return ChestBakeStatus::InvalidMesh;

    const NativeEmitter emitter(native_tessellate);
    const NativeMeshView mesh_view(tessellator);

    const auto fail = [&](ChestBakeStatus reason) {
        return transaction.rollback() ? reason : ChestBakeStatus::RollbackFailed;
    };

    for (std::size_t part = 0; part < kClosedSingleChest.count; ++part) {
        const auto before = mesh_view.snapshot();
        if (!before.valid) return fail(ChestBakeStatus::InvalidMesh);

        if (!emitter.emit_chest_part(block_tessellator, tessellator, chest_block,
                                     position, kClosedSingleChest, part, facing))
            return fail(ChestBakeStatus::NativeEmissionFailed);

        const auto after = mesh_view.snapshot();
        if (!after.valid) return fail(ChestBakeStatus::InvalidMesh);
        if (!after.transform_offset_valid) return fail(ChestBakeStatus::MissingTransformOffset);

        EmittedMeshRange range{};
        if (validate_mesh_append(before, after, range) != MeshAppendStatus::Ok)
            return fail(ChestBakeStatus::InvalidAppend);
        if (range.pbr_parallel && !options.pbr_handle_valid)
            return fail(ChestBakeStatus::MissingPbrHandle);

        auto* positions = const_cast<Vec3*>(after.streams.positions);
        auto* uv0 = const_cast<std::array<float, 2>*>(after.streams.texture_uvs[0]);
        auto* pbr = range.pbr_parallel
            ? const_cast<std::uint16_t*>(after.streams.pbr_indices)
            : nullptr;
        if (!positions || !uv0 || (range.pbr_parallel && !pbr))
            return fail(ChestBakeStatus::InvalidMesh);

        for (std::size_t quad = 0; quad < range.quad_count; ++quad) {
            const std::size_t first = range.first_vertex + quad * 4;
            std::array<Vec3, 4> vertices{
                positions[first], positions[first + 1], positions[first + 2], positions[first + 3]
            };
            MappedQuad mapped{};
            if (!map_chest_quad_from_tessellator(
                    kClosedSingleChest.cuboids[part], kClosedSingleChest, vertices,
                    position, after.post_transform_offset, facing, options.atlas, mapped))
                return fail(ChestBakeStatus::AtlasMappingFailed);

            for (std::size_t corner = 0; corner < 4; ++corner) {
                uv0[first + corner] = {mapped.uv[corner].u, mapped.uv[corner].v};
                if (pbr) pbr[first + corner] = options.pbr_handle;
            }

            // Internal model faces are represented as degenerate quads.
            // The GPU discards them without needing an uncertain face-mask ABI.
            if (!mapped.visible) {
                const Vec3 anchor = positions[first];
                positions[first + 1] = anchor;
                positions[first + 2] = anchor;
                positions[first + 3] = anchor;
            }
        }
    }

    transaction.commit();
    return ChestBakeStatus::Ok;
}

} // namespace osmium::bbe
