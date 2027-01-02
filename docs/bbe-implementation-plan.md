# BBE — plano de implementação para Bedrock 26.71

## Objetivo

Implementar um caminho híbrido inspirado no Better Block Entities: Block Entities estáticas elegíveis deixam de ser submetidas individualmente e passam a fazer parte da geometria de chunks; entidades animadas continuam no caminho nativo do RenderDragon. A primeira prova é somente o baú vanilla. Não criar um renderer paralelo e não remover a renderização nativa antes de a substituição estar comprovada.

## Diagnóstico de organização

O trabalho anterior misturou quatro problemas diferentes: identificação do renderer do Block Entity, captura de geometria, integração no builder do chunk e redução/medição de draw calls. Hooks de auditoria e deduplicação de writes foram tratados como avanço do BBE, mas nenhum deles, isoladamente, produz geometria estática dentro do mesh do chunk.

A regra daqui em diante é manter cada camada separada e só avançar quando houver uma prova objetiva de saída para a camada anterior.

## Referência de implementação: BedrockTools v1.5.18

Referência fixada: `QYCottage/BedrockTools`, tag `v1.5.18`, commit `590e49e76baca84b993c681a6ce2b55f7b777ed9`.

Arquivos relevantes:
- `src/core/TerrainBuild.hpp` e `src/core/TerrainBuild.cpp`: hook de `RenderChunkGeometryBuild`, contexto de build thread-local e invalidação diferida com `RenderChunkCoordinatorSetAllDirty`.
- `include/bedrocktools/sdk/render/ChunkMesh.hpp`: wrappers de `RenderChunkBuilder`, `Tessellator`, `MeshData` e `RenderChunkGeometry`.
- `include/bedrocktools/sdk/offsets/Render.hpp`: offsets de Tessellator, MeshData e RenderChunkBuilder.
- `include/bedrocktools/memory/Signatures.hpp` e `src/sdk/memory/Signatures.cpp`: catálogo de assinaturas, incluindo TessellatorBegin/Color/Vertex e RenderChunkGeometryBuild.

O SDK é uma referência de acesso, não uma implementação pronta de BBE. O wrapper de MeshData expõe posições, cores e UVs, mas não oferece uma API completa documentada para índices/topologia, material, render pass, ownership ou publicação de geometria de Block Entity. Assinaturas e offsets do SDK precisam ser validados contra o Build ID exato do Minecraft 26.71 antes de uso.

## Arquitetura-alvo

1. **Contexto do chunk:** reutilizar/adaptar o padrão TerrainBuild: entrar no escopo somente durante um build nativo válido de chunk; guardar builder/geometry em contexto thread-local; nunca reter esses ponteiros após o escopo.
2. **Origem da geometria:** descobrir como o modelo do baú vanilla emite vértices durante a renderização. Correlacionar a emissão com o callback nativo do baú e capturar somente dados por valor. A captura precisa identificar posição, UV, cor/luz, topologia e material/render pass.
3. **Reutilização do pipeline:** preferir emitir a geometria pelo Tessellator/builder nativo e pelo estado de material nativo, se a análise do binário provar que esse caminho aceita a geometria do baú. Evitar escrever diretamente em vetores internos de MeshData enquanto topologia e ownership não estiverem provados.
4. **Publicação/invalidação:** reconstruir chunks por mecanismo nativo. Mudança de bloco, dimensão, mundo, textura, estado do baú ou animação invalida a representação estática.
5. **Transição híbrida:** estático = representação no chunk; animação ativa = remover/invalidate a representação estática e deixar o renderer nativo desenhar; fim da animação = reconstruir e só então voltar ao caminho estático. Nunca permitir duplicação nem lacuna visual.
6. **Medição:** contar submissões reais do backend/RenderDragon e comparar CPU/GPU/frame pacing. Contadores de writer, vertices capturados ou chamadas de hook não são prova de redução de draw calls.

## Escopo e critérios de parada

- Escopo inicial: baú vanilla simples, sem baú duplo, variantes, baú preso, Ender ou cobre até a primeira prova funcionar.
- O renderer nativo permanece ativo durante toda a fase de captura e integração experimental.
- Não adicionar mais hooks de auditoria sem uma pergunta técnica específica e um resultado esperado.
- Não chamar staging CPU de integração RenderDragon.
- Não ativar deduplicação de instâncias como se fosse BBE: ela não incorpora geometria ao mesh do chunk.
- Se o builder nativo não aceitar a geometria de Block Entity com material e topologia corretos, parar esse caminho e procurar a API/abstração interna correta; não continuar acumulando offsets ou escrever num buffer incompleto.

## Próxima tarefa concreta

Produzir uma prova mínima no código, não outra rodada genérica de logs: dentro do escopo real de `RenderChunkGeometryBuild`, determinar se a emissão do modelo do baú pode ser direcionada ao Tessellator do builder com o mesmo material e render pass do caminho nativo. O resultado deve ser binário: caminho de emissão comprovado e geometria visível, ou caminho rejeitado com a chamada/estrutura que faltou provar. Só depois disso implementar a transição estático/animado.

## Limitação atual conhecida

O código de Osmium tem staging CPU em `block_entity_batch.hpp` e capturas/auditorias em headers separados. Isso ainda não constitui um adaptador RenderDragon. O grafo Graphify consultado estava no commit `e88849ab133235db7ee61785ea9b3fe583630266` da branch padrão, enquanto o trabalho ativo está em `development/26.71`; portanto, seus resultados não devem ser tratados como retrato atualizado dessa branch.
