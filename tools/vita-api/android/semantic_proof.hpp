#pragma once
#include <cstdint>
namespace vita {
// Exact 26.71 Build ID fe42af0577971740c92ff18cd32978ef4287d824.
// Vtable relocation + constructor ADRP/ADD + asset reference + render entry.
struct BlockProof { const char* name; uintptr_t table,entry,ctor,asset,asset_string; uint32_t entry_words[12],ctor_words[2],asset_words[2]; const char* text; };
inline constexpr BlockProof block_proofs[]={
 {"banner",0x13ba7140,0x9f9de88,0x9fa5cbc,0x9fa5ea8,0x22eeeb9,{0xd107c3ffu,0xfd00bbeau,0x6d1823e9u,0xa9197bfdu,0xa91a6ffcu,0xa91b67fau,0xa91c5ff8u,0xa91d57f6u,0xa91e4ff4u,0x910643fdu,0xd53bd05au,0xf9401748u},{0xd004e008u,0x91050108u},{0xb0fc1a41u,0x913ae421u},"textures/entity/banner/banner_"},
 {"bell",0x13ba7200,0x9fa2180,0x9fa7330,0x9fa73a0,0x1f043c6,{0xd104c3ffu,0xfd005beau,0x6d0c23e9u,0xa90d7bfdu,0xa90e6ffcu,0xa90f67fau,0xa9105ff8u,0xa91157f6u,0xa9124ff4u,0x910343fdu,0xd53bd05bu,0xaa0003f3u},{0x9004e008u,0x91080108u},{0xb0fbfae1u,0x910f1821u},"textures/entity/bell/bell"},
 {"chest",0x13ba72c0,0x9fb0504,0x9faef84,0x9faf128,0x208086e,{0xd10503ffu,0x6d0c2bebu,0x6d0d23e9u,0xa90e7bfdu,0xa90f6ffcu,0xa91067fau,0xa9115ff8u,0xa91257f6u,0xa9134ff4u,0x910383fdu,0xd53bd054u,0xaa0003fau},{0xb004dfc8u,0x910b0108u},{0xb0fc0681u,0x9121b821u},"textures/entity/chest/double_normal"},
 {"conduit",0x13ba7340,0x9fb1394,0x9fa6adc,0x9fa6b70,0x2080892,{0x6db63befu,0x6d0133edu,0x6d022bebu,0x6d0323e9u,0xa9047bfdu,0xa9056ffcu,0xa90667fau,0xa9075ff8u,0xa90857f6u,0xa9094ff4u,0x910103fdu,0xd10cc3ffu},{0xb004e008u,0x910d0108u},{0xd0fc06c1u,0x91224821u},"textures/blocks/conduit_base"},
 {"enchanting_table",0x13ba7690,0x9fb642c,0x9fa2b24,0x9fa2b98,0x20a12d3,{0xd10403ffu,0x6d0733edu,0x6d082bebu,0x6d0923e9u,0xa90a7bfdu,0xf9005bfbu,0xa90c67fau,0xa90d5ff8u,0xa90e57f6u,0xa90f4ff4u,0x910283fdu,0xd53bd05bu},{0xb004e028u,0x911a4108u},{0xf0fc07e1u,0x910b4c21u},"textures/entity/enchanting_table_book"},
 {"shulker_box",0x13ba7830,0x9fbed20,0x9fa4374,0x9fa43ac,0x201c5ee,{0xd10403ffu,0x6d0923e9u,0xa90a7bfdu,0xa90b6ffcu,0xa90c67fau,0xa90d5ff8u,0xa90e57f6u,0xa90f4ff4u,0x910283fdu,0xf9000fe0u,0xd53bd055u,0xaa0103e0u},{0xf004e008u,0x9120c108u},{0x90fc03c9u,0x9117b929u},"shulker_box.skinning"},
 {"sign",0x13ba7870,0x9fc0210,0x9fb6c24,0x9fb6ca4,0x20a36cb,{0xd10483ffu,0xfd0053eau,0x6d0b23e9u,0xa90c7bfdu,0xa90d6ffcu,0xa90e67fau,0xa90f5ff8u,0xa91057f6u,0xa9114ff4u,0x910303fdu,0xd53bd05cu,0xaa0003f4u},{0xb004df88u,0x9121c108u},{0xb0fc0769u,0x911b2d29u},"sign.skinning"},
};
// EBE geometry ingress recovered from the supplied Bedrock 26.71 ELF.
inline constexpr uintptr_t block_geometry_emit_rva=0x989be5c;
inline constexpr uint32_t block_geometry_emit_words[]={
 0xd101c3ffu,0xa9057bfdu,0xf90033f3u,0x910143fdu,0xd53bd053u,
 0xf940166au,0xf81f83aau,0xa94b2c4au,0xeb0b015fu,0x54000180u
};
inline constexpr uintptr_t block_geometry_chest_calls[]={
 0x9fc27a0,0x9fc281c,0x9fc2898,0x9fc2c54,0x9fc2cd0,
 0x9fc2d4c,0x9fc2dc8,0x9fc2e44,0x9fc2ec0,0x9fc2f3c
};
inline constexpr uintptr_t block_geometry_shulker_calls[]={
 0x9fc3108,0x9fc3180,0x9fc3308,0x9fc3380,0x9fc33f8
};
// Exact native instance writer and its EBE transform callsite, same 26.71 ELF.
inline constexpr uintptr_t block_instance_writer_rva=0x9870768;
inline constexpr uint32_t block_instance_writer_words[]={
 0xa9432808u,0x93407c29u,0xcb08014au,0xeb8a113fu,
 0x54000c42u,0xd37ced29u,0xf8696908u,0xb4000be8u,
 0x3940a009u,0x3940010au,0x2a030129u,0x2a03014au
};
inline constexpr uintptr_t block_instance_writer_calls[]={0x989c244,0x989c910};
// FrameBuilder::insert(RenderChunkGeometryDescription), exact Bedrock 26.71.
inline constexpr uintptr_t framebuilder_chunk_geometry_insert_rva=0x8d5818c;
inline constexpr uint32_t framebuilder_chunk_geometry_insert_words[]={
 0xd10183ffu,0xa9037bfdu,0xa90457f6u,0xa9054ff4u,
 0x9100c3fdu,0xd53bd055u,0xaa0103f3u,0xaa0003f4u,
 0xf94016a8u,0xf81f83a8u,0xd005a288u,0x91048108u
};
inline constexpr uintptr_t framebuilder_chunk_geometry_caller_rva=0x8d57fe4;
inline constexpr uint32_t framebuilder_chunk_geometry_description_arg_word=0x9103c3e1u;
inline constexpr uint32_t framebuilder_chunk_geometry_builder_arg_word=0xaa1503e0u;
inline constexpr uint32_t framebuilder_chunk_geometry_call_word=0x9400006au;
inline constexpr uint32_t framebuilder_chunk_geometry_after_call_word=0xb941cbe8u;
inline constexpr uintptr_t framebuilder_chunk_geometry_return_instruction_offset=0x88;
inline constexpr uint32_t framebuilder_chunk_geometry_return_word=0xd65f03c0u;
inline constexpr uintptr_t framebuilder_header_string_rva=0x1fd298e;
inline constexpr uintptr_t framebuilder_chunk_insert_name_rva=0x1fd2aa2;
inline constexpr uintptr_t framebuilder_insert_log_label_rva=0x20a0f84;
inline constexpr uintptr_t framebuilder_chunk_geometry_return_rva=0x8d57fe8;
inline constexpr uintptr_t normal_rva=0x9863088; inline constexpr uint32_t normal_words[]={0xa9ba7bfdu,0xa9016ffcu,0xa90267fau,0xa9035ff8u,0xa90457f6u,0xa9054ff4u,0x910003fdu,0xaa0003f7u,0xaa0403e0u,0xaa0403f3u,0xaa0303f4u,0xaa0203f5u,0xaa0103f6u,0x9574a243u};
inline constexpr uintptr_t alternate_rva=0x9862da0; inline constexpr uint32_t alternate_words[]={0xd101c3ffu,0xa9017bfdu,0xa9026ffcu,0xa90367fau,0xa9045ff8u,0xa90557f6u,0xa9064ff4u,0x910043fdu,0x39462008u,0x34001088u,0xf9400868u,0xaa0303f4u,0xb4001028u,0xb9400048u,0xaa0203f5u,0x7100191fu,0x54000fa8u,0xaa0003f6u,0xaa0403e0u,0xaa0403f3u,0xaa0103f7u,0x9574a2f5u};
inline constexpr uintptr_t position_rva=0xf589db8; inline constexpr uint32_t position_words[]={0xf9411800u,0xd65f03c0u};
inline constexpr uintptr_t bounds_rva=0xf58ded4; inline constexpr uint32_t bounds_words[]={0xf9411c00u,0xd65f03c0u};
inline constexpr uintptr_t category_rva=0xf59cfa0; inline constexpr uint32_t category_words[]={0xb9422800u,0xd65f03c0u};
inline constexpr uintptr_t type_rva=0xf58b9c8; inline constexpr uint32_t type_words[]={0xa9bf7bfdu,0x910003fdu,0xf9400809u,0x5294832au,0x72a9ed6au,0xa943a12bu};
inline constexpr uintptr_t normal_calls[]={0x98626c0,0x98626ec,0x9862718,0x9862744,0x9862770};
inline constexpr uint32_t normal_edges[5][3]={{0xb81103bfu,0x94000272u,0xaa1903e0u},{0xb81103b5u,0x94000267u,0xaa1903e0u},{0xb81103b5u,0x9400025cu,0xaa1903e0u},{0xb81103b5u,0x94000251u,0xaa1903e0u},{0xb81103b5u,0x94000246u,0xf9400280u}};
inline constexpr uintptr_t alternate_calls[]={0x9861d94,0x9861dc0,0x9861dec,0x9861e18,0x9861e44};
inline constexpr uint32_t alternate_edges[5][3]={{0xb81103bfu,0x94000403u,0xaa1903e0u},{0xb81103b3u,0x940003f8u,0xaa1903e0u},{0xb81103b3u,0x940003edu,0xaa1903e0u},{0xb81103b3u,0x940003e2u,0xaa1903e0u},{0xb81103b3u,0x940003d7u,0xb94017f6u}};
}
