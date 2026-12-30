# Organização do código-fonte (Workspace Layout)

O **NaxTV** adota organização orientada a **vertical slices por módulo**, mantendo utilitários e infraestrutura compartilhados em `common/` e `platform/`.

```text
src/
├── plugin-main.cpp                # bootstrap mínimo: registra módulos habilitados
├── plugin-support.{h,c.in}        # versão e helpers básicos do obs-plugintemplate
├── common/                        # target: naxtv_common (C++17 puro)
│   ├── CMakeLists.txt
│   ├── anim/easing.{hpp,cpp}      # EasingType, EasingSpec, evaluate_easing, cubic-bezier
│   └── util/                      # result, color, mat2d, safe_path
├── platform/                      # targets: naxtv_platform_ws_core, _ui, _obs
│   ├── CMakeLists.txt
│   ├── module.hpp                 # IModule, ModuleDescriptor
│   ├── module_registry.{hpp,cpp}  # ciclo de vida ordenado e isolado por try/catch
│   ├── render/texrender_pool.*    # pool reutilizável de gs_texrender_t
│   ├── ui/collapsible_section.*   # seção colapsável em grade (1–3 colunas)
│   └── ws/
│       ├── ws_router.*            # roteador JSON puro (system.* + rotas de módulos)
│       ├── obs_data_json.*        # conversão obs_data_t <-> nlohmann::json
│       └── vendor_host.*          # vendor 'naxtv' + SharedEventRelay assíncrono
└── modules/
    ├── gc/                        # vertical slice do módulo GC (naxtv::gc)
    │   ├── CMakeLists.txt         # naxtv_gc_core, _raster, _ui_widgets, _ws_core, _obs
    │   ├── gc_module.{hpp,cpp}    # implementação de naxtv::IModule
    │   ├── core/                  # manifest, scene, anim, engine, property_path
    │   ├── render/                # rasterizer_svg, rasterizer_text, texture_cache, renderer, debug_overlay
    │   ├── obs/                   # gc_source, source_registry, settings, hotkeys
    │   ├── ui/                    # dock, control_factory, instance_selector
    │   └── ws/                    # ws_protocol (gc.*), gc_ws_bridge
    └── layout/                    # (futuro, L0) vertical slice do módulo Layout (naxtv::layout)

templates/
└── gc/default/                    # template de referência do GC (manifest.json, layout.svg, fonts/)

schemas/
└── gc/manifest.schema.json        # JSON Schema do manifest do GC

tests/
├── CMakeLists.txt                 # naxtv_tests + naxtv_gc_perf_tests
├── test_main.cpp                  # QGuiApplication na pilha com escopo explícito
├── common/easing_test.cpp
├── platform/ws_router_test.cpp
└── modules/gc/                    # testes unitários, golden, UI, WS, perf e fixtures/
```

## Targets CMake e grafo de dependência

```text
naxtv_common
  ▲
  ├── naxtv_platform_ws_core  (sem OBS, sem Qt)
  ├── naxtv_platform_ui       (Qt6, sem OBS)
  ├── naxtv_platform_obs      (OBS + obs-frontend-api + ws_core)
  │
  └── naxtv_gc_core           (sem OBS, sem Qt, sem lunasvg)
        ├── naxtv_gc_raster       (lunasvg + Qt6 Gui)
        ├── naxtv_gc_ui_widgets   (naxtv_platform_ui + Qt6 Widgets)
        ├── naxtv_gc_ws_core      (naxtv_platform_ws_core)
        └── naxtv_gc_obs          (naxtv_platform_obs + todos os naxtv_gc_*)
              ▲
              └── naxtv (MODULE OBS: src/plugin-main.cpp)
```

## Regras invariantes

1. `naxtv_common` **nunca** depende de `libobs`, Qt, `lunasvg` ou `nlohmann_json`.
2. `naxtv_platform_*` **nunca** inclui headers ou linka targets de `src/modules/*`.
3. **Módulos nunca dependem uns dos outros.** Se dois módulos precisam do mesmo código, ele sobe para `src/common/` ou `src/platform/`.
4. Cada módulo declara seu próprio `CMakeLists.txt` e pode ser desabilitado no build raiz sem quebrar o restante da suíte.
5. `*_core` e `*_ws_core` permanecem compiláveis e testáveis sem o OBS instalado.
