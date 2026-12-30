# Roadmap — Módulo Layout (`naxtv::layout`)

> **Status:** Especificado (pré-implementação). Próximo marco: **L0**.

| # | Marco | Status |
| :---: | :--- | :---: |
| **L0** | **Esqueleto do módulo:** `src/modules/layout/` com `CMakeLists.txt`, `LayoutModule : IModule`, opção `NAXTV_MODULE_LAYOUT` e registro no `plugin-main.cpp` (sem afetar `gc`). | 🔴 |
| **L1** | **Fonte composta básica e anti-ciclo:** `naxtv_layout_source` com `obs_weak_source_t*`, proteção contra recursão/ciclos, gestão de ciclo de vida das fontes filhas e desenho bruto em grade simples. | 🔴 |
| **L2** | **Presets embutidos e shader SDF:** catálogo de fábrica (`1-up`, `2-up-side-by-side`, `2-up-asymmetric`, `3-up-grid`, `3-up-focus`, `4-up-grid`, `pip`), *aspect fit* (`cover`/`contain`/`stretch`), cantos arredondados, bordas e cor de fundo via `.effect` reutilizando `naxtv::TexrenderPool`. | 🔴 |
| **L3** | **Transições animadas no `video_tick`:** `LayoutEngine` com `CommandQueue`, interpolação de slots via `naxtv::evaluate_easing`, interrupção suave em voo, fade-in/out de slots e testes unitários determinísticos (`tests/modules/layout/`). | 🔴 |
| **L4** | **Dock Qt `"NaxTV - Layouts"`:** seletor de instância, grade visual de seleção rápida de presets, atribuição/troca de fontes por slot (swap), ajustes de estilo (borda, raio, fundo, duração) e persistência nas settings da fonte. | 🔴 |
| **L5** | **WebSocket `layout.*`:** protocolo puro testável sem OBS (`layout.list_sources`, `layout.list_presets`, `layout.get_state`, `layout.apply_preset`, `layout.set_slot`, `layout.swap_slots`, `layout.set_style`) + eventos `layout.*` via `VendorHost::emit_event_deferred`. | 🔴 |
| **L6** | **Presets JSON customizados e schema:** parser/validador seguro (`NXL-E0xx`, `naxtv::resolve_package_path`), JSON Schema em `schemas/layout/preset.schema.json` e exemplos em `templates/layout/`. | 🔴 |
