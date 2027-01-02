#pragma once

#include <cstdint>
#include <string_view>

namespace osmium::block_entity_assets {
enum class ChestTexture : std::uint8_t {
    Normal, DoubleNormal, Trapped, TrappedDouble, Ender,
    CopperDefault, CopperDefaultDouble, CopperExposed, CopperExposedDouble,
    CopperWeathered, CopperWeatheredDouble, CopperOxidized, CopperOxidizedDouble
};
struct ChestTextureAsset {
    std::string_view color, texture_set, mers;
    bool double_chest = false;
};
constexpr ChestTextureAsset chest_texture_asset(ChestTexture texture) noexcept {
    switch (texture) {
    case ChestTexture::Normal: return {"resource_pack/textures/entity/chest/normal.png","resource_pack/textures/entity/chest/normal.texture_set.json","resource_pack/textures/entity/chest/normal_mers.tga",false};
    case ChestTexture::DoubleNormal: return {"resource_pack/textures/entity/chest/double_normal.png","resource_pack/textures/entity/chest/double_normal.texture_set.json","resource_pack/textures/entity/chest/double_normal_mers.tga",true};
    case ChestTexture::Trapped: return {"resource_pack/textures/entity/chest/trapped.png","resource_pack/textures/entity/chest/trapped.texture_set.json","resource_pack/textures/entity/chest/trapped_mers.tga",false};
    case ChestTexture::TrappedDouble: return {"resource_pack/textures/entity/chest/trapped_double.png","resource_pack/textures/entity/chest/trapped_double.texture_set.json","resource_pack/textures/entity/chest/trapped_double_mers.tga",true};
    case ChestTexture::Ender: return {"resource_pack/textures/entity/chest/ender.png","resource_pack/textures/entity/chest/ender.texture_set.json","resource_pack/textures/entity/chest/ender_mers.tga",false};
    case ChestTexture::CopperDefault: return {"resource_pack/textures/entity/chest/copper_default.png","resource_pack/textures/entity/chest/copper_default.texture_set.json","resource_pack/textures/entity/chest/copper_default_mers.tga",false};
    case ChestTexture::CopperDefaultDouble: return {"resource_pack/textures/entity/chest/copper_default_double.png","resource_pack/textures/entity/chest/copper_default_double.texture_set.json","resource_pack/textures/entity/chest/copper_default_double_mers.tga",true};
    case ChestTexture::CopperExposed: return {"resource_pack/textures/entity/chest/copper_exposed.png","resource_pack/textures/entity/chest/copper_exposed.texture_set.json","resource_pack/textures/entity/chest/copper_exposed_mers.tga",false};
    case ChestTexture::CopperExposedDouble: return {"resource_pack/textures/entity/chest/copper_exposed_double.png","resource_pack/textures/entity/chest/copper_exposed_double.texture_set.json","resource_pack/textures/entity/chest/copper_exposed_double_mers.tga",true};
    case ChestTexture::CopperWeathered: return {"resource_pack/textures/entity/chest/copper_weathered.png","resource_pack/textures/entity/chest/copper_weathered.texture_set.json","resource_pack/textures/entity/chest/copper_weathered_mers.tga",false};
    case ChestTexture::CopperWeatheredDouble: return {"resource_pack/textures/entity/chest/copper_weathered_double.png","resource_pack/textures/entity/chest/copper_weathered_double.texture_set.json","resource_pack/textures/entity/chest/copper_weathered_double_mers.tga",true};
    case ChestTexture::CopperOxidized: return {"resource_pack/textures/entity/chest/copper_oxidized.png","resource_pack/textures/entity/chest/copper_oxidized.texture_set.json","resource_pack/textures/entity/chest/copper_oxidized_mers.tga",false};
    case ChestTexture::CopperOxidizedDouble: return {"resource_pack/textures/entity/chest/copper_oxidized_double.png","resource_pack/textures/entity/chest/copper_oxidized_double.texture_set.json","resource_pack/textures/entity/chest/copper_oxidized_double_mers.tga",true};
    }
    return {};
}
constexpr std::uint64_t chest_texture_key(ChestTexture texture) noexcept {
    const auto path = chest_texture_asset(texture).color;
    if (path.empty()) return 0;
    std::uint64_t hash = 14695981039346656037ull;
    for (char byte : path) { hash ^= static_cast<std::uint8_t>(byte); hash *= 1099511628211ull; }
    return hash ? hash : 1;
}
} // namespace osmium::block_entity_assets
