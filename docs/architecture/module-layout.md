# Organização do código-fonte

Estrutura de `src/` (`core`, `render`, `obs`, `ui` e `ws` implementados). Nomes de pastas e namespaces: `naxgc::<módulo>`.

```
src/
├── plugin-main.cpp              # obs_module_load / unload, registro da fonte, dock e vendor
├── core/                        # SEM libobs, SEM Qt
│   ├── manifest/                # modelo tipado + parser + validação + svg_inspector
│   ├── scene/                   # Layer, Property, hierarquia, estados
│   ├── anim/                    # Clip, Track, Trigger, Easing, Animator, ActionScheduler
│   ├── engine/                  # Engine, CommandQueue, Snapshot, EventSink, persistência JSON
│   └── util/                    # resultado/erro, cores, matrizes 2D, paths seguros
├── render/                      # depende de core + libobs graphics + lunasvg + Qt (texto)
│   ├── rasterizer_svg.cpp
│   ├── rasterizer_text.cpp
│   ├── texture_cache.cpp
│   ├── texrender_pool.cpp
│   └── renderer.cpp             # desenho em z-order, máscaras e effects
├── obs/                         # integração com libobs
│   ├── naxgc_source.cpp         # obs_source_info (create/tick/render/properties/save)
│   ├── source_registry.cpp      # registro thread-safe de instâncias ativas
│   ├── settings.cpp             # persistência por template em obs_data_t
│   └── hotkeys.cpp              # hotkeys dinâmicas por fonte/template
├── ui/                          # dock Qt gerado do manifest
│   ├── dock.cpp
│   ├── collapsible_section.cpp  # seções colapsáveis em 1–3 colunas
│   ├── control_factory.cpp      # um widget por tipo de controle
│   └── instance_selector.cpp
├── ws/                          # vendor API do obs-websocket
│   ├── ws_protocol.cpp          # protocolo JSON puro e serialização de eventos (testável sem OBS)
│   ├── obs_data_json.cpp        # conversão obs_data_t <-> nlohmann::json
│   ├── requests.cpp             # adapter SourceRegistry <-> WsSourceHost + handlers
│   └── vendor.cpp               # ciclo de vida do vendor 'naxgc' + WsEventRelay assíncrono
tests/
├── test_main.cpp
├── core/                        # animator, easing, engine, manifest, rasterizer, scene, mask, golden, perf
├── ui/                          # control_factory e seções colapsáveis
├── ws/                          # ws_protocol_test (testes do contrato JSON e eventos sem OBS)
└── fixtures/manifests/{valid,invalid}/
schemas/manifest.schema.json
```

## Regras de dependência

```
core  ◄──  render  ◄──  obs
  ▲                       ▲
  ├──────────  ui  ───────┤
  └──────────  ws  ───────┘
```

- `core` não inclui nada de OBS, Qt ou lunasvg. Isso garante testes rápidos e portáveis.
- `render` conhece libobs (`gs_*`), lunasvg e Qt (só para texto).
- `ui` e `ws` falam com o Engine **apenas** pela API pública (`core/engine/engine.hpp`). Nunca acessam `Scene` diretamente.
- `obs` é a cola: instancia Engine + Renderer por fonte e liga `video_tick`/`video_render`.

## Convenções

- Um tipo principal por arquivo; cabeçalho `.hpp`, implementação `.cpp`.
- Erros esperados (template inválido, comando inválido) retornam `Result<T, Error>`; não usam exceções.
- Tipos que guardam recursos gráficos têm destrutor que garante `obs_enter_graphics()` quando necessário.
