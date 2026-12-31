# Osmium — Memória técnica dos módulos C++ (26.71)

> Guia de continuidade para sessões de desenvolvimento. Este documento descreve o código consultado na branch `development/26.71`; não substitui a leitura do código atual nem `contexto.md`. Não presumir que um recurso está concluído apenas porque existe uma política, hook ou teste.

## Identidade do projeto

- Minecraft Bedrock 26.71, Android ARM64 (`arm64-v8a`), LeviLauncher / Preloader, C++20.
- Biblioteca: `osmium_mod.so`; pacote: `.levipack`.
- O Build ID esperado de `libminecraftpe.so` é `fe42af0577971740c92ff18cd32978ef4287d824`.
- RenderDragon continua sendo o renderer autoritativo. Osmium não deve substituí-lo por um renderer GLES independente.
- Vita API em `tools/vita-api` é tooling/validação Rust; não é o renderer EBE. OreUI é HTML/JS injetado; o runtime e os hooks são C++.
- Meta de desempenho: melhorar frame time p50/p95/p99 e trabalho real de CPU/GPU, sem pop-in, corrupção visual, crashes ou alteração da simulação.

## Regras não negociáveis

1. Não inventar símbolos, RVAs, offsets, protótipos, layouts, vtables, enums ou ABI. Exigir Build ID exato e prova de instruções/call-sites.
2. Não alterar `src/main.cpp` sem autorização explícita. Se uma integração realmente exigir mudança, justificar e limitar o diff.
3. Não remover fallback nativo/vanilla, testes, verificações ARM64, exports PLMod ou integridade do `.levipack`.
4. Dados desconhecidos, stale, inválidos, sem lifetime ou sem thread-safety: preservar a renderização original.
5. Sem alocações dinâmicas em hot paths, callbacks de render ou workers. Buffers e filas devem ser limitados/pré-alocados.
6. Nunca transferir ponteiros de Actor, BlockSource, região, chunk, renderer ou ECS para workers sem prova de lifetime e thread-safety. Workers devem consumir snapshots por valor.
7. Não fazer culling de física, colisão ou simulação. Tick culling visual requer hook e semântica próprios comprovados.
8. Hooks de observação devem encaminhar todos os argumentos ao original sem alteração. Não confundir auditoria com otimização.
9. Manter logs Android via `__android_log_print` e logger `osmium.log`, com null guards e evidência de instalação.
10. Um commit por mudança lógica. Documentar arquivos, motivo, prova, riscos e testes.
11. CI/build aprovada não prova comportamento visual no jogo. Só logs/screenshot do dispositivo comprovam a validação in-game.

## Mapa dos módulos C++

### Entry point e ciclo de vida

- `src/main.cpp`: exports PLMod, ciclo Load/Enable/Disable/Unload, leitura/aplicação de configurações, hooks de EGL/GLES/presentation, medição de swap/frame pacing e coordenação dos subsistemas. É o orquestrador; evitar colocar lógica nova de EBE/Culling aqui.
- `src/policy.hpp`: estrutura `Config`, parsing/validação de `options.txt`, migração de configurações, guardas de recursos experimentais, pacing e janela de estatísticas. Configuração inválida deve cair em valor seguro.
- `src/native_options.hpp` e `src/platform/native_settings.*`: integração com as opções do launcher/jogo. `native_settings.cpp` localiza o perfil ativo via JNI, lê opções com limites, faz backup e substituição atômica do arquivo; preservar tratamento de exceções JNI e comparação contra conteúdo anterior.
- `src/platform/storage.*`: logger Android + arquivo `logs/osmium.log`, limitado a 64 KiB, mutex-protected; também abre somente URLs permitidas. Não usar logging bloqueante excessivo em hot paths.
- `src/platform/culler.h`: interface pública do subsistema de render/culling; `culler.cpp` concentra a maior parte dos hooks nativos e políticas runtime.
- `src/platform/buffer_reuse.*`: observação/hook de APIs de buffer GLES (Data/SubData/Map/Unmap/Delete/Flush/Copy), com seleção por contexto/thread e métricas. O código consultado observa padrões; não prova por si só que uma estratégia de buffer reuse está ativa ou benéfica.
- `src/platform/live_state.*`: observa blits de framebuffer e resolução/surface. O estado consultado tem `set_mask`, `mask` e `available` inertes/zero; não declarar live-state caching funcional.
- `src/platform/phase_policy.h`, `native_options_policy.h` e headers de apoio: estados/políticas de fases e opções; validar o código atual antes de depender de um bit/máscara.

