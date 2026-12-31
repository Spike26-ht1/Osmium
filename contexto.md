# Contexto do Projeto Osmium

> Documento de referência persistente para desenvolvimento, revisão de código, otimização e continuidade entre sessões. A prioridade do projeto é aumentar o FPS real do Minecraft Bedrock em dispositivos Android de gama baixa, sem comprometer a estabilidade, a simulação ou a correção visual.

## 1. Objetivo e critérios de sucesso

Osmium é um mod nativo de otimização para Minecraft Bedrock Edition no Android. Seu propósito não é aumentar artificialmente o número mostrado pelo contador de FPS. O projeto deve reduzir trabalho efetivo de CPU e GPU, diminuir picos de frame time, controlar o uso de memória e evitar operações gráficas desnecessárias.

### Objetivo principal

**Garantir o maior FPS estável possível em hardware Android limitado**, especialmente aparelhos com CPU modesta, GPU integrada, pouca RAM disponível e largura de banda de memória restrita.

### Critérios para aceitar uma otimização

1. Redução mensurável de trabalho de CPU, GPU, chamadas de desenho, consultas ou transferências de dados.
2. Melhora de frame time médio e, principalmente, dos percentis p95/p99; não basta melhorar apenas a média de FPS.
3. Ausência de pop-in indevido, geometria ausente, iluminação incorreta, corrupção de textura, travamentos ou crashes.
4. Custo da própria otimização menor que o trabalho que ela elimina.
5. Funcionamento comprovado na versão exata do Minecraft alvo.
6. Uso de memória e número de threads compatíveis com aparelhos de baixo desempenho.

Toda feature deve poder ser desativada de forma segura. Recursos experimentais não devem ser habilitados automaticamente em builds de lançamento.

## 2. Plataforma e alvo técnico

| Item | Configuração |
|---|---|
| Jogo | Minecraft Bedrock Edition 26.71 |
| Plataforma | Android |
| ABI | `arm64-v8a` (AArch64) |
| Launcher / carregador | LeviLauncher / Preloader |
| Tipo de mod | Biblioteca nativa carregada como PLMod |
| Linguagem | C++20 |
| API gráfica usada pelos hooks existentes | EGL e OpenGL ES 3.x |
| Renderização interna | Hooks nativos de renderização do cliente Bedrock / RenderDragon |
| Biblioteca resultante | `osmium_mod.so` |
| Pacote de distribuição | `.levipack` |
| Plataforma mínima de build | Android API 28 |
| STL | `c++_shared` |

Osmium trabalha com hooks de funções nativas e interfaces gráficas do cliente. Não é um resource pack nem um mod Java/Fabric. Não transportar offsets ou padrões de assinatura de Minecraft Java para este projeto.

## 3. Repositório e estado de referência

- Repositório: `Spike26-ht1/Osmium`
- Branch de desenvolvimento: `development/26.71`
- Branch principal: `main`
- Versão de projeto declarada no CMake: `1.2`
- Workflow principal: `.github/workflows/build.yml`
- Build de distribuição: Ubuntu 24.04 + Android NDK, ARM64.
- Commit consultado durante a criação deste contexto: `454f5372c25041a05b885ff6544f6fd1ee3be7e0` (ajuste dos avisos de licença e empacotamento). Sempre consultar o HEAD real antes de iniciar nova alteração; este identificador é uma referência da sessão, não uma garantia de que continuará sendo o HEAD.

### Organização principal

