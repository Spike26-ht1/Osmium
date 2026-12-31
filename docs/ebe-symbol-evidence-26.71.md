# EBE — inventário de evidências de símbolos (Bedrock 26.71)

## Identidade do binário analisado

Fonte: `libminecraftpe.so` extraída do arquivo `lib.zip` fornecido para esta análise.

- ELF: 64-bit, AArch64
- Build ID: `fe42af0577971740c92ff18cd32978ef4287d824`
- SHA-256: `21678d9c22d6958ca4ae6f6e16e0cd588156a70ca5ad298fb56f2711a852d2f4`

Toda referência de endereço abaixo é específica desse binário. Não transportar para outra versão/build sem repetir a validação.

## Entradas exatas relevantes encontradas em `simbolos_ebe.txt`

As strings abaixo foram copiadas literalmente do arquivo fornecido. A presença de um nome no arquivo não prova, por si só, que ele seja uma função exportada ou um ponto de hook.

| Entrada literal | Classificação | Uso permitido nesta etapa |
|---|---|---|
| `BlockActorData` | Nome de tipo/dado | Referência semântica; não é função de renderização comprovada. |
| `BlockEntity` | Nome de tipo | Referência semântica; não é função de renderização comprovada. |
| `Chest` | Nome/identificador de conteúdo | Não é função de renderização comprovada. |
| `EnderChest` | Nome/identificador de conteúdo | Não é função de renderização comprovada. |
| `trappedChest` | Identificador de conteúdo | Não é função de renderização comprovada. |
| `enderChest` | Identificador de conteúdo | Não é função de renderização comprovada. |
| `MinecartChest` | Nome de conteúdo | Não é função de renderização comprovada. |
| `void mce::framebuilder::FrameBuilder::insert(const TDescription &) [TDescription = mce::framebuilder::RenderBlockSelectionOverlayBlockEntityDescription]` | Método de inserção de descrição de overlay de seleção | Não usar como renderer de baú. A especialização nomeada é de overlay de seleção, não de geometria do baú. |

## Rota nativa comprovada por desassembly do ELF

A lista textual acima não contém um símbolo nomeado de renderer de baú. Entretanto, a inspeção do ELF fornecido identificou uma rota nativa compartilhada por dois callsites de renderização:

- Helper nativo sem nome de símbolo comprovado: RVA `0x9fa1f64`.
- Callsite do renderer de Chest: BL em RVA `0x9fb10c0`, opcode observado `0x97ffc3a9`; return PC `0x9fb10c4`.
- Callsite do renderer de Shulker Box: BL em RVA `0x9fbfa94`, opcode observado `0x97ff8934`; return PC `0x9fbfa98`.

Os dois BL resolvem para o mesmo helper. Isso é evidência de uma rota compartilhada, não um nome de símbolo. O probe de runtime atual classifica as chamadas pelos return PCs exatos e encaminha os argumentos nativos sem alteração.

## Limites de segurança e estado

- Não foi encontrado no arquivo textual um nome de função como `ChestBlockActorRenderer`, `BlockActorRenderDispatcher` ou equivalente.
- Não inferir assinatura C++ a partir de nomes de tipos.
- O endereço candidato em `vtable + 0xc8` ainda não está identificado como método de inserção do FrameBuilder; não o tratar como tal.
- Não cancelar a renderização nem substituir comandos do RenderDragon nesta etapa.
- Não implementar batching até identificar e validar o contrato do objeto/descrição/geometry usado pela rota nativa.
- RenderDragon continua sendo o renderer autoritativo.

## Build de validação associada

A workflow ARM64 da branch `development/26.71` habilita `OSMIUM_EBE_NATIVE_ROUTE_AUDIT=ON` e mantém `OSMIUM_EBE_SUBMISSION_AUDIT=OFF`. A build resultante valida a compilação e empacotamento do probe de rota nativa; a execução no dispositivo ainda é necessária para validar os logs em runtime.