### Renderização, visibilidade e culling

- `src/platform/culler.cpp`: monólito de runtime para hooks de render, validação do Build ID, leitura de memória protegida, provas de instruções/call-sites, Entity hooks, Block Entity hooks, câmera, partículas, chunks, beacon, mesh/Fast Leaves, oclusão, GLES audit e métricas. Não tratar todos os caminhos presentes como ativos: vários são experimentais, pass-through, desabilitados ou explicitamente unresolved.
- `src/client_render_policy.hpp`: funções puras para distância de actors/partículas/beacons, escalonamento de superfície, matching de câmera e proteção de atores. Políticas não provam que a bridge runtime tem dados corretos.
- `src/visibility_engine.hpp`: classificador puro de visibilidade por AABB/occluder; exige subject/view certificados, mesma scene e revision, identidade não-zero e pass não protegido. Oclusor só vale se opacity estiver explicitamente carregada. Default é `keep`.
- `src/occlusion_policy.hpp`: AABB + amostragem de voxel com caches limitados. Só `OpaqueFull` pode provar oclusão; Open/Unknown mantém o objeto. O cache de células é local/limitado e o OpenCache armazena apenas resultados não opacos para evitar falso negativo de visibilidade. Isso não é ainda um worker DDA assíncrono.
- `src/chunk_visibility.hpp`: conectividade/portais 16³, validação de máscara nativa, boundaries, cave/pocket policies e traversal. A própria documentação do código alerta que zero crossings não prova chunk sólido/invisível e que fronteira incompleta mantém o chunk visível. Não usar o byte/flag desconhecido como opacidade.
- `src/mesh_policy.hpp`: políticas de face, Fast Leaves, cache de vizinhos, validação de payload/index ranges e preview de união de quad/tile. A política de mesh de terreno não equivale a EBE; não reutilizar para block entities sem contrato geométrico/material.
- `src/particle_policy.hpp`, `src/particle_distance.hpp`: redução determinística de partículas e distância interpolada com limites e validações.
- `src/render_scale.hpp`: percentuais permitidos para resolução reduzida.
- `src/ebe_policy.hpp`: budget de oclusão de Block Entity (8 checks por janela de 32 ms, até 16 consultas/caso) e gate de elegibilidade estática; não é renderer nem integração de batching.
- `src/block_entity_capture.hpp`: agregador fixo de draw-call sites GLES por return PC/API/mode/index type, com contadores saturados e capacidade limitada. É observação.
- `src/block_entity_batch.hpp`: Builder CPU fixo, sem alocação dinâmica, valida índices/valores/transforms rígidos, agrupa apenas chaves materiais contíguas iguais e exige type/animation/geometry/material verified. É staging independente de RenderDragon; ainda falta adapter nativo que obtenha mesh/material/UV/luz e converta/submeta a descrição ao FrameBuilder com ABI comprovada.

### HUD, overlay e interface

- `src/overlay.cpp/.hpp`: UI ImGui de teste/HUD, toque e teclado Preloader, escala lógica, configuração e métricas. É uma UI nativa de teste; não confundir com a UI moderna OreUI.
- `src/hud_batch_policy.hpp`: validação/merge de grupos de ícones HUD e endereços.
- `src/hud_state_policy.hpp`: cache de estados repetidos GLES apenas após confirmação do driver, com auditoria periódica e invalidação. Não pular estados sem prova.
- `src/inject/script_inject.cpp/.h`: hooks Cohtml/OreUI, payload JS, binding/ack de opções nativas, registro de eventos e alocação/desalocação via allocator Cohtml. Preservar ABI e allocator da engine; não alocar IEventHandler pelo heap C++ padrão.
- `src/inject/osmium_inject_payload.h`: payload gerado no workflow; fonte editável em `tools/inject`.
- `tools/inject/osmium_videoopts.js`: adaptação do catálogo OreUI e opções Osmium; teste com `test_osmium_videoopts.js`. Assets/atlas são incorporados pelo script `embed_payload.py`.
- `src/fox_asset.hpp`, `about_assets.hpp`, `osmium_font_data.h`: assets de UI incorporados.