```text
Osmium/
├── .github/workflows/
│   └── build.yml                 # Testes host, ferramentas Rust e build Android ARM64
├── src/
│   ├── main.cpp                  # Ciclo de vida PLMod, configuração e integração principal
│   ├── overlay.cpp               # Interface de teste ImGui, interação e HUD
│   ├── overlay.hpp               # API da interface de teste
│   ├── policy.hpp                # Leitura/validação das configurações e políticas puras
│   ├── client_render_policy.hpp  # Políticas de renderização e cálculos de distância
│   ├── occlusion_policy.hpp      # AABB, classificação de voxel, cache e prova conservadora de oclusão
│   ├── visibility_engine.hpp    # Políticas puras de visibilidade
│   ├── chunk_visibility.hpp     # Políticas de visibilidade e conectividade de chunks
│   ├── mesh_policy.hpp          # Políticas de faces/meshes
│   ├── hud_*.hpp                 # Políticas e instrumentação do HUD
│   ├── platform/
│   │   ├── culler.cpp            # Hooks nativos de culling, chunks, block entities e GLES/EGL
│   │   ├── culler.h              # API pública do subsistema de renderização/culling
│   │   ├── native_settings.cpp   # Integração JNI e configurações do jogo
│   │   ├── native_settings.h
│   │   ├── storage.cpp           # Armazenamento/logs
│   │   ├── buffer_reuse.cpp      # Políticas e hooks de buffers
│   │   └── live_state.cpp        # Estado/configuração em runtime
│   └── inject/
│       ├── script_inject.cpp     # Ponte nativa de injeção de script/UI
│       └── osmium_inject_payload.h # Payload gerado no workflow
├── tools/
│   ├── inject/                   # JS de integração OreUI, atlas e testes do payload
│   ├── vita-api/                 # Ferramentas Rust de validação/diagnóstico
│   ├── package.py                # Empacotamento e validação do .levipack
│   └── ...
├── scripts/
│   └── embed_font.py             # Incorporação da fonte Monocraft
├── tests/
│   ├── policy_test.cpp
│   ├── client26_safety_test.cpp
│   └── visibility_test.cpp
├── CMakeLists.txt
├── README.md
└── contexto.md                   # Este documento
```

A lista acima representa os módulos principais identificados no CMake e nos arquivos consultados. Antes de editar qualquer arquivo, conferir o conteúdo atual no branch de destino. Não assumir que este mapa substitui a árvore atual do Git.

## 4. Ciclo de vida e build

O Preloader carrega a biblioteca e chama os exports PLMod:

- `PLMod_Load`: valida informações do carregador, configura diretórios e inicializa logs.
- `PLMod_Enable`: carrega configuração, instala hooks e ativa recursos disponíveis.
- `PLMod_Disable`: desativa recursos e restaura estado de configuração do mod.
- `PLMod_Unload`: encerra o ciclo de vida e fecha logs.

A build de Android deve manter:

```text
ANDROID_ABI=arm64-v8a
ANDROID_PLATFORM=android-28
ANDROID_STL=c++_shared
CMAKE_BUILD_TYPE=Release
OSMIUM_RELEASE_BUILD=ON
OSMIUM_ENABLE_DIAGNOSTICS=OFF
```

O workflow fixa o Preloader em `26ff71e48483aeddf2b5657b994ef4ade63e5cc0`, ImGui em `v1.91.9` e Monocraft em `v4.2.1` com verificação do hash do arquivo de fonte. Não trocar dependências ou versões sem validar compatibilidade e atualizar a documentação.

O workflow executa:

1. Testes e build do componente `tools/vita-api`.
2. Testes CMake no host via CTest.
3. Download do SDK Preloader fixado e ImGui.
4. Geração do cabeçalho da fonte incorporada.
5. Verificação do payload OreUI.
6. Build Android ARM64.
7. Verificação dos exports PLMod.
8. Empacotamento e validação do `.levipack`.

Não remover testes, verificações AArch64, exports PLMod ou a verificação de integridade do pacote. Não desativar falhas com `continue-on-error`, `--no-verify` ou remoção de testes.

## 5. Regras de engenharia obrigatórias

