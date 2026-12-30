# 0009 — Arquitetura modular da suíte NaxTV (plugin único e vertical slices)
- Status: Aceita
- Data: 2026-12-29

## Contexto
O projeto nasceu como **NaxGC**, focado apenas em gerador de caracteres (GC). Com a necessidade de incorporar novos recursos de broadcast — começando por divisão de tela / layouts multi-fontes (`layout`) — manter tudo sob o nome e estrutura de um único módulo geraria acoplamento, duplicação de infraestrutura (easing, fila de comandos, pool de texrender, widgets Qt, relay WebSocket) e atrito para evoluir cada funcionalidade de forma independente.

Como o projeto ainda está em `dev` (pré-`0.1.0`), é o momento ideal para realizar uma transição limpa sem carregar débito de aliases legados.

## Decisão
1. **Plugin único (`naxtv`) com arquitetura modular interna:** um único binário/instalador (`naxtv.dll`/`naxtv.so`/`naxtv.plugin`), evitando múltiplos instaladores e facilitando o compartilhamento de runtime entre módulos.
2. **Organização em *vertical slices*:**
   - `src/common/`: C++17 puro, sem OBS/Qt/lunasvg/nlohmann_json (`Result`, `Color`, `Mat2D`, `SafePath`, `Easing`).
   - `src/platform/`: infraestrutura compartilhada sem dependência de módulos (`IModule`, `ModuleRegistry`, `TexrenderPool`, `CollapsibleSection`, `WsRouter`, `VendorHost`, `obs_data_json`).
   - `src/modules/<id>/`: cada módulo possui seu próprio `CMakeLists.txt`, namespace (`naxtv::<id>`), implementação de `IModule` e opção CMake (`NAXTV_MODULE_<ID>`).
   - **Proibição de acoplamento cruzado:** módulos nunca incluem headers ou linkam uns aos outros.
3. **Vendor WebSocket único (`naxtv`) com roteamento namespaced:** substitui o vendor `naxgc` ([ADR 0005](0005-vendor-api-do-obs-websocket.md)). `WsRouter` expõe `system.get_info` e `system.list_modules`; módulos registram rotas `<id>.*` e emitem eventos `<id>.*` via um único `SharedEventRelay` assíncrono (`VendorHost::emit_event_deferred`), mantendo `video_tick` livre de serialização JSON.
4. **Docks Qt independentes por módulo:** cada módulo registra seu próprio dock no OBS (ex.: `"NaxTV - GC"`, `"NaxTV - Layouts"`), aproveitando o sistema nativo de abas e monitores do OBS.
5. **Rename limpo (pré-`0.1.0`):** `naxgc` → `naxtv`, fonte `naxtv_gc_source` (`"NaxTV GC"`), dock `naxtv_gc_dock` (`"NaxTV - GC"`), hotkeys `naxtv.gc.*`, `meta.requires.naxtv`, templates em `templates/gc/default/` e schemas em `schemas/gc/manifest.schema.json`.
6. **Prefixos de erro:** `NXT-*` para a plataforma, `NXG-*` mantido para o módulo GC (evita churn em códigos já especificados) e `NXL-*` reservado para o módulo Layout.

## Consequências
- (+) Novos módulos entram como pastas isoladas em `src/modules/<id>/` reaproveitando `common` e `platform`.
- (+) Compilar com `-DNAXTV_MODULE_GC=OFF` comprova objetivamente ausência de acoplamento no host.
- (+) Um único canal `obs-websocket` simplifica clientes como Companion/Stream Deck (`system.list_modules`).
- (+) Um único `SharedEventRelay` evita criar uma thread de serialização por módulo.
- (−) Quebra intencional de compatibilidade com cenas/scripts/manifests pré-`0.1.0` que usavam `naxgc`.

## Alternativas consideradas
- **Monorepo com múltiplos plugins OBS (`naxtv-gc`, `naxtv-layout`):** mais complexo para distribuir/instalar e duplica o ciclo de vida de vendor/threads no OBS.
- **Plugin host com DLLs dinâmicas em runtime:** superfície desnecessária de ABI C++, versionamento e segurança para um projeto mantido em um único repositório.
- **Dock único com abas internas:** impede separar os controles de GC e Layout em monitores diferentes no OBS.
