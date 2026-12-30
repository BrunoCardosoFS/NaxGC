# Roadmap — Módulo GC (`naxtv::gc`)

> **Fase Atual: `dev` (pré-`0.1.0`)** — Marcos **M0 a M8** e otimizações **O1 a O6** concluídos; migrado para `src/modules/gc/` na reestruturação modular do **NaxTV** ([ADR 0009](../../decisions/0009-arquitetura-modular-naxtv.md)).

## Marcos de Desenvolvimento

| # | Marco | Status |
| :---: | :--- | :---: |
| **M0** | **Fundação:** estrutura `obs-plugintemplate`, Qt6, frontend API, `obs-websocket-api.h`, CI e OBS 30.0+. | ✅ |
| **M1** | **Fonte nativa e prova de fluidez:** `obs_source_info` (`naxtv_gc_source`), `video_tick`/`video_render`, propriedades da fonte e comportamento ao ocultar. | ✅ |
| **M2** | **Manifest (carregamento e validação):** parser `nlohmann/json`, validação semântica (`NXG-E0xx`), JSON Schema (`schemas/gc/manifest.schema.json`), carregamento seguro e testes. | ✅ |
| **M3** | **Rasterização e cena:** hierarquia de layers, `lunasvg` com escala híbrida, texto Qt (`shrink`/`clip`/`ellipsis`/`wrap`/`scaleX`), z-order e re-rasterização sob demanda. | ✅ |
| **M4** | **Animator:** clips, tracks `from/to` e `keys`, easings (incl. `cubic-bezier`), triggers (`at`, `on: end`, `on: marker:*`), `linked`/`detached`, tempo residual, `states`, `actions` e golden tests. | ✅ |
| **M5** | **Máscaras:** composição em shader 1-pass com matriz inversa (`alpha` e `inverse`) + `TexrenderPool`. | ✅ |
| **M6** | **Painel de controle (dock Qt `"NaxTV - GC"`):** seletor de instância, factory de controles, seções colapsáveis, persistência por template e hotkeys `naxtv.gc.*`. | ✅ |
| **M7** | **Controle via obs-websocket (`gc.*` no vendor `naxtv`):** 13 requests, 5 eventos assíncronos via `VendorHost`, sincronismo com o painel e exemplos. | ✅ |
| **M8** | **Experiência de autoria:** overlay de debug, log verboso (`[NaxTV][GC][Verbose]`), erros com linha/coluna/caminho JSON, banner com Copy e guia de autoria. | ✅ |
| **M9** | **Aprimoramento do Template de Referência:** `templates/gc/default/` redesenhado como **"NaxTV Broadcast"** (marca OFF/ON + tag AO VIVO pulsante, relógio nativo `HH:mm`, GC em dois estágios com 3 slots `buffered`, `overflow: "scaleX"` e 3 temas) validando sem erros nem avisos. | ✅ |
| **M10** | **Release `0.1.0` do GC:** revisão de segurança, empacotamento integrado ao NaxTV e documentação de instalação. | 🔴 |

## Marcos de Otimização e Estabilização (`O1–O6`)

| # | Marco | Status |
| :---: | :--- | :---: |
| **O1** | **Hot Path Zero-Allocation (`core`):** `Snapshot` sob demanda, handles numéricos, lookups transparentes, buffers scratch reutilizáveis, `CommandQueue` sobre `std::vector`, `Mat2D` fast-path e `SharedTemplateLoader`. | ✅ |
| **O2** | **Otimização de GPU e Rasterização (`render`):** máscaras em shader 1-pass, cache de `gs_technique_t*`, probing SVG no worker, cache DOM `lunasvg`, `FontRegistry` deduplicado e busca binária em `shrink`. | ✅ |
| **O3** | **Hardening de Threads, Memória e Runtime:** persistência JSON coalescida na thread UI, `try/catch` em callbacks C do OBS, `std::atomic`, `weak_ptr<Engine>` na UI, fixes de `InstanceSelector`, `loop at=0` e `onEnd: revert`. | ✅ |
| **O4** | **Aceleração de CI:** cache `.deps/`, `FetchContent`, `ccache`/`sccache`, `OBS_SKIP_DEBUG_DEPS` e skip em commits só de docs. | ✅ |
| **O5** | **Estrutura CMake e Workflows Enxutos:** bibliotecas estáticas por camada, PCH condicional, testes host-arch no macOS e `check-format.yaml`. | ✅ |
| **O6** | **Verificação Contínua de Desempenho:** `naxtv_gc_perf_tests` validando **0 alocações no heap** em steady state (ocioso e `loop_vivo`) + benchmark de 10.000 ticks. | ✅ |

## Backlog (Pós `0.1.0`)

- Ações declarativas condicionais ([ADR 0008](../../decisions/0008-acoes-declarativas-condicionais-sem-script.md)) — implementado (`schema: 1`): `vars`, `if`/`then`/`else`, `setVar`, `cancelGroup`, `after`, `buffered`/`commit`, `toggle`, `overflow: "scaleX"`, `clock`.
- Condições reativas (`visibleWhen`, `drive`).
- Tipo `list` (placares, crawler/ticker).
- Layers de imagem raster e vídeo.
- Rich text, múltiplos templates por fonte e troca animada.
- Expressões simples em `bind`.
- Rasterização de texto em thread separada com gating por quadro.
- Importador de animações (Lottie/SVG SMIL → clips).
