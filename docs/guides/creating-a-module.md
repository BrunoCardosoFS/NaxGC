# Como criar um novo módulo no NaxTV

Este guia mostra o passo a passo para adicionar um novo módulo (ex.: `layout`, `scoreboard`, `clock`) seguindo a arquitetura modular definida na [ADR 0009](../decisions/0009-arquitetura-modular-naxtv.md).

## 1. Defina os identificadores canônicos

Escolha um `id` curto em `snake_case` (ex.: `layout`):
- Pasta de código: `src/modules/<id>/`
- Namespace: `naxtv::<id>` (com subnamespaces `ui`, `ws`)
- Prefixo de logs: `[NaxTV][<ID>]`
- Prefixo de códigos de erro: `NX<L>` (ex.: `NXL-*` para `layout`)
- Opção CMake: `NAXTV_MODULE_<ID>`
- Fonte OBS (se houver): `naxtv_<id>_source`
- Dock Qt (se houver): ID `naxtv_<id>_dock`, título `"NaxTV - <Nome>"`
- WebSocket: requests `<id>.<acao>` e eventos `<id>.<evento>`

## 2. Crie a estrutura em `src/modules/<id>/`

```text
src/modules/<id>/
├── CMakeLists.txt
├── <id>_module.hpp          # declara std::unique_ptr<naxtv::IModule> create_<id>_module();
├── <id>_module.cpp          # implementa naxtv::IModule
├── core/                    # lógica pura (SEM OBS/Qt) -> target naxtv_<id>_core
├── render/                  # desenho GPU (opcional)
├── obs/                     # obs_source_info, settings, hotkeys
├── ui/                      # dock Qt independente (reutiliza naxtv_platform_ui)
└── ws/                      # protocolo JSON puro (<id>.*) + bridge para VendorHost
```

## 3. Implemente `IModule`

```cpp
#include "modules/layout/layout_module.hpp"
#include <plugin-support.h>

namespace naxtv::layout {

class LayoutModule final : public naxtv::IModule {
public:
    LayoutModule()
        : descriptor_{"layout", "NaxTV Layouts", PLUGIN_VERSION ? PLUGIN_VERSION : "0.1.0",
                      "Split-screen and multi-source GPU layouts"}
    {}

    const ModuleDescriptor &descriptor() const noexcept override { return descriptor_; }

    void register_sources() override { /* obs_register_source(&layout_source_info); */ }
    void register_ui() override { /* ui::register_dock(); */ }
    void register_ws(naxtv::ws::VendorHost &host) override { /* ws_bridge_.start(host); */ }

    void unregister_ws(naxtv::ws::VendorHost &host) override { /* ws_bridge_.stop(host); */ }
    void unregister_ui() override { /* ui::unregister_dock(); */ }

private:
    ModuleDescriptor descriptor_;
};

std::unique_ptr<naxtv::IModule> create_layout_module()
{
    return std::make_unique<LayoutModule>();
}

} // namespace naxtv::layout
```

## 4. Conecte ao `CMakeLists.txt` e `src/plugin-main.cpp`

No `CMakeLists.txt` raiz:
```cmake
if(NAXTV_MODULE_LAYOUT)
  add_subdirectory(src/modules/layout)
endif()
...
if(NAXTV_MODULE_LAYOUT AND ENABLE_QT AND ENABLE_FRONTEND_API)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE naxtv_layout_obs)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE NAXTV_MODULE_LAYOUT=1)
endif()
```

Em `src/plugin-main.cpp`:
```cpp
#ifdef NAXTV_MODULE_LAYOUT
#include "modules/layout/layout_module.hpp"
#endif
...
#ifdef NAXTV_MODULE_LAYOUT
registry.add_module(naxtv::layout::create_layout_module());
#endif
```

## 5. Regras de ouro

- **Nunca** inclua headers de outro módulo (`src/modules/<outro>/`). Se precisar compartilhar algo, promova para `src/common/` (sem OBS/Qt) ou `src/platform/`.
- **Sempre** respeite `video_tick`/`video_render` (sem I/O, sem JSON, sem bloqueio). Use `VendorHost::emit_event_deferred(...)` para eventos vindos do tick.
- Todos os arrays em respostas/eventos WebSocket devem ser **`array<object>`**.
- Adicione testes em `tests/modules/<id>/` dentro de `if(NAXTV_MODULE_<ID>)` no `tests/CMakeLists.txt`.
- Documente em `docs/modules/<id>/` (`README.md`, `architecture.md`, `roadmap.md`, etc.) e adicione a entrada em `docs/README.md` e `docs/ROADMAP.md`.
- Se o módulo tiver schemas ou templates de referência, coloque em `schemas/<id>/` e `templates/<id>/`.