### Ferramentas, build e testes

- `tools/vita-api/android/semantic_proof.hpp`: dados de prova 26.71 (Build ID, vtables/RVAs e palavras de instrução). Fonte crítica; nunca atualizar valores por suposição.
- `tools/vita-api`: biblioteca/CLI Rust de validação/diagnóstico; separado do hot path C++.
- `tools/package.py`: gera e valida `.levipack`.
- `scripts/embed_font.py`: gera header de fonte.
- `CMakeLists.txt`: C++20, host CTest e build Android ARM64; release deve manter `OSMIUM_RELEASE_BUILD=ON`, `OSMIUM_ENABLE_DIAGNOSTICS=OFF`. Opções de auditoria EBE são temporárias e devem permanecer explicitamente opt-in/default OFF no build normal.
- `.github/workflows/build.yml`: Rust tests/build, host CTest, geração payload OreUI, NDK ARM64, exports PLMod e empacotamento. Não remover gates.
- Testes consultados no CMake: `policy_test`, `client26_safety_test`, `visibility_test`, `ebe_policy_test`, `block_entity_batch_test`, `block_entity_capture_test`.

## Estado real de Entity Culling

### O que já existe

- Hooks de render de entidades e seleção/dispatch com provas para Bedrock 26.71.
- Captura de câmera/world render com epoch e snapshots numéricos; matching de basis/camera e rejeição de contexto divergente.
- Guardas de jogador, categoria, tipo desconhecido, AABB inválida, pass/camera/contexto e distância.
- Entity radius permitido: 24 ou 48 blocos em caminhos validados. A política usa margem/padding e fallback nativo.
- Block Entity hooks comprovados para banner, bell, chest, conduit, enchanting table, shulker_box e sign (`hook_mask=0x7f` observado no dispositivo).
- Distância de Block Entity em callback validado; oclusão de Block Entity restrita a chest e shulker (`K==2 || K==5`) com orçamento.
- Hooks/paths de chunks e caves experimentais separados; não assumir que são Entity Culling.

### O que não está concluído

- A auditoria de visibilidade atual registra observações mas informa explicitamente `visibility_block_bridge=0`, `visibility_world_opacity_bridge=0`, `visibility_early_skips=0`. Portanto não há prova de que a classificação `visibility_engine` esteja integrada a uma bridge completa de oclusão de entidades.
- Não há snapshot voxel/chunk imutável comprovado para worker DDA. Chamadas nativas de BlockSource/region permanecem no thread nativo e não podem ser movidas para worker sem contrato de thread-safety/lifetime.
- Não há visual tick culling; não pular tick de simulação.
- Culling de distância comprovado/ativo não é sinônimo de equivalência completa ao mod Fabric Entity Culling. Fabric é referência conceitual; este projeto é Bedrock ARM64 nativo, não Java/Fabric.

## Estado real de EBE

### O que já existe

- Sete Block Entity renderer hooks instalados no log do dispositivo, `hook_mask=0x7f`.
- Shared native route audit para Chest/Shulker; o log mostrou os return PCs esperados `base+0x9fb10c4` e `base+0x9fbfa98`.
- A rota compartilhada é observacional e encaminha os seis argumentos ao original.
- Vtable + `0xc8` foi lido; os valores observados são candidatos a métodos virtuais, ainda sem semântica comprovada.
- Há auditoria GLES opcional; no log anterior ela estava desativada, então `draw_calls=0` não prova ausência de desenho.
- Há audit opcional dos alvos virtuais Chest/Shulker nos RVAs `0x9fc26e8` e `0x9fc2ffc`, com palavras de entrada verificadas. A assinatura C++ de dois ponteiros e o contrato completo desses alvos ainda exigem prova; não transformar os hooks pass-through em interceptores mutantes até provar parâmetros/retorno/lifetime.

### O que falta para EBE real