1. Nunca inventar símbolo, RVA, offset, assinatura ARM64, layout de objeto, vtable ou ABI.
2. Os offsets de código nativo só podem ser usados quando a versão/build exata estiver identificada e as instruções/call sites correspondentes forem verificadas no ELF.
3. Validar ponteiros, ranges, coordenadas, alinhamento, dimensões e gerações antes de ler memória nativa.
4. Em caso de dado desconhecido, inconsistente, incompleto ou obsoleto, preservar o caminho nativo e renderizar normalmente.
5. Nenhuma alocação dinâmica (`new`, `malloc`, crescimento de `std::vector`/`std::string` ou equivalente) dentro do loop de renderização, da worker de raycasting ou de callbacks de alta frequência.
6. Pré-alocar buffers/filas; iniciar workers fora do loop de render; fazer shutdown ordenado antes do unload.
7. Nunca transferir ponteiros de entidades, `BlockSource`, região, chunk, renderer ou componentes ECS para uma worker sem contrato de lifetime/thread-safety comprovado. Preferir snapshots imutáveis contendo apenas valores.
8. Resultado assíncrono precisa carregar identidade, geração do mundo e revisão da região. Resultado antigo nunca pode ocultar geometria.
9. Não fazer culling de física, colisão, simulação ou lógica de jogo. Tick culling, se implementado, deve limitar-se a trabalho estritamente visual com hook e semântica comprovados.
10. Preservar o fallback vanilla, whitelist de render pass/efeitos especiais, jogadores, entidades desconhecidas, preview/inventário e câmeras alternativas.
11. Log nativo de resolução e aplicação de hook deve usar `__android_log_print`, registrando endereço, prova, código de retorno e ponteiro original. Manter null checks.
12. Uma mudança por commit sempre que possível. Documentar motivo, arquivos, riscos e validação.
13. Não alterar `src/main.cpp` sem autorização explícita para isso. Quando uma integração exigir esse arquivo, primeiro justificar o motivo e delimitar a mudança.
14. Não declarar sucesso visual a partir de testes host ou CI. Teste visual no jogo precisa de confirmação por screenshot/log do dispositivo.
15. Build de lançamento deve manter `OSMIUM_RELEASE_BUILD=ON` e `OSMIUM_ENABLE_DIAGNOSTICS=OFF`.

## 6. Estado atual dos recursos de desempenho

### 6.1 Entity Culling

O código tem hooks nativos para distâncias de entidades, captura de câmera, verificação de AABB conservadora e rotas de submissão. Existem proteções contra jogadores, categorias não reconhecidas, divergência de câmera, dados inválidos e contexto obsoleto.

O caminho principal usa `entity_radius` com valores validados de 24 ou 48 blocos. A implementação está relacionada a hooks da build Bedrock 26.71 e suas instruções/call sites são validados no runtime. Não generalizar os offsets para outra versão do Minecraft.

### 6.2 Block Entity Culling

Há provas de renderização para sete tipos nativos:

- banner;
- bell;
- chest;
- conduit;
- enchanting table;
- shulker box;
- sign.

O hook de distância é aplicado aos renderizadores que passaram a prova. A rota de oclusão de block entity está restrita a tipos verificados; atualmente o código usa `K == 2 || K == 5` para chest e shulker box. O raio de block entities é configurado por `block_radius` e deve manter fallback se o tipo, contexto, origem ou bounds não forem reconhecidos.

### 6.3 Oclusão por blocos

`src/occlusion_policy.hpp` implementa uma prova geométrica conservadora usando AABB e uma seção transversal de voxels. Só bloco conhecido como `OpaqueFull` pode provar oclusão. Bloco transparente, parcial ou desconhecido não pode esconder entidades.

`CellCache` é limitado; `OpenCache` guarda apenas resultados não opacos e é invalidado por geração/janela temporal. `region_occluded()` usa funções nativas verificadas do source/region e um orçamento finito de consultas. Esse trabalho ainda ocorre no caminho de chamada de renderização: não é um pipeline assíncrono DDA.

No commit `8f07665b35437a160d8a67fa10078e8c60b35201`, foi adicionado um cache append-only de quatro vtables `IConstBlockSource`. Ele memoriza os endereços dos métodos nativos de consulta `has` e `get` depois da validação do RELRO e da região executável. A cache guarda somente endereços de código e a identidade numérica da vtable; nunca guarda ponteiros de objetos de mundo. Há métricas `region_ops_cache_hits/misses/rejects`. O cache não muda a semântica de visibilidade e ainda precisa de medição em dispositivo para provar ganho de FPS.

### 6.4 Chunk Culling

O projeto possui hooks de seleção/conectividade e renderização de chunks. O seletor nativo de modo permanece preservado quando não existe prova segura para substituí-lo. O caminho de cave render é experimental e possui gates de câmera, origem, região, AABB e época. Métricas indicam explicitamente rotas desativadas/retiradas; não reativar atalhos aposentados sem novas provas.

### 6.5 Block meshing

Há políticas para faces compartilhadas e Fast Leaves, preservação de faces de suporte e validação de vizinhos/cache. Os caminhos de merge/batch genérico de malhas permanecem limitados ou aposentados quando compatibilidade de UV, iluminação ou material não foi comprovada.

