# Roadmap de Desenvolvimento - NaxGC

> **Fase Atual do Projeto: `dev` (pré-`0.1.0`)** — Marcos **M0 a M8** e **O1 a O6 concluídos**. Ordem pensada para validar o maior risco primeiro (fluidez a 60 fps) e só depois construir o restante em cima. A partir da versão `0.1.0` o projeto entra em **Alpha (`0.x.x`)**, seguindo depois para **Beta**, **Release Candidates (`1.0.0-rc-x`)** e a primeira versão estável **`1.0.0`**.

Abaixo estão listados os marcos de desenvolvimento do **NaxGC**, o ciclo de versões, o detalhamento com critérios de aceite de cada marco, o checklist para a `v0.1.0` e o backlog pós-`0.1.0`.

**Legenda de Status:**
- ✅ Finalizado
- 🟡 Fazendo
- 🔴 Não iniciado

---

## 📊 Marcos de Desenvolvimento

| # | Marco | Status |
| :---: | :--- | :---: |
| **M0** | **Fundação:** repositório a partir do `obs-plugintemplate`, Qt6 e frontend API no CMake, `obs-websocket-api.h`, CI compilando e versão mínima do OBS definida (OBS 30.0+). | ✅ |
| **M1** | **Fonte nativa e prova de fluidez:** `obs_source_info` (`naxgc_source`) com `video_tick`/`video_render`, retângulo animado via `gs_matrix_*` guiado por `seconds`, propriedades da fonte e comportamento ao ocultar. | ✅ |
| **M2** | **Manifest (carregamento e validação):** parser `nlohmann/json` no `core`, validação semântica (`validation.md`), JSON Schema (`schemas/manifest.schema.json`), carregamento seguro e testes com `template/`. | ✅ |
| **M3** | **Rasterização e cena:** hierarquia de layers e propriedades tipadas, rasterização SVG via `lunasvg` com cache e escala híbrida, layers `text` via Qt (`shrink`/`clip`/`ellipsis`/`wrap`), z-order e re-rasterização sob demanda. | ✅ |
| **M4** | **Animator:** clips, tracks `from/to` e `keys`, easings (incl. `cubic-bezier`), triggers (`at`, `on: end`, `on: marker:*`), modos `linked`/`detached`, tempo residual, interrupção, `states`, `actions` e golden tests. | ✅ |
| **M5** | **Máscaras:** `gs_texrender` para layer mascarada e máscara, shader `.effect` de composição (`alpha` e `inverse`) e pool de `texrender` sem alocação por quadro. | ✅ |
| **M6** | **Painel de controle (dock Qt):** seletor de instância, factory de controles (`text`, `number`, `toggle`, `color`, `dropdown`, `button`, `label`), seções colapsáveis, persistência por template e hotkeys do OBS. | ✅ |
| **M7** | **Controle via obs-websocket:** registro do vendor `naxgc`, requests (`get_state`, `set`, `set_many`, `take`, `action`, `play`, `stop`, `apply_state`, `load_template`, `reload_template`, `reset_controls`, `list_sources`, `list_templates`), eventos, sincronismo com o painel e exemplos. | ✅ |
| **M8** | **Experiência de autoria:** overlay de debug, log verboso, contadores internos, mensagens de erro com linha/coluna/caminho do JSON, UX de erros no dock e guia de autoria completo. | ✅ |
| **M9** | **Aprimoramento do Template de Referência:** revisão visual e funcional de `template/` (exercitando recursos avançados do motor sem quebrar validação limpa) antes do Alpha. | 🔴 |
| **M10** | **Release 0.1:** empacotamento por plataforma, licença GPL v2, revisão de segurança do carregamento de templates, changelog e documentação de instalação. | 🔴 |

---

## ⚡ Marcos de Otimização e Estabilização (`O1–O6`)

