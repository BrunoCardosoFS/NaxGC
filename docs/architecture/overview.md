# Visão geral da arquitetura — NaxTV

## Objetivo

O **NaxTV** é uma suíte modular nativa em **C++17 para OBS Studio** entregue como um **único plugin** (`naxtv`). O objetivo é permitir evoluir múltiplos recursos de broadcast (GC, divisão de tela/layouts, placares, etc.) com:

1. **Desempenho previsível**: fontes nativas na GPU guiadas exclusivamente pelo `seconds` do `video_tick`.
2. **Isolamento real entre módulos**: cada módulo vive em `src/modules/<id>/` com `CMakeLists.txt` próprio e sem dependências cruzadas.
3. **Infraestrutura compartilhada**: `common` (C++ puro) e `platform` (registro de módulos, roteador WebSocket único `naxtv`, pool de texrender e widgets Qt).
4. **Núcleos testáveis sem OBS**: lógica pura (`*_core`, `*_ws_core`) validada via `ctest`.

## Visão de alto nível

```text
┌──────────────────────────────────── OBS Studio ─────────────────────────────────────┐
│                                                                                     │
│  Plugin único: naxtv (src/plugin-main.cpp)                                          │
│    ├── ModuleRegistry  ──► gerencia ciclo de vida de cada IModule                   │
│    └── VendorHost      ──► vendor obs-websocket 'naxtv' + WsRouter + EventRelay     │
│                                                                                     │
│  ┌───────────────────────────────────────────────────────────────────────────────┐  │
│  │  Módulos (vertical slices independentes em src/modules/<id>/)                 │  │
│  │                                                                               │  │
│  │  ┌─────────────────────────────────┐   ┌───────────────────────────────────┐  │  │
│  │  │  gc (naxtv::gc)                 │   │  layout (naxtv::layout — futuro)  │  │  │
│  │  │  • Fonte: naxtv_gc_source       │   │  • Fonte: naxtv_layout_source     │  │  │
│  │  │  • Dock:  "NaxTV - GC"          │   │  • Dock:  "NaxTV - Layouts"       │  │  │
│  │  │  • WS:    gc.*                  │   │  • WS:    layout.*                │  │  │
│  │  └──────────────┬──────────────────┘   └─────────────────┬─────────────────┘  │  │
│  └─────────────────┼────────────────────────────────────────┼────────────────────┘  │
│                    ▼                                        ▼                       │
│  ┌───────────────────────────────────────────────────────────────────────────────┐  │
│  │  platform (src/platform/)                                                     │  │
│  │  IModule · ModuleRegistry · WsRouter (system.*) · VendorHost · obs_data_json  │  │
│  │  TexrenderPool · CollapsibleSection                                           │  │
│  └───────────────────────────────────────┬───────────────────────────────────────┘  │
│                                          ▼                                          │
│  ┌───────────────────────────────────────────────────────────────────────────────┐  │
│  │  common (src/common/ — C++17 puro, sem OBS/Qt/lunasvg/nlohmann_json)          │  │
│  │  Result/Error/Diagnostic · Color · Mat2D/Rect2D · SafePath · Easing           │  │
│  └───────────────────────────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────────────────┘
```

## Documentos da plataforma

| Documento | Conteúdo |
|---|---|
| [module-system.md](module-system.md) | Interface `IModule`, `ModuleRegistry`, ciclo de vida e opções CMake |
| [workspace-layout.md](workspace-layout.md) | Árvore de diretórios, targets CMake e regras de dependência |
| [threading-model.md](threading-model.md) | Regras globais de threads, fila de comandos e zero-blocking |
| [websocket-router.md](websocket-router.md) | Vendor único `naxtv`, rotas `system.*` e roteamento namespaced |

## Documentos dos módulos

- **GC:** [`../modules/gc/architecture/overview.md`](../modules/gc/architecture/overview.md)
- **Layout:** [`../modules/layout/architecture.md`](../modules/layout/architecture.md)

## Dependências externas

| Biblioteca | Onde é usada |
|---|---|
| `libobs` / `obs-frontend-api` | `platform` (`naxtv_platform_obs`) e camadas `obs/` dos módulos |
| `obs-websocket-api.h` | `third_party/obs-websocket/`, consumida por `naxtv_platform_obs` |
| Qt 6 | `naxtv_platform_ui` e UI/rasterização de texto dos módulos |
| `nlohmann/json` | `naxtv_platform_ws_core`, `naxtv_gc_core`, `naxtv_gc_ws_core` (via `FetchContent`) |
| `lunasvg` | apenas `naxtv_gc_raster` (via `FetchContent` com `EXCLUDE_FROM_ALL`) |
| `doctest` | apenas testes (`tests/`) |