1. Provar assinatura/ABI e semântica dos destinos virtuais; validar register usage, chamadas, return type e parâmetros com desassembly e call-sites.
2. Determinar quais objetos são descrição, geometria, material, texture/sampler, UV, iluminação, transform e render pass; não inferir isso só pelo endereço `vtable+0xc8`.
3. Encontrar o ponto de inserção/submissão no FrameBuilder e identificar como as descrições são possuídas/retidas.
4. Provar lifetime/invalidation por animação, estado, open/close, redstone, resource reload, chunk unload e world epoch.
5. Integrar primeiro um tipo comprovadamente estático, com fallback por objeto para o original.
6. Só agrupar submissões com chave material/pipeline/texture/sampler/render pass/state idêntica e compatibilidade de iluminação/UV/transform. Não reordenar transparência ou efeitos.
7. Medir draw submissions, CPU/GPU/frame time e correção visual em dispositivo. Não afirmar ganho só por callback CPU ou hook instalado.

## Provas de referência já observadas

- Log anterior do dispositivo: sete hooks de Block Entity aplicados; callbacks chest/shulker ativos; shared native route callbacks em 1/64/256/1024; GLES capture desligada e contadores de draw zero; virtual targets registrados como candidatos.
- ELF fornecido: Build ID acima; RVAs e prologues devem ser novamente conferidos contra o ELF antes de cada mudança que dependa deles.
- O `block_entity_batch::Builder` é CPU staging somente. Não há prova de FrameBuilder submission adapter conectado.
- CI verde prova compilação/testes/export/packaging, não o resultado visual nem ganho de FPS no dispositivo.

## Auditoria adicional do ELF e correção recente

- A desassembly do `libminecraftpe.so` enviado nesta sessão confirmou Build ID esperado e SHA-256 `21678d9c22d6958ca4ae6f6e16e0cd588156a70ca5ad298fb56f2711a852d2f4`.
- Em `0x9fa1f64`, o shared helper salva os registradores de argumentos x0–x5 e, antes do `blr x8`, carrega x0 a partir do objeto guardado em x21 e x1 a partir do argumento guardado em x20. O `blr` usa o alvo carregado de `[vtable + 0xc8]`. Isto confirma a passagem de dois argumentos em registradores gerais para a chamada virtual observada, mas não documenta por si só o significado dos objetos, ownership, nem o tipo de retorno.
- O retorno de Chest no helper está em `0x9fa1fc4`; os callsites de Chest e Shulker continuam identificados em `0x9fb10c0` e `0x9fbfa94`. A auditoria deve manter a classificação por return PC exato.
- O corpo dos alvos `0x9fc26e8` e `0x9fc2ffc` contém trabalho de renderização/construção e chamadas auxiliares. Isso ainda não prova que seus dados possam ser reutilizados como mesh estática nem revela o contrato do FrameBuilder.
- Correção de Entity Culling: `occlusion::CellCache::reset()` antes restaurava sempre budget 160, mesmo quando a instância havia sido criada com budget menor (por exemplo `CellCache{16}`). Foi corrigido para guardar o limite configurado e restaurá-lo. `tests/visibility_test.cpp` agora verifica exaustão e reset de um cache com budget 2. Commits: `495a4883485508062fde76e8390d24f086785a4c` e `f4b75483b28bbbf326c785e8b71f190640d12d70`.

## Ordem de trabalho recomendada

1. Preservar os módulos e hooks já existentes; não reimplementar injeção ou reconhecimento de entidades.
2. Completar a análise estática da ABI dos dois virtual targets e do shared helper usando o ELF exato. Se a assinatura não puder ser provada, manter pass-through e parar nesse ponto.
3. Localizar o contrato nativo de descrição/submissão e o ciclo de vida de dados EBE. Desenvolver adapter só com tipos e campos comprovados.
4. Conectar o Builder CPU a um tipo estático primeiro, com fallback por objeto e validação de material/UV/luz.
5. Para Entity Culling, primeiro fechar a bridge de opacidade/world snapshot e ativação real do early skip. Não introduzir worker até existir snapshot imutável com revision/epoch e produtor thread-safe.
6. Acrescentar testes host para cada política/bridge antes do CI Android.
7. Build ARM64, inspeção de exports/levipack e teste in-game com log e screenshots; comparar cenas iguais e frame-time p95/p99.
8. Não chamar o projeto de concluído enquanto as bridges e os ganhos não forem demonstrados.