| # | Marco | Status |
| :---: | :--- | :---: |
| **O1** | **Hot Path Zero-Allocation (`core`):** `Snapshot` sob demanda (`snapshot_dirty_`), `Animator` com buffers reutilizáveis e handles numéricos pré-resolvidos, `const ClipDef*` em `ClipInstance`, `CommandQueue` sobre `std::vector`, fast-path de `Mat2D`, lazy `evaluate_transforms()` e worker compartilhado. | ✅ |
| **O2** | **Otimização de GPU e Rasterização (`render`):** máscaras em shader 1-pass com matriz inversa (0 `gs_texrender`), remoção de `evaluate_transforms()` duplicado, cache de `gs_technique_t*`, probing/isolamento SVG no worker, cache DOM `lunasvg`, registro deduplicado de fontes na thread UI e busca binária em `shrink`. | ✅ |
| **O3** | **Hardening de Threads, Memória e Runtime (`obs`/`ui`/`core`):** serialização JSON coalescida na thread UI (fora do `video_tick`), `try/catch` nos callbacks C do OBS, `std::atomic` em dimensões/flags, `weak_ptr<Engine>` na UI, fix do `InstanceSelector` off-thread, filtro de eventos no `DockEventRelay` e fixes de `loop` (`at: 0`) e `onEnd: revert`. | ✅ |
| **O4** | **Aceleração de CI — Caches e Compiladores (GitHub Actions):** cache de `.deps/`, fix de detecção macOS + `OBS_SKIP_DEBUG_DEPS`, chave rotativa de `ccache`, `sccache` no Windows, `/GL`+`/LTCG` apenas em `Release`, `apt-get install zsh` no Ubuntu e cache de `FetchContent`. | ✅ |
| **O5** | **Estrutura CMake e Workflows Enxutos:** bibliotecas internas (`naxgc_raster`, `naxgc_ui_widgets`) evitando compilação/`AUTOMOC` duplicados, testes host-arch no macOS, PCH condicional (desativado com `sccache`), fix do preset em `Build-Windows.ps1`, skip de build em pushes só de docs e `check-format.yaml` unificado. | ✅ |
| **O6** | **Verificação Contínua de Desempenho:** executável `naxgc_perf_tests` no `ctest` validando 0 alocações em steady state (ocioso e `loop_vivo`) + benchmark de 10.000 ticks do `template/`. | ✅ |

---

## 🔄 Ciclo de Versões e Estados do Projeto

- **`dev` (atual):** desenvolvimento inicial pré-`0.1.0` (M0 a M8 concluídos).
- **`0.1.0` e série `0.x.x` (`alpha`):** a partir do lançamento da `0.1.0`, o projeto passa a **Alpha** com entregas incrementais `0.x.x`.
- **Transição para `beta`:** quando o conjunto de funcionalidades principais estiver completo e em estabilização.
- **Release Candidates (`1.0.0-rc-x`):** versões candidatas após a fase Beta para validação final.
- **Primeira versão estável (`1.0.0`):** lançamento estável após o ciclo de RCs.

---

## 📋 Detalhamento dos Marcos e Critérios de Aceite

Cada marco só é marcado como finalizado (✅) quando todos os seus itens e seu critério de **Aceite** são atendidos.

### ✅ M0 — Fundação
- [x] Repositório criado a partir do `obs-plugintemplate` (nome, UUID e metadados no `buildspec.json`)
- [x] Qt e frontend API habilitados no CMake
- [x] `obs-websocket-api.h` incorporado ao projeto
- [x] CI compilando
- [x] Definir versão mínima do OBS suportada (OBS 30.0+, somente Qt6)

**Aceite:** plugin "vazio" compila e aparece na lista de módulos do OBS.

### ✅ M1 — Fonte nativa e prova de fluidez
- [x] `obs_source_info` registrada (`naxgc_source`), com `video_tick`/`video_render`
- [x] Retângulo animado desenhado com matrizes (`gs_matrix_*`) guiado por `seconds`
- [x] Propriedades da fonte: pasta do template, largura/altura e opção para resetar animação ao reexibir (desativada por padrão)
- [x] Decidir e documentar comportamento de tick quando a fonte está oculta (`show`/`hide`)

**Aceite:** animação a 60 fps por 10 min sem *missed/skipped/lagged frames* atribuíveis ao plugin (Estatísticas do OBS).

