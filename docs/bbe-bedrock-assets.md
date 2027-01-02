# Bedrock sample assets for the BBE path

The texture catalogue is pinned to Mojang's `bedrock-samples` main commit
`8f675ac1018d3c170a8cc1027421275c7867ad2b` (2026-12-08).

## Chest texture families

The Block Entity textures live under `resource_pack/textures/entity/chest/`:
`normal`, `double_normal`, `trapped`, `trapped_double`, `ender`, plus
single/double variants of `copper_default`, `copper_exposed`,
`copper_weathered`, and `copper_oxidized`. The texture-set JSON files
reference the corresponding color map and, where published, MERS maps.
For example, `normal.texture_set.json` maps `normal.png` to `normal_mers`.

Do not confuse these with the separate block textures
`resource_pack/textures/blocks/chest_front.png`, `chest_side.png`, and
`chest_top.png`. They are different assets.

## Geometry boundary

The sample tree does not publish `chest.geo.json` under
`resource_pack/models/entity/`, and the `resource_pack/models/blocks/`
listing contains no model files. The published `shulker.geo.json` is an
entity model; it is not proof that the Shulker Box Block Entity uses it.

Therefore these samples provide texture identities, not the Chest Block
Entity's RenderDragon vertex/index buffers, UV layout, native atlas handle,
render pass, light/AO data, or animation state. Those still must be acquired
from the running Bedrock renderer before native submission can be replaced.

## Batching contract

`src/block_entity_assets.hpp` provides stable CPU-side identifiers for the
published chest texture variants. These identifiers can populate
`block_entity_batch::MaterialKey::texture` only after a future runtime
adapter verifies the corresponding native material. They are not GPU handles.

`block_entity_batch::Builder` now keeps equal `MaterialKey` meshes in one
contiguous group even when other materials arrive between them. This allows
a future adapter to submit one range per compatible material group. This
change is CPU staging only: it does not enable a RenderDragon/FrameBuilder
adapter, and the vanilla renderer remains responsible for visible rendering.