## Instrução de continuidade

Leia este arquivo e `contexto.md` antes de trabalhar. Consulte o HEAD e o conteúdo atual da branch antes de cada edição. Priorize terminar EBE e Entity Culling sem reiniciar módulos já funcionais. Preserve RenderDragon e o fallback nativo. Nunca invente símbolos, offsets ou protótipos. Registre cada mudança e o status real dos testes.


## EBE route audit — continuation 2026-12-31

- Commit `805d34d19cd2a67a4373bd769652276d64a4e1d8` adds the shared native route hook state and per-type helper sample counters to `culler_metrics()`: `block_shared_native_hook`, `block_shared_native_chest_samples`, and `block_shared_native_shulker_samples`.
- Existing virtual-target audit counters remain exposed as `block_virtual_hook_mask`, `block_virtual_chest_calls`, and `block_virtual_shulker_calls`.
- This is a diagnostics-only change. It does not alter any render call, mesh, material, FrameBuilder submission, or native fallback.
- The workflow is expected to run on push; check its actual result before claiming a build passed. Device validation is still required.
- Current EBE progression remains: seven per-type Block Entity hooks; shared Chest/Shulker helper observation; two virtual target pass-through observers; no verified mesh capture or RenderDragon batching adapter. The next functional implementation must be based on a proven native description/mesh contract, not on the mere presence of the two-argument virtual targets.


## EBE ABI audit hardening — 2026-12-31

- Re-inspected the exact uploaded ELF (Build ID `fe42af0577971740c92ff18cd32978ef4287d824`) with ARM64 disassembly.
- At helper RVA `0x9fa1f64 + 0x4c = 0x9fa1fb0`, the verified sequence is `ldr x8,[x21]`; `mov x0,x21`; `mov x1,x20`; `ldr x8,[x8,#0xc8]`; `blr x8`. The helper therefore passes two pointer-sized arguments to the indirect target through x0/x1.
- The Chest and Shulker direct callsites also load six pointer-sized arguments into x0-x5. Their following instructions do not consume x0 as a return value, but this does **not** prove the target's return contract for every other caller.
- Commit `4a1a2d877940fa98107189490b0a1a3db78c9933` adds the exact indirect-dispatch instruction proof to shared-route installation.
- The same commit withholds hooks on the virtual targets `0x9fc26e8` and `0x9fc2ffc` until their full return contract is proven. The shared helper observer remains the safe place to log the live `vtable+0xc8` target. Do not re-enable global virtual target hooks solely from the two-argument callsite evidence.
- The virtual target prologues are still checked and reported; `block_virtual_hook_mask=0` is now intentional and means target hooks were withheld, not that the seven Block Entity renderer hooks failed.


## EBE geometry ingress audit — 2026-12-31

- Confirmed the supplied ELF Build ID: `fe42af0577971740c92ff18cd32978ef4287d824`.
- Chest target `0x9fc26e8` contains ten direct BL callsites to `0x989be5c`; Shulker target `0x9fc2ffc` contains five. Exact RVAs and helper entry words are recorded in `tools/vita-api/android/semantic_proof.hpp` and revalidated by the installer.
- The helper compares values at `[x2+0xb0]` and `[x2+0xb8]`; on the non-equal path it reads four 128-bit lanes from x5 (64 bytes) and forwards them to an internal routine. This proves byte count, not field semantics.
- Added opt-in `OSMIUM_EBE_GEOMETRY_AUDIT` (OFF by default): a pass-through hook verifies the helper prologue plus all fifteen BL edges, scopes capture to verified Chest/Shulker callbacks and exact return PCs, and stores the first readable opaque 64-byte payload at every site in fixed-size storage.
- Six GPR arguments and scalar FP argument s0 are forwarded unchanged. New callback/emission/payload-mask metrics and raw-word logs use `__android_log_print`.
- Added `src/block_entity_geometry_capture.hpp`, `tests/block_entity_geometry_capture_test.cpp`, and `docs/ebe-geometry-ingress-26.71.md`; CI builds the diagnostic artifact.
- RenderDragon remains authoritative. No geometry submission, material interpretation, batching backend, or FPS gain is implemented or claimed.
