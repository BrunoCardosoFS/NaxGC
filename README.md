# NaxTV

Suíte modular nativa em **C++17 para OBS Studio** para automação e gráficos de broadcast/streaming, entregue em um **único plugin** (`naxtv`).

> **Status:** `dev`. Evolução acompanhada em [`docs/ROADMAP.md`](docs/ROADMAP.md).

## Módulos

| Módulo | Namespace / ID | Descrição | Status |
|---|---|---|---|
| **GC** | `gc` (`naxtv::gc`) | Gerador de caracteres declarativo em JSON + SVG com animação na GPU, dock Qt gerado do manifest e controle remoto `gc.*`. | `dev` (M0–M8 e O1–O6 concluídos) |
| **Layout** | `layout` (`naxtv::layout`) | Divisão de tela / composição multi-fontes nativa na GPU com presets embutidos + JSON, transições suaves, bordas, cantos arredondados e crop (`layout.*`). | Especificado (L0–L6 pendentes) |

## Por que nativo?

Browser Sources (CEF) perdem quadros e não sincronizam com o relógio de vídeo do OBS. No **NaxTV**, todos os módulos são **fontes nativas** dirigidas exclusivamente pelo `seconds` do `video_tick` e desenhadas diretamente na GPU.

## Arquitetura (resumo)

```text
OBS Studio
  └─ Plugin único: naxtv (ModuleRegistry + VendorHost 'naxtv')
       ├── src/common/          # Result, Color, Mat2D, SafePath, Easing (C++17 puro)
       ├── src/platform/        # IModule, WsRouter (system.*), TexrenderPool, CollapsibleSection
       └── src/modules/
            ├── gc/             # naxtv_gc_source | Dock "NaxTV - GC" | WS gc.*
            └── layout/         # (futuro) naxtv_layout_source | Dock "NaxTV - Layouts" | WS layout.*
```

Detalhes em [`docs/architecture/overview.md`](docs/architecture/overview.md) e [`docs/architecture/module-system.md`](docs/architecture/module-system.md).

## Exemplo rápido — Módulo GC

```json
{
  "layers": {
    "linha1":      { "type": "svg",  "id": "linha1" },
    "linha1mask":  { "type": "svg",  "id": "linha1mask", "role": "mask" },
    "linha1texto": { "type": "text", "id": "txt_linha1", "mask": "linha1mask", "font": "Inter", "size": 46 }
  },
  "animations": {
    "linha1.in": {
      "tracks": [{ "layer": "linha1", "prop": "x", "from": -1200, "to": 0, "dur": 0.6, "ease": "outCubic" }],
      "triggers": [{ "play": "linha1mask.in", "at": 0.15, "mode": "linked" }]
    }
  }
}
```

O template completo de referência está em [`templates/gc/default/`](templates/gc/default/).

## Estrutura do repositório

```text
AGENTS.md          regras e armadilhas para contribuidores e agentes
README.md          este arquivo
docs/              documentação da plataforma e dos módulos (índice em docs/README.md)
templates/         templates de referência por módulo (templates/gc/default/)
schemas/           JSON Schemas por módulo (schemas/gc/manifest.schema.json)
src/
  plugin-main.cpp  bootstrap dos módulos habilitados
  common/          utilitários e easing sem OBS/Qt
  platform/        IModule, ModuleRegistry, WsRouter, VendorHost, UI/render compartilhados
  modules/gc/      módulo GC (vertical slice)
tests/             testes unitários (common, platform, modules/gc) e perf_test
```

## Requisitos

- OBS Studio **30.0+** (Qt 6 e frontend API).
- `obs-websocket` 5.x (incluso no OBS recente) para controle remoto via vendor `naxtv`.
- Para compilar: CMake 3.28+ (VS 2026 exige CMake incluso no VS 2026 ou CMake 4.x), compilador C++17, toolchain da plataforma (ver [`docs/guides/building.md`](docs/guides/building.md)).

## Documentação

- [Índice da documentação](docs/README.md)
- [Roadmap global](docs/ROADMAP.md)
- [Sistema de módulos](docs/architecture/module-system.md)
- [Como criar um novo módulo](docs/guides/creating-a-module.md)
- [Módulo GC](docs/modules/gc/README.md)
- [Módulo Layout (especificação inicial)](docs/modules/layout/README.md)
- [Guia de integração WebSocket](docs/guides/websocket-integration.md)

## Licença

GPL v2 (ver [`LICENSE`](LICENSE)). Fontes em `templates/gc/default/fonts/` mantêm suas próprias licenças (Inter: SIL OFL 1.1, ver `templates/gc/default/fonts/OFL.txt`).