### ✅ M2 — Manifest: carregamento e validação
- [x] Parser (`nlohmann/json`) com modelo tipado no `core`
- [x] Validação semântica com códigos de erro (ver [`manifest/validation.md`](manifest/validation.md))
- [x] JSON Schema publicado em `schemas/manifest.schema.json`
- [x] Carregamento seguro do pacote (caminhos, limites de tamanho)
- [x] Testes com fixtures válidas/inválidas; `template/` valida sem avisos

**Aceite:** manifest inválido nunca derruba o OBS; erro legível no log e na UI.

### ✅ M3 — Rasterização e cena
- [x] Cena com layers, hierarquia (pai/filho) e propriedades tipadas
- [x] Rasterização de layers `svg` por `id` com `lunasvg` (bbox justo, cache e escala híbrida: detecção automática da escala máxima nos clips + override manual via `rasterScale`)
- [x] Layers `text` rasterizadas com Qt (fonte do pacote, overflow `shrink`/`clip`/`ellipsis`/`wrap`)
- [x] Desenho em z-order do SVG com opacidade e matrizes herdadas
- [x] Re-rasterização só quando conteúdo muda (texto, cor)

**Aceite:** `template/` renderiza estático e fiel ao `layout.svg` em 1080p.

### ✅ M4 — Animator
- [x] Clips, tracks `from/to` e `keys`, easings (incl. `cubic-bezier`)
- [x] Triggers (`at`, `on: end`, `on: marker:*`), modos `linked`/`detached`
- [x] Tempo residual ao disparar filhos no mesmo quadro
- [x] Interrupção (`from` omitido = valor atual), `onEnd: hold|revert`
- [x] Estados nomeados (`states`) e `initialState`
- [x] Ações (`actions`) com `play`, `stop`, `set`, `delay`
- [x] Testes de golden values (avaliação de animação por quadro, sem OBS)

**Aceite:** `main.in`/`main.out` do template reproduzem a coreografia esperada; testes do `core` passando.

### ✅ M5 — Máscaras
- [x] `gs_texrender` para layer mascarada e para a máscara
- [x] Effect (`.effect`) de composição (`alpha` e `inverse`)
- [x] Pool de `texrender` para evitar alocação por quadro

**Aceite:** texto do template é revelado pela máscara; sem custo perceptível em frame time.

### ✅ M6 — Painel de controle (dock Qt)
- [x] Dock com seletor de instância (fontes NaxGC alvo)
- [x] Factory de controles: `text`, `number`, `toggle`, `color`, `dropdown`, `button`, `label`
- [x] Seções (colapsáveis) e reconstrução ao trocar/recarregar template
- [x] Persistência dos valores por template nas settings da fonte
- [x] Hotkeys do OBS registradas para botões com `hotkey`

**Aceite:** painel do `template/` aparece e controla a cena; zero código específico do template no C++.

### ✅ M7 — Controle via obs-websocket
- [x] Registro do vendor `naxgc` após `OBS_FRONTEND_EVENT_FINISHED_LOADING`
- [x] Requests: `get_state`, `set`, `set_many`, `take`, `action`, `play`, `stop`, `apply_state`, `load_template`, `reload_template`, `reset_controls`, `list_sources`, `list_templates`
- [x] Eventos: `state_changed`, `clip_started`, `clip_finished`, `template_loaded`, `template_error`
- [x] Painel reflete mudanças vindas do WebSocket
- [x] Documentação de exemplos (Companion, script, `obs-websocket-js`, `obsws-python`)

**Aceite:** mesmo resultado ao acionar pelo painel ou pelo WebSocket, incluindo atualização do painel.

### ✅ M8 — Experiência de autoria
- [x] Overlay de debug nas Propriedades da fonte (bounding boxes coloridos por tipo, pivôs `origin`, rótulos de `id`s cacheados e HUD com FPS do animator, `video_tick`/`video_render` avg/max, texturas GPU, re-rasterizações/s e clips ativos)
- [x] Log verboso nas Propriedades da fonte (`[NaxGC][Verbose]` para clips, mudanças de estado e re-rasterizações individuais)
- [x] Mensagens de erro e aviso com linha/coluna e caminho do JSON (parser, validador, banner rolável com botão **Copy** no dock e campos opcionais `line`/`column` no WebSocket)
- [x] Guia de autoria completo (`docs/guides/authoring-templates.md`) e atualização dos docs de validação, depuração e WebSocket

