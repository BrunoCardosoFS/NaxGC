# Visão geral interna — Módulo GC (`naxtv::gc`)

## Objetivo

Renderizar GCs animados no OBS com **tempo de quadro previsível**, sem navegador embutido, permitindo que designers criem novos gráficos editando apenas `manifest.json` + `layout.svg` + fontes.

## Componentes do vertical slice (`src/modules/gc/`)

```text
templates/gc/default/ (manifest.json + layout.svg + fonts/)
        │  parse + validação + SvgRasterizer::prepare (worker compartilhado)
        ▼
   ┌─────────────────── Engine (por instância) ───────────────────┐
   │  CommandQueue ─► Scene (layers, props) ◄─ Animator (clips)   │
   └────────┬──────────────────────────────────────┬──────────────┘
            │ Snapshot imutável / Eventos          │ draw
            ▼                                      ▼
   Dock "NaxTV - GC" & WS gc.*            Renderer (texturas, máscaras 1-pass)
   (via VendorHost::emit_event_deferred)  Rasterizer (lunasvg + Qt texto)
```

| Componente | Caminho em `src/modules/gc/` | Documento |
|---|---|---|
| **Template loader** | `core/manifest/` | [manifest/validation.md](../manifest/validation.md) |
| **Scene** | `core/scene/` | [scene-and-properties.md](scene-and-properties.md) |
| **Animator** | `core/anim/` (usa `common/anim/easing`) | [animation-engine.md](animation-engine.md) |
| **Engine / CommandQueue** | `core/engine/` | [api/engine-api.md](../api/engine-api.md) |
| **Rasterizer / Renderer** | `render/` | [rendering-pipeline.md](rendering-pipeline.md) |
| **Fonte OBS / Hotkeys** | `obs/` | [control-panel.md](control-panel.md) |
| **Dock Qt** | `ui/` (reusa `platform/ui/collapsible_section`) | [control-panel.md](control-panel.md) |
| **WebSocket `gc.*`** | `ws/` (usa `platform/ws/vendor_host`) | [api/websocket-gc.md](../api/websocket-gc.md) |

## Reaproveitamento da plataforma NaxTV

- `common/util/{result,color,mat2d,safe_path}` — erros, cores, matrizes 2D e segurança de paths.
- `common/anim/easing` — curvas de interpolação (`outCubic`, `outBack`, `cubic-bezier`, etc.).
- `platform/render/texrender_pool` — pool reutilizável de `gs_texrender_t`.
- `platform/ui/collapsible_section` — seções colapsáveis em 1–3 colunas.
- `platform/ws/{ws_router,obs_data_json,vendor_host}` — vendor `naxtv` e relay assíncrono único.
