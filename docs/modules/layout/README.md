# Módulo Layout (`naxtv::layout`)

> **Status:** Especificado — implementação ainda não iniciada (próximo marco: **L0**).

O módulo **Layout** é o segundo módulo planejado da suíte **NaxTV**. Ele permite compor múltiplas fontes do OBS Studio em divisões de tela (2-up, 3-up, 4-up, PiP, etc.) com transições suaves na GPU, *aspect fit* automático, cantos arredondados, bordas e fundos configuráveis.

## Identificadores canônicos

| Item | Valor |
|---|---|
| ID do módulo | `layout` |
| Namespace | `naxtv::layout` (`ui`, `ws`) |
| Opção CMake | `NAXTV_MODULE_LAYOUT` (`OFF` por padrão até L0) |
| Fonte OBS | `naxtv_layout_source` (`"NaxTV Layout"`) |
| Dock Qt | `naxtv_layout_dock` (`"NaxTV - Layouts"`) |
| Prefixos WebSocket | `layout.*` (vendor único `naxtv`) |
| Prefixo de erro | `NXL-*` |
| Prefixo de log | `[NaxTV][LAYOUT]` |

## Documentação

- [architecture.md](architecture.md) — fonte composta GPU, `obs_weak_source_t`, detecção de ciclo, SDF e transições no `video_tick`
- [presets-specification.md](presets-specification.md) — formato JSON de presets e catálogo de presets embutidos
- [websocket-layout.md](websocket-layout.md) — contrato planejado de requests e eventos `layout.*`
- [roadmap.md](roadmap.md) — marcos **L0–L6** e critérios de aceite

## Decisão arquitetural

Ver [ADR 0010 — Módulo Layout como fonte composta nativa na GPU](../../decisions/0010-modulo-layout-fonte-composta-gpu.md).
