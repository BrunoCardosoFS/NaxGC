# Módulo GC (`naxtv::gc`)

O módulo **GC** (Gerador de Caracteres) é o primeiro módulo da suíte **NaxTV**. Ele renderiza gráficos declarativos (`manifest.json` + `layout.svg` + fontes) diretamente na GPU do OBS Studio, sem Browser Source/CEF, com dock Qt gerado do manifest e controle remoto via `obs-websocket` (`gc.*`).

## Identificadores canônicos

| Item | Valor |
|---|---|
| ID do módulo | `gc` |
| Namespace | `naxtv::gc` (`ui`, `ws`) |
| Opção CMake | `NAXTV_MODULE_GC` (`ON` por padrão) |
| Fonte OBS | `naxtv_gc_source` (`"NaxTV GC"`) |
| Dock Qt | `naxtv_gc_dock` (`"NaxTV - GC"`) |
| Prefixos WebSocket | `gc.*` (vendor único `naxtv`) |
| Prefixo de erro | `NXG-*` |
| Prefixo de log | `[NaxTV][GC]` |
| Template padrão | [`templates/gc/default/`](../../../templates/gc/default/) |
| JSON Schema | [`schemas/gc/manifest.schema.json`](../../../schemas/gc/manifest.schema.json) |

## Mapa da documentação do GC

- [`roadmap.md`](roadmap.md) — marcos **M0–M10** e otimizações **O1–O6**
- [`architecture/`](architecture/overview.md):
  - [overview.md](architecture/overview.md) — componentes e fluxo de dados do GC
  - [scene-and-properties.md](architecture/scene-and-properties.md) — modelo de cena, layers e propriedades
  - [animation-engine.md](architecture/animation-engine.md) — clips, tracks, triggers, easing, tempo
  - [rendering-pipeline.md](architecture/rendering-pipeline.md) — rasterização, texturas, máscaras, desenho
  - [control-panel.md](architecture/control-panel.md) — geração do dock a partir do manifest
- [`manifest/`](manifest/specification.md):
  - [specification.md](manifest/specification.md) — estrutura geral, `meta.requires.naxtv`, versionamento
  - [layers.md](manifest/layers.md) — tipos de layer, propriedades, máscaras, hierarquia
  - [animations.md](manifest/animations.md) — clips, tracks, keyframes, easings, triggers
  - [controls-and-panel.md](manifest/controls-and-panel.md) — painel, seções e controles
  - [actions-and-states.md](manifest/actions-and-states.md) — ações (`show`/`hide`) e estados nomeados
  - [validation.md](manifest/validation.md) — erros, avisos e JSON Schema
- [`api/`](api/engine-api.md):
  - [engine-api.md](api/engine-api.md) — API interna única do Engine
  - [websocket-gc.md](api/websocket-gc.md) — requests e eventos `gc.*` no vendor `naxtv`
- [`guides/`](guides/authoring-templates.md):
  - [authoring-templates.md](guides/authoring-templates.md)
  - [svg-conventions.md](guides/svg-conventions.md)
  - [debugging-and-performance.md](guides/debugging-and-performance.md)
