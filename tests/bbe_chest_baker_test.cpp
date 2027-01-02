#include "platform/bbe_chest_baker.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace osmium::bbe;

namespace {
alignas(16) std::array<std::byte, 0x1000> fake_block_tessellator{};
alignas(16) std::array<std::byte, 0x20000> fake_tessellator{};
std::size_t current_positions = 0;
bool fail_after_partial_append = false;
bool corrupt_quad = false;
bool emit_pbr = false;

constexpr std::uintptr_t kPositions = 0x2000;
constexpr std::uintptr_t kUv0 = 0x5000;
constexpr std::uintptr_t kPbr = 0x8000;
constexpr std::uintptr_t kOffset = 0x1CC;
constexpr BlockPos kPosition{-37, 68, 19};
constexpr Vec3 kTransformOffset{3.25f, -1.5f, 0.75f};

void set_header(std::size_t offset, std::uintptr_t begin, std::size_t count,
                std::size_t element_size, std::size_t capacity) {
    NativeVectorHeader header{};
    const auto base = reinterpret_cast<std::uintptr_t>(fake_tessellator.data());
    header.begin = base + begin;
    header.end = header.begin + count * element_size;
    header.capacity = header.begin + capacity * element_size;
    std::memcpy(fake_tessellator.data() + offset, &header, sizeof(header));
}

void initialize_mesh(bool with_pbr = false) {
    current_positions = 0;
    set_header(NativeMeshLayout::positions, kPositions, 0, sizeof(Vec3), 512);
    set_header(NativeMeshLayout::normals, 0, 0, 16, 512);
    set_header(NativeMeshLayout::colors, 0, 0, 4, 512);
    set_header(NativeMeshLayout::pbr_indices, (with_pbr || emit_pbr) ? kPbr : 0, 0, sizeof(std::uint16_t), 512);
    for (std::size_t i=0;i<3;++i)
        set_header(NativeMeshLayout::texture_uv0+i*NativeMeshLayout::texture_uv_stride,
                   i==0?kUv0:0, 0, sizeof(std::array<float,2>), 512);
    std::memcpy(fake_tessellator.data()+kOffset,&kTransformOffset,sizeof(kTransformOffset));
}

void append_position(const Vec3& p) {
    auto* base = reinterpret_cast<Vec3*>(fake_tessellator.data()+kPositions);
    base[current_positions++] = p;
    set_header(NativeMeshLayout::positions,kPositions,current_positions,sizeof(Vec3),512);
    auto* uv = reinterpret_cast<std::array<float,2>*>(fake_tessellator.data()+kUv0);
    uv[current_positions-1] = {0.0f,0.0f};
    set_header(NativeMeshLayout::texture_uv0,kUv0,current_positions,sizeof(std::array<float,2>),512);
    if (emit_pbr) {
        auto* pbr = reinterpret_cast<std::uint16_t*>(fake_tessellator.data()+kPbr);
        pbr[current_positions-1] = 0;
        set_header(NativeMeshLayout::pbr_indices,kPbr,current_positions,sizeof(std::uint16_t),512);
    }
}

bool fake_native_tessellate(void* owner,void* stream,const void* block,
                            const BlockPos* position,std::uint32_t mask,const void* optional) {
    assert(owner==fake_block_tessellator.data());
    assert(stream==fake_tessellator.data());
    assert(block!=nullptr);
    assert(position && position->x==kPosition.x && position->y==kPosition.y && position->z==kPosition.z);
    assert(mask==0x3fu && optional==nullptr);

    const auto* bytes=static_cast<const std::byte*>(owner);
    Aabb bounds{};
    std::memcpy(&bounds,bytes+CurrentShapeLayout::bounds,sizeof(bounds));
    assert(valid_aabb(bounds));

    const Vec3 local_origins[]={
        {block_local_coordinate(position->x),block_local_coordinate(position->y),block_local_coordinate(position->z)},
        {static_cast<float>(position->x),static_cast<float>(position->y),static_cast<float>(position->z)},
        {static_cast<float>(position->x)+kTransformOffset.x,
         static_cast<float>(position->y)+kTransformOffset.y,
         static_cast<float>(position->z)+kTransformOffset.z}
    };
    const Vec3 origin=local_origins[2];
    const float x0=bounds.min.x,x1=bounds.max.x;
    const float y0=bounds.min.y,y1=bounds.max.y;
    const float z0=bounds.min.z,z1=bounds.max.z;
    const std::array<std::array<Vec3,4>,6> quads{{
        {{{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}}},
        {{{x0,y0,z1},{x0,y1,z1},{x0,y1,z0},{x0,y0,z0}}},
        {{{x0,y1,z0},{x1,y1,z0},{x1,y1,z1},{x0,y1,z1}}},
        {{{x0,y0,z1},{x1,y0,z1},{x1,y0,z0},{x0,y0,z0}}},
        {{{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}}},
        {{{x1,y0,z1},{x1,y1,z1},{x0,y1,z1},{x0,y0,z1}}}
    }};
    if (fail_after_partial_append) {
        append_position({origin.x+x0,origin.y+y0,origin.z+z0});
        return false;
    }

    for (const auto& quad:quads) {
        for (const auto& p:quad) append_position({origin.x+p.x,origin.y+p.y,origin.z+p.z});
    }
    if(corrupt_quad){
        auto* pos_data=reinterpret_cast<Vec3*>(fake_tessellator.data()+kPositions);
        pos_data[current_positions-1].x+=0.25f;
    }
    return true;
}

void reset() {
    fake_block_tessellator.fill(std::byte{});
    fake_tessellator.fill(std::byte{});
    initialize_mesh();
    fail_after_partial_append=false;
    corrupt_quad=false;
    emit_pbr=false;
}
}

