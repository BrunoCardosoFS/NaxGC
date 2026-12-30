# Sistema de módulos (`IModule` e `ModuleRegistry`)

Cada funcionalidade grande do NaxTV (GC, Layout, etc.) é implementada como um **módulo** registrado em um único binário de plugin (`naxtv`).

## Interface `IModule`

Definida em [`src/platform/module.hpp`](../../src/platform/module.hpp):

```cpp
struct ModuleDescriptor {
    std::string id;           // identificador canônico curto: "gc", "layout"
    std::string display_name; // nome legível: "NaxTV GC", "NaxTV Layouts"
    std::string version;      // versão do módulo (normalmente PLUGIN_VERSION)
    std::string description;  // descrição curta exibida em system.list_modules
};

class IModule {
public:
    virtual ~IModule() = default;
    virtual const ModuleDescriptor &descriptor() const noexcept = 0;

    // Chamados durante obs_module_load()
    virtual void register_sources() {}
    virtual void register_ui() {}

    // Chamado quando o vendor obs-websocket 'naxtv' está pronto
    virtual void register_ws(ws::VendorHost &host) { (void)host; }

    // Chamados em ordem inversa no encerramento
    virtual void unregister_ws(ws::VendorHost &host) { (void)host; }
    virtual void unregister_ui() {}
    virtual void shutdown() {}
};
```

## Ciclo de vida

### Carregamento (`obs_module_load`)
1. `plugin-main.cpp` instancia cada módulo habilitado em tempo de compilação (`#ifdef NAXTV_MODULE_<ID>`) e adiciona ao `ModuleRegistry::instance()`.
2. `VendorHost::instance().set_plugin_version(PLUGIN_VERSION)`.
3. `ModuleRegistry::load_all()`:
   - Primeira passada: chama `register_sources()` em todos os módulos.
   - Segunda passada: chama `register_ui()` em todos os módulos (um dock por módulo).
4. `VendorHost::instance().start_listening()` escuta `OBS_FRONTEND_EVENT_FINISHED_LOADING`.
5. Quando o frontend termina de carregar, `VendorHost` registra o vendor `naxtv`, registra as rotas `system.*` e chama `ModuleRegistry::register_ws_all(*this)`.

### Encerramento (`obs_module_unload`)
1. `VendorHost::instance().shutdown()` chama `ModuleRegistry::unregister_ws_all(*this)` em ordem **inversa**, remove todas as rotas do `obs-websocket` e encerra o `SharedEventRelay`.
2. `ModuleRegistry::unload_all()` chama `unregister_ui()` em ordem **inversa**, depois `shutdown()` em ordem **inversa**, e destrói os módulos.

Todas as invocações no `ModuleRegistry` são protegidas por `try/catch` para que a falha de um módulo nunca impeça os demais ou derrube o OBS.

## Habilitação via CMake

Cada módulo possui uma opção no `CMakeLists.txt` raiz:

```cmake
option(NAXTV_MODULE_GC "Build NaxTV GC (Character Generator) module" ON)
option(NAXTV_MODULE_LAYOUT "Build NaxTV Layout (Split-Screen) module" OFF)
```

Quando desligada:
- A pasta `src/modules/<id>` **não** é adicionada via `add_subdirectory`.
- A macro `NAXTV_MODULE_<ID>` **não** é definida no `plugin-main.cpp` nem nos testes.
- O plugin `naxtv` continua compilando e carregando normalmente com os demais módulos (validado no build `-DNAXTV_MODULE_GC=OFF`).

## Docks independentes

Conforme a [ADR 0009](../decisions/0009-arquitetura-modular-naxtv.md), cada módulo registra seu próprio dock Qt usando `obs_frontend_add_dock_by_id`:
- GC: ID `naxtv_gc_dock`, título `"NaxTV - GC"`.
- Layout *(futuro)*: ID `naxtv_layout_dock`, título `"NaxTV - Layouts"`.

Isso permite que o operador do OBS empilhe os docks em abas, deixe ambos lado a lado ou separe em monitores distintos usando a UI nativa do OBS.

Para criar um módulo novo, siga [`../guides/creating-a-module.md`](../guides/creating-a-module.md).