**Aceite:** editar o JSON/SVG, clicar em "Reload" no painel e ver o resultado (ou erro claro com linha/coluna/caminho) sem reiniciar o OBS.

### 🔴 M9 — Aprimoramento do Template de Referência
- [ ] Revisar e evoluir `template/` visual e funcionalmente para demonstrar recursos adicionais do motor (ex.: controles e animações complementares, mantendo `Lower Third Jornal` polido para a `v0.1.0`)
- [ ] Garantir que `template/` continue validando sem erros nem avisos e com 0 alocações em steady state (`naxgc_perf_tests`)

**Aceite:** `template/` atualizado, validando limpo no `ctest` e pronto para ser o template oficial do Alpha `v0.1.0`.

### 🔴 M10 — Release 0.1
- [ ] Empacotamento (zip/instalador por plataforma)
- [x] Licença definida (GPL v2)
- [ ] Revisão de segurança do carregamento de templates
- [ ] Changelog e documentação de instalação

**Aceite:** instalação limpa em máquina sem ambiente de desenvolvimento.

---

### ✅ O1 — Hot Path Zero-Allocation (`core`)
- [x] `Snapshot` publicado sob demanda via `snapshot_dirty_` (e `tick_count()` atômico)
- [x] Pré-resolução de `(layer_index, PropertyId)` por track (`prop_handle`) no carregamento
- [x] Lookups transparentes (`std::map<..., std::less<>>`) em `Scene` e `Animator` sem alocação de `std::string`
- [x] Buffers scratch reutilizáveis em `Animator`, `ActionScheduler` e `Engine`, com early-return ocioso
- [x] `const ClipDef*` em `ClipInstance` e `CommandQueue` sobre `std::vector` com `drain_into()`
- [x] Fórmula fechada com fast-path em `Mat2D`, flags `transforms_dirty_`/`any_layer_dirty_` em `Scene`, `SharedTemplateLoader` único e utilitário unificado `property_path.hpp`

**Aceite:** zero alocações no heap durante 1000 quadros consecutivos de `Engine::tick()` em steady state (ocioso e `loop_vivo`).

### ✅ O2 — Otimização de GPU e Rasterização (`render`)
- [x] Composição de máscaras em shader 1-pass com matriz inversa (`0` `gs_texrender`, 1 draw call no quad justo da layer; `TexrenderPool` preservado para futuras máscaras compostas)
- [x] Remoção do `evaluate_transforms()` duplicado em `Renderer::render()` e fast-path O(1) em `update_dirty_layers_in_graphics()`
- [x] Cache de ponteiros `gs_technique_t*` nos efeitos de layer e máscara
- [x] Probing de SVG (`SvgRasterizer::prepare`) no worker via `TemplatePrepareHook` e cache de `lunasvg::Document` com mutação DOM (`setAttribute`/`updateLayout`) + bitmap zero-copy
- [x] Cache global deduplicado de fontes (`FontRegistry`) registrado na thread UI, busca binária em `TextOverflow::Shrink` e `memcpy` único em `QImage` contíguo
- [x] Texturas estáticas sem `GS_DYNAMIC` para layers SVG imutáveis

**Aceite:** `template/` rodando sem `gs_texrender` full-canvas e sem re-parse completo do SVG na thread gráfica.

### ✅ O3 — Hardening de Threads, Memória e Runtime (`obs`/`ui`/`core`)
- [x] Persistência JSON e status em `obs_data_t` movidos para `UiSyncTask` coalescida na thread UI (0 serializações JSON no `video_tick`)
- [x] Blocos `try/catch` em todos os callbacks C de `obs_source_info` e limpeza de hooks em `naxgc_source_destroy`
- [x] `std::atomic` para `width`, `height` e `reset_on_show` em `NaxgcSource`
- [x] `std::weak_ptr<Engine>` e `cancel_pending` em `control_factory`/`NaxgcDock`
- [x] Leitura de `current_instance_id()` exclusivamente na thread Qt em `InstanceSelector::on_source_added()` e filtro antecipado de eventos no `DockEventRelay`
- [x] Correção do disparo de triggers `at: 0` no wrap-around de clips `loop: true` e captura do valor `base` real em `initial_base_value` para `onEnd: revert`

