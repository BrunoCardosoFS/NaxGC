# Documentação do NaxTV

Ponto de entrada da documentação da suíte **NaxTV** (plugin modular nativo para OBS Studio).

## Mapa geral

| Pasta / arquivo | Conteúdo |
|---|---|
| [`ROADMAP.md`](ROADMAP.md) | Roadmap global da suíte e resumo de status por módulo |
| [`GLOSSARY.md`](GLOSSARY.md) | Glossário da plataforma e dos módulos |
| [`architecture/`](architecture/) | Arquitetura da plataforma NaxTV (módulos, layout de código, threads, WebSocket) |
| [`guides/`](guides/) | Guias transversais (começar, compilar, testar, contribuir, criar módulos, WebSocket) |
| [`decisions/`](decisions/) | ADRs — decisões arquiteturais e histórico |
| [`modules/gc/`](modules/gc/README.md) | Documentação completa do módulo **GC** (manifest, render, animator, API, roadmap) |
| [`modules/layout/`](modules/layout/README.md) | Especificação inicial do módulo **Layout** (divisão de tela multi-fontes) |

## Plataforma (`architecture/`)

- [overview.md](architecture/overview.md) — visão geral da suíte modular e fluxo de inicialização
- [module-system.md](architecture/module-system.md) — interface `IModule`, `ModuleRegistry`, ciclo de vida e opções CMake
- [workspace-layout.md](architecture/workspace-layout.md) — árvore de código, targets CMake e regras de dependência
- [threading-model.md](architecture/threading-model.md) — regras globais de threads (OBS/GPU/Qt/WebSocket/Workers)
- [websocket-router.md](architecture/websocket-router.md) — vendor único `naxtv`, rotas `system.*` e roteamento namespaced

## Guias (`guides/`)

- [getting-started.md](guides/getting-started.md) — primeiros passos para operadores, autores e desenvolvedores
- [building.md](guides/building.md) — pré-requisitos, presets, opções CMake e instalação no OBS
- [testing.md](guides/testing.md) — estratégia de testes (`naxtv_tests`, `naxtv_gc_perf_tests`, decoupling)
- [contributing.md](guides/contributing.md) — fluxo de PRs, commits e estilo
- [websocket-integration.md](guides/websocket-integration.md) — exemplos Companion, Node.js e Python (vendor `naxtv`)
- [creating-a-module.md](guides/creating-a-module.md) — passo a passo para adicionar um novo módulo ao NaxTV

## Módulos

- [**GC (`naxtv::gc`)**](modules/gc/README.md) — gerador de caracteres SVG/JSON ([roadmap](modules/gc/roadmap.md), [manifest](modules/gc/manifest/specification.md), [API WS](modules/gc/api/websocket-gc.md))
- [**Layout (`naxtv::layout`)**](modules/layout/README.md) — divisão de tela multi-fontes na GPU ([roadmap](modules/layout/roadmap.md), [arquitetura](modules/layout/architecture.md), [presets](modules/layout/presets-specification.md), [API WS](modules/layout/websocket-layout.md))

## Decisões (`decisions/`)

Índice e formato em [decisions/README.md](decisions/README.md).

## Regras para manter a documentação

1. Mudou o contrato de um módulo (ex.: manifest GC, preset Layout)? Atualize `docs/modules/<id>/`, `schemas/<id>/` e `templates/<id>/` no mesmo PR.
2. Decisão arquitetural nova? Crie uma ADR em `docs/decisions/`.
3. Concluiu um marco? Atualize o roadmap do módulo e o resumo em `docs/ROADMAP.md`.
4. Documentação em **pt-BR**; código e comentários em **inglês**.