**Isso não é Enhanced Block Entities.** Não existe ainda prova de que os block entities em repouso sejam convertidos em malha estática do chunk. O hook atual de renderização por tipo não fornece, sozinho, garantia de acesso a buffers, UVs, iluminação suave, materiais e invalidação de geometria.

### 6.6 Async DDA e Tick Culling

O código atual não fornece ainda um snapshot imutável e thread-safe de voxel/chunk para uma worker. As funções nativas de consulta de região não podem ser chamadas numa worker apenas porque o binário é ARM64; a segurança de thread e o lifetime do objeto precisam ser demonstrados.

Também não existe hook comprovado para separar animação/atualização visual do tick de simulação. Não ignorar o tick completo.

Qualquer nova implementação assíncrona deve usar fila limitada, snapshots numéricos, revisão/epoch e double-buffering ou filas atômicas. Em caso de fila cheia, snapshot incompleto ou resultado stale, o resultado é **Visible / Keep**. O worker não deve alocar durante o processamento.

## 7. Bibliotecas nativas fornecidas para análise

O arquivo enviado `lib.zip` contém três ELF ARM64. O `libminecraftpe.so` corresponde exatamente à identidade esperada pelo código de provas nativas atual.

| Arquivo | Build ID | SHA-256 |
|---|---|---|
| `libminecraftpe.so` | `fe42af0577971740c92ff18cd32978ef4287d824` | `21678d9c22d6958ca4ae6f6e16e0cd588156a70ca5ad298fb56f2711a852d2f4` |
| `libc++_shared.so` | `7befe631535aa853c4f4ac1293e49dcea34c9b6e` | `cd61762848882a16c8244c964a6f396c0caa0b440588a210ce9cc4ab0e6d9f0c` |
| `libMallocRedirect.so` | `e592d0b34bf7c8a606167ec18520a9dea8513c9f` | `18125f2024ed77e89b209e33b0d1eefb0b93108aba82801b4d6fc8db40dbb635` |

Todos foram identificados como ELF64 AArch64. `libminecraftpe.so` e `libMallocRedirect.so` foram produzidas para Android 26; `libc++_shared.so` informa Android 21. O Build ID de Minecraft coincide com o esperado em `tools/vita-api/android/semantic_proof.hpp` e com as validações do culler.

Esses binários são material de análise, não dependências que devem ser automaticamente incluídas no `.levipack`. Não copiar `libminecraftpe.so` nem substituir a STL usada pelo NDK sem necessidade técnica e validação jurídica/técnica.

## 8. Interface de teste

O projeto possui a UI ImGui antiga e a integração de configurações moderna baseada em OreUI. A UI ImGui foi reativada temporariamente no commit `3824a095d20cb27e6351e18c253605ac74aa81fe`, com correção de limpeza da captura de toque no commit `9e3348f6ced12d5e7baad46fde49d0d80d6f0fe1`.

A UI de teste fica disponível na tela de pausa: o botão Osmium abre o painel; o input é roteado para ImGui por uma fila limitada a 64 eventos, com capacidade reservada fora do frame. Ao desabilitar o mod, a fila, a captura e o retângulo de toque são limpos. A reativação foi compilada com sucesso no workflow 278; ainda falta validar visualmente no dispositivo e conferir o comportamento real do toque em escalas lógicas diferentes.

O painel Advanced informa explicitamente quando Entity hooks, Block Entity hooks e a prova de oclusão estão disponíveis. Async DDA, baked block entity batching e visual tick culling permanecem identificados como não implementados. Não confundir UI de teste com otimização: o custo de desenho da própria interface deve ser pequeno e ela deve poder ser desativada.

## 9. Roadmap recomendado para o foco de FPS

1. Estabelecer baseline reproduzível em um aparelho de baixa gama: FPS médio, frame time p50/p95/p99, uso de CPU/GPU/RAM e cenas de teste iguais.
2. Reativar a UI de teste e expor controles/status reais das features já existentes; não mostrar toggle para recurso indisponível.
3. Desacoplar `entity_radius` e `block_radius` sem quebrar migração da configuração antiga.
4. Identificar no ELF e provar a origem de snapshots voxel/chunk imutáveis e sua revisão/lifetime.
5. Desenvolver worker DDA com filas limitadas e sem alocação no hot path; iniciar apenas depois de existir produtor seguro de snapshots.
6. Testar margem de AABB, histerese e whitelist de efeitos com geometria visual fora dos limites físicos.
7. Identificar hooks visuais exclusivos para animação/interpolação antes de qualquer client-side tick culling.
8. Investigar a geração de malha e o ciclo de vida de materiais/iluminação de cada block entity antes de desenvolver batching estático.
9. Integrar por tipo, começando com um tipo comprovadamente estático; nunca converter todos os tipos em um único passo.
10. Rodar host tests, CI ARM64, build/install no aparelho, teste visual e comparação de métricas antes de considerar uma feature pronta.