**Aceite:** 0 data races/exceções atravessando borda C; novos testes unitários cobrindo `loop at=0`, `onEnd: revert` após interrupção e destruição de `Engine` antes dos widgets.

### ✅ O4 — Aceleração de CI — Caches e Compiladores (GitHub Actions)
- [x] Cache de `.deps/` no Windows e macOS + limpeza de arquivos compactados baixados após extração no CI
- [x] Correção da detecção de `libobs` no macOS em `buildspec_common.cmake` e flag `OBS_SKIP_DEBUG_DEPS` (pulando build `Debug` no CI)
- [x] Chaves rotativas de `ccache` (macOS/Ubuntu) + `sccache` no Windows + `/GL`/`/LTCG` restritos a `Release`
- [x] Troca de `brew install zsh` por `apt-get install zsh` no Ubuntu + remoção de `apt-get update` duplicado + cache de `FetchContent` nos 3 OS

**Aceite:** workflows atualizados sem recompilar `obs-studio` em cache quente e com cache de compilação operacional nos 3 sistemas.

### ✅ O5 — Estrutura CMake e Workflows Enxutos
- [x] Extração de `naxgc_raster` e `naxgc_ui_widgets` no `CMakeLists.txt` eliminando compilação e `AUTOMOC` duplicados
- [x] Testes `naxgc_core_tests` e `naxgc_perf_tests` compilados para arquitetura host no macOS
- [x] PCH condicional (`NAXGC_ENABLE_PCH`, desativado automaticamente quando `sccache` ativo no MSVC)
- [x] Correção de preset em `Build-Windows.ps1`, `fetch-depth: 1`, `concurrency` no `push.yaml`, skip de build em commits exclusivos de docs e `check-format.yaml` unificado

**Aceite:** cada `.cpp` compilado uma única vez no build completo sem warnings novos.

### ✅ O6 — Verificação Contínua de Desempenho
- [x] Binário dedicado `naxgc_perf_tests` no `ctest` com contador thread-local em `operator new` garantindo 0 alocações em steady state (ocioso e `loop_vivo`)
- [x] Benchmark de 10.000 ticks do `template/` medido e documentado

**Aceite:** `ctest` executa `naxgc_core_tests` e `naxgc_perf_tests` com 100% de sucesso.

---

## 🧪 Checklist Geral - Primeiro Alpha (`v0.1.0`)

O objetivo da **`v0.1.0`** é entregar o fluxo completo de operação e autoria do NaxGC sem código específico de template no C++:

- [x] Dock Qt gerado dinamicamente a partir do `manifest.json` (M6).
- [x] Vendor `naxgc` no `obs-websocket` sincronizado com o painel (M7).
- [x] Overlay de debug, log verboso, mensagens de erro claras com linha/coluna/caminho do JSON e guia de autoria completo (M8).
- [ ] Aprimoramento do template de referência `template/` (M9).
- [ ] Revisão de segurança, empacotamento por plataforma e guia de instalação (M10).

---

## 🚀 Backlog (Pós `0.1.0`)

- Ações declarativas condicionais ([ADR 0008](decisions/0008-acoes-declarativas-condicionais-sem-script.md)) — **implementado (`schema: 1`)**: `vars`, `if`/`then`/`else`, `setVar`, `cancelGroup`, encadeamento `after`, controles `buffered` com `commit`, `toggle` com `onAction`/`offAction`/`hotkey`, `overflow: "scaleX"` e `clock` nativo.
- Condições reativas: `visibleWhen`, `drive` (ex.: borda ligada à velocidade da layer) — definir sintaxe final no manifest quando este item for iniciado
- Tipo `list` (placares, crawler/ticker, múltiplas linhas repetidas)
- Layers de imagem raster e vídeo
- Texto com rich text (negrito/cor parcial)
- Múltiplos templates por fonte e troca animada de template
- Expressões simples em `bind` (ex.: concatenar campos)
- Rasterização de texto em thread separada com gating por quadro
- Importador de animações (Lottie/SVG SMIL → clips)
- Biblioteca de templates e validação via CLI