int main() {
    ChestBakeOptions options{};
    options.atlas={0.125f,0.25f,0.625f,0.75f};

    reset();
    int fake_block=1;
    const auto good=bake_closed_single_chest(
        fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
        ChestFacing::South,options,&fake_native_tessellate);
    assert(good==ChestBakeStatus::Ok);
    auto snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
    assert(snapshot.valid);
    assert(snapshot.counts.positions==72);
    assert(snapshot.counts.texture_uvs[0]==72);
    auto positions=mesh_positions(snapshot);
    auto uvs=mesh_uvs(snapshot);
    assert(positions.size()==72 && uvs.size()==72);
    for(const auto& uv:uvs){
        assert(uv[0]>=options.atlas.u0 && uv[0]<=options.atlas.u1);
        assert(uv[1]>=options.atlas.v0 && uv[1]<=options.atlas.v1);
    }
    // The body top, lid bottom and latch rear are hidden: three degenerate quads.
    unsigned degenerate=0;
    for(std::size_t i=0;i<positions.size();i+=4){
        const auto& a=positions[i];
        const auto& b=positions[i+1];
        const auto& c=positions[i+2];
        const auto& d=positions[i+3];
        if(a.x==b.x&&a.y==b.y&&a.z==b.z
           &&a.x==c.x&&a.y==c.y&&a.z==c.z
           &&a.x==d.x&&a.y==d.y&&a.z==d.z)++degenerate;
    }
    assert(degenerate==3);

    constexpr ChestFacing facings[]={ChestFacing::South,ChestFacing::West,ChestFacing::North,ChestFacing::East};
    for(auto facing:facings){
        reset();
        const auto status=bake_closed_single_chest(
            fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
            facing,options,&fake_native_tessellate);
        assert(status==ChestBakeStatus::Ok);
        snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
        assert(snapshot.valid&&snapshot.counts.positions==72);
    }

    reset();
    fail_after_partial_append=true;
    const auto emission_failure=bake_closed_single_chest(
        fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
        ChestFacing::South,options,&fake_native_tessellate);
    assert(emission_failure==ChestBakeStatus::NativeEmissionFailed);
    snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
    assert(snapshot.valid&&snapshot.counts.positions==0&&snapshot.counts.texture_uvs[0]==0);

    reset();
    corrupt_quad=true;
    const auto map_failure=bake_closed_single_chest(
        fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
        ChestFacing::South,options,&fake_native_tessellate);
    assert(map_failure==ChestBakeStatus::AtlasMappingFailed);
    snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
    assert(snapshot.valid&&snapshot.counts.positions==0&&snapshot.counts.texture_uvs[0]==0);

    reset();
    emit_pbr=true;
    const auto missing_pbr=bake_closed_single_chest(
        fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
        ChestFacing::South,options,&fake_native_tessellate);
    assert(missing_pbr==ChestBakeStatus::MissingPbrHandle);
    snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
    assert(snapshot.valid&&snapshot.counts.positions==0&&snapshot.counts.pbr_indices==0);

    reset();
    emit_pbr=true;
    options.pbr_handle_valid=true;
    options.pbr_handle=37;
    const auto with_pbr=bake_closed_single_chest(
        fake_block_tessellator.data(),fake_tessellator.data(),&fake_block,kPosition,
        ChestFacing::North,options,&fake_native_tessellate);
    assert(with_pbr==ChestBakeStatus::Ok);
    snapshot=NativeMeshView(fake_tessellator.data()).snapshot();
    assert(snapshot.valid&&snapshot.counts.pbr_indices==72);
    const auto* pbr_result=snapshot.streams.pbr_indices;
    for(std::size_t i=0;i<snapshot.counts.pbr_indices;++i) assert(pbr_result[i]==37);
}