## 10. Referências e semântica das features

Entity Culling e Enhanced Block Entities são referências arquiteturais do ecossistema Minecraft Java. Seus conceitos (oclusão assíncrona e modelos baked) podem inspirar o projeto, mas suas APIs, hooks, render queues e classes não são compatíveis diretamente com Minecraft Bedrock Android.

A implementação do Osmium deve ser derivada do binário Bedrock 26.71 fornecido e dos headers/contratos reais do Preloader. Nunca alegar equivalência funcional com esses mods por usar apenas os mesmos nomes de técnicas.

---

## Instrução para futuras sessões

Antes de codificar, leia este arquivo e verifique o branch/HEAD e os arquivos reais. Preserve o objetivo central: FPS real e estável em Android de gama baixa. Priorize alterações pequenas, mensuráveis e reversíveis. Não reativar recursos experimentais ou alterar offsets sem prova no ELF. Na resposta final, listar o que foi alterado, os commits/builds efetivamente verificados, limitações e o que ainda exige teste no dispositivo.

## 10. Estado de desenvolvimento após reativar a UI

Head atual registrado ao escrever esta revisão: `8f07665b35437a160d8a67fa10078e8c60b35201` (`development/26.71`). Commits relevantes da sessão:

- `6c3a7953deb22fa45f3f550e363c4fc4757ef630`: adiciona este arquivo de contexto.
- `3824a095d20cb27e6351e18c253605ac74aa81fe`: reativa a UI ImGui antiga na pausa.
- `9e3348f6ced12d5e7baad46fde49d0d80d6f0fe1`: limpa captura/estado de toque no Disable.
- `8f07665b35437a160d8a67fa10078e8c60b35201`: cacheia os slots verificados da vtable de `IConstBlockSource`.

O workflow 278, no commit `9e3348f6ced12d5e7baad46fde49d0d80d6f0fe1`, concluiu com sucesso: 9 testes Rust, 3 testes host, build Android ARM64, verificação de exports e upload do `.levipack`. O workflow 279 para o cache de vtables está em andamento neste registro; não declarar esse commit validado até conferir a conclusão.

### Próxima etapa segura para Async DDA

O ELF contém uma rotina de conectividade de chunk que percorre 4096 células dentro de um job nativo em worker. A rotina usa um accessor de flag/material, mas o significado exato desse bit ainda não foi provado como opacidade integral. Não usar esse array como snapshot de oclusores sem confirmar a semântica do bit e o mapeamento XYZ com testes de referência.

A rota candidata é capturar somente valores imutáveis durante o job nativo, publicar snapshots de seção com coordenadas, época e revisão, e fazer a travessia DDA em dados próprios do Osmium. A travessia deve tratar qualquer célula desconhecida, seção ausente, snapshot obsoleto, AABB fora do snapshot ou exceção whitelist como visível. Não transferir `RegionBlock`, `BlockSource`, `Actor`, `BlockActor` nem outros ponteiros nativos à worker.

Antes da ativação, provar que todos os caminhos relevantes de alteração de bloco invalidam a revisão do snapshot, que a identidade de entidade é estável e que os buffers são prealocados. Enquanto isso, o culling síncrono existente permanece a referência funcional.


## 11. EBE — estado após o primeiro limite de carga

O primeiro passo de EBE foi implementado como uma política conservadora de orçamento para a oclusão de Block Entities, não como um renderer baked completo.

