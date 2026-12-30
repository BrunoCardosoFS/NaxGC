# Roadmap Global — NaxTV

> **Fase Atual: `dev` (pré-`0.1.0`)**

## Visão Geral por Módulo / Plataforma

| Frente | Estado | Marcos Concluídos | Próximo Passo | Detalhes |
|---|---|---|---|---|
| **Plataforma NaxTV** | 🟡 Em evolução | Arquitetura modular (`common`, `platform`, `IModule`, `WsRouter`, `VendorHost`) | Empacotamento unificado e CI multi-módulo | [`architecture/module-system.md`](architecture/module-system.md) |
| **Módulo `gc`** | 🟡 Pré-`0.1.0` | **M0–M8** e **O1–O6** concluídos; migrado para `src/modules/gc/` | **M9** (aprimoramento do template de referência) e **M10** (Release `0.1.0`) | [`modules/gc/roadmap.md`](modules/gc/roadmap.md) |
| **Módulo `layout`** | 🔴 Especificado | Arquitetura, especificação de presets e contrato WS `layout.*` definidos | **L0** (esqueleto do módulo e opção `NAXTV_MODULE_LAYOUT=ON`) | [`modules/layout/roadmap.md`](modules/layout/roadmap.md) |

## Marcos da Plataforma NaxTV

| # | Marco | Status |
| :---: | :--- | :---: |
| **P0** | **Reestruturação Modular NaxGC → NaxTV:** rename limpo (`naxtv`), `src/common/`, `src/platform/` (`IModule`, `ModuleRegistry`, `WsRouter`, `VendorHost` com vendor `naxtv`), migração do `gc` para `src/modules/gc/`, reorganização de `templates/`, `schemas/`, `tests/` e `docs/`, ADRs 0009 e 0010. | ✅ |
| **P1** | **Validação com 2 Módulos Simultâneos:** habilitar `gc` + `layout` juntos no mesmo binário, validar `system.list_modules`, docks independentes e isolamento entre módulos no CI. | 🔴 |
| **P2** | **Release `0.1.0` (Alpha):** empacotamento Windows/macOS/Linux, revisão de segurança, changelog e guia de instalação. | 🔴 |

## Ciclo de Versões

- **`dev` (atual):** desenvolvimento inicial pré-`0.1.0`.
- **`0.1.0` e série `0.x.x` (`alpha`):** entregas incrementais da suíte NaxTV (módulo GC completo + evolução do módulo Layout).
- **`beta` → `1.0.0-rc-x` → `1.0.0`:** estabilização do contrato público dos módulos e API WebSocket `naxtv`.

## Futuros Módulos Candidatos (Backlog)

- **Placar / Scoreboard** (estado estruturado + timers de partida)
- **Relógio / Cronômetro Global** (sincronização entre cenas e GC)
- **Replay / Stinger** (orquestração de transições)
- **Teleprompter** (dock dedicado + saída de referência)