- `src/ebe_policy.hpp`: orçamento por thread de renderização, com janela de 32 ms, no máximo 8 verificações de oclusão por janela e limite de 16 consultas de células por verificação.
- `src/platform/culler.cpp`: o hook de Block Entity mantém o caminho nativo como fallback. Quando o orçamento está esgotado, a oclusão é adiada e a entidade continua sendo renderizada pelo jogo.
- A consulta de oclusão por Block Entity foi reduzida de até 48 para até 16 consultas de células por tentativa.
- Métricas adicionadas: `block_render_calls`, `block_forwarded`, `block_occ_admitted` e `block_occ_deferred`.
- `tests/ebe_policy_test.cpp`: testa limite por janela, reposição da janela e os requisitos conservadores para elegibilidade de um futuro caminho estático.
- `CMakeLists.txt`: registra o teste EBE no CTest.

Isso limita o custo da otimização em cenas com centenas de baús/shulkers; não elimina o custo de renderização nativa desses objetos e não garante aumento de FPS sem medição no aparelho. O teste `osmium.log` enviado nesta sessão contém principalmente eventos de ciclo de vida e OreUI; não inclui uma linha `culler_metrics()` que permita avaliar os contadores do cenário 22x22.

**Ainda não implementado:** geração/captura de geometria baked, cache por tipo, invalidação de textura/material/iluminação e submissão agrupada ao FrameBuilder nativo do RenderDragon. O projeto não deve substituir o RenderDragon nem emitir draws GLES independentes como backend alternativo. A função `eligible_for_static_path` é somente uma política testada; não está conectada a um hook nativo. Nenhum tipo está autorizado a entrar no renderer estático até que animação, geometria, material e ciclo de vida sejam comprovados no ELF 26.71.



## 12. Mesh batching e submissão nativa ao RenderDragon

### Estágio CPU de batching

- `src/block_entity_batch.hpp` adiciona um builder de capacidade fixa, sem alocação dinâmica.
- Cada grupo preserva a ordem de entrada e só agrega meshes adjacentes com chave idêntica de pipeline/material/textura/sampler/render pass/estado.
- A entrada só é aceita se tipo, estado estático (sem animação ativa), geometria e material estiverem verificados.
- Índices, ponteiros nulos, floats não finitos, limites de buffers e transforms são validados antes de alterar os dados do batch.
- A transformação de normais está restrita a matrizes rígidas (rotação/reflexão + translação). Escala ou matriz não rígida é rejeitada.
- O builder copia dados para buffers próprios; não retém ponteiros nativos.
- `tests/block_entity_batch_test.cpp` cobre agrupamento compatível, separação de materiais, preservação de ordem, transforms, rejeição de dados inválidos e limites de capacidade.
- `CMakeLists.txt` registra o teste no CTest.

Esse módulo é um **estágio CPU de preparação**. Ainda não está ligado ao hook de renderização nem reduz draw calls por si só. Nenhuma geometria do jogo é capturada automaticamente.

### Evidência de integração RenderDragon

No ELF 26.71 com Build ID `fe42af0577971740c92ff18cd32978ef4287d824`, foram encontradas strings de tipos do FrameBuilder:

- `mce::framebuilder::RenderBatchActorDescription`
- `mce::framebuilder::RenderMeshFallbackDescription`
- `mce::framebuilder::RenderBlockSelectionOverlayBlockEntityDescription`
- `mce::framebuilder::RenderChunkGeometryDescription`

Isso confirma a presença dos nomes de tipos no binário, não seus layouts, construtores, ABI, offsets, lifetimes, chamadas ou thread de inserção. Não instalar hook nesses tipos até a prova completa. O documento `docs/renderdragon-native-batching.md` registra a evidência e as provas restantes.

O caminho de produção pretendido é: capturar um mesh estático verificado, agrupá-lo no estágio CPU e submeter o resultado através do FrameBuilder/RenderDragon nativo. RenderDragon continuará responsável pelos materiais, estados gráficos, GPU e execução dos comandos. Não criar um renderer OpenGL independente.

### Diagnóstico do teste enviado

O `osmium.log` anexado tinha 783 linhas e continha principalmente lifecycle e OreUI. Não havia `culler_metrics()`, eventos `Block renderer hook` nem confirmação de callback. Isso não prova que os hooks falharam: a build anterior não escrevia o detalhe do culler no arquivo de log.

No commit `9b625744f4a79018a6c97c31bc0c8fa5b4ce7d71`, os registros de instalação de Block Entity passaram a incluir base da imagem, endereço por tipo, resultado da prova, resultado do hook e ponteiro original. O primeiro callback de cada tipo também registra ativação. A próxima execução deve ser analisada por esses eventos para confirmar quais hooks realmente foram instalados e chamados.

**Status:** estágio CPU e testes adicionados; build Android do commit de instrumentação validada no workflow 292. Submissão ao FrameBuilder, captura de geometria nativa e ganho de FPS continuam pendentes de prova e teste no aparelho.

## Block Entity submission capture — 2026-12-31

The newest device log confirms all seven native Block Entity hooks were
verified/applied (hook_mask=0x7f) and the chest and shulker callbacks ran.
The log still reports static_batch_backend=disabled; it contains no captured
geometry metadata and no performance counters.

A diagnostic observation stage now hooks public GLES draw APIs only when
their dlsym and eglGetProcAddress addresses match. During each verified
Block Entity renderer callback it counts native draw submissions, submitted
indices/vertices, instances, CPU time, and a bounded set of absolute return
addresses. It passes every original draw to GLES unchanged, captures no raw
buffer data, and never modifies RenderDragon state.

This observation stage is not a baked renderer and does not claim batching.
A real adapter still requires proof of vertex/index buffer ownership and
layout, texture/material/uniform state, light data, animation state, resource
invalidation, and the lifetime/ABI of the native RenderDragon submission
objects. Do not enable draw replacement or independent GLES submission based
only on these counters.

The audit's install, per-API resolution/hook, unavailable/disabled, and
periodic per-type capture records are now mirrored into the Osmium file logger
as well as Android Logcat (commit 7862d7b). The previous uploaded
`osmium.log` therefore cannot establish whether this audit path installed:
its records were Logcat-only. Use the new mirrored records to distinguish
installation failure from a renderer path that does not pass through the
intercepted GLES entry points.


## Captura GLES isolada em build de diagnóstico — 2026-12-31

A interceptação de glDraw* tem custo global de despacho, pois os pontos de
entrada GLES são compartilhados por todo o cliente. Por isso
OSMIUM_EBE_SUBMISSION_AUDIT é OFF por padrão no CMake. A branch
development/26.71 liga a opção apenas para o artefato temporário de auditoria,
cujo nome de Actions termina em -ebe-audit. O artefato não deve ser usado para
medir FPS. Builds normais não instalam esses hooks.

## EBE — resultado da captura GLES e novo caminho nativo

O log do dispositivo enviado em 2026-12-31 confirma callbacks de Chest e Shulker Box, mas registra zero draws em todas as cinco APIs GLES observadas, nas amostras 1, 64, 256 e 1024. Isso significa somente que as submissões não passaram por essas entradas GLES enquanto o callback estava ativo; não significa ausência de geometria ou de submissão gráfica.

As durações registradas pelo wrapper foram:
- Shulker Box: 1.332.385 ns na primeira amostra; depois 36.269, 23.385 e 20.846 ns.
- Chest: 86.885 ns na primeira amostra; depois 4.038, 3.538 e 3.539 ns.

Esses valores são duração das chamadas nativas medidas pelo observer, não tempo total de GPU ou frame time. Não inferir gargalo apenas a partir deles.

A análise do ELF exato libminecraftpe.so (Build ID fe42af0577971740c92ff18cd32978ef4287d824) mostrou que os dois renderizadores compartilham a rotina RVA 0x9fa1f64:
- Chest chama em 0x9fb10c0 (retorno 0x9fb10c4).
- Shulker Box chama em 0x9fbfa94 (retorno 0x9fbfa98).

O commit c941788 adiciona um observer pontual dessa rotina. Sua instalação valida o prólogo e decodifica os dois BLs para confirmar que realmente chegam ao helper. Em cada uma dessas duas origens, o observer lê de forma protegida o vtable do terceiro argumento, o ponteiro em vtable+0xc8 e duas palavras do primeiro argumento; não retém ponteiros e encaminha os seis argumentos originais sem alteração.

O próximo artefato de diagnóstico desliga o hook global glDraw* e usa somente esse hook nativo com callsites exatos. O destino virtual em vtable+0xc8 é ainda uma rota candidata, não foi identificado como FrameBuilder::_insert. A documentação está em docs/ebe-native-route.md.

**Status EBE:** captura dos draws GLES inconclusiva; rotina nativa comum comprovada estaticamente nos dois caminhos. O renderer baked, a extração de geometria e o batching real continuam não implementados até identificar o contrato do destino virtual e os dados de mesh/material/iluminação.
