# Arquitetura interna — Módulo Layout (`naxtv::layout`)

## Visão geral

O módulo `layout` é implementado como uma **fonte composta nativa na GPU** (`naxtv_layout_source`) que referencia outras fontes do OBS via `obs_weak_source_t*` e as desenha dentro de uma única saída configurada (ex.: `1920x1080`).

## Estrutura planejada em `src/modules/layout/`

```text
src/modules/layout/
├── CMakeLists.txt
├── layout_module.{hpp,cpp}      # implementação de naxtv::IModule
├── core/                        # C++17 puro (sem OBS/Qt) -> naxtv_layout_core
│   ├── preset_types.hpp         # LayoutPreset, SlotDef, LayoutStyle, TransitionSpec
│   ├── preset_builtins.{hpp,cpp}# catálogo embutido (1-up, 2-up, 3-up, 4-up, pip)
│   ├── preset_parser.{hpp,cpp}  # parse/validação segura de presets JSON (nlohmann/json)
│   ├── layout_engine.{hpp,cpp}  # CommandQueue, interpolação de slots via common/anim/easing
│   └── cycle_detector.{hpp,cpp} # validação lógica opcional de grafo
├── render/
│   └── layout_renderer.{hpp,cpp}# shader .effect (crop/cover/contain + SDF bordas/raios) + TexrenderPool
├── obs/
│   └── layout_source.{hpp,cpp}  # obs_source_info (naxtv_layout_source), settings, weak refs
├── ui/
│   └── layout_dock.{hpp,cpp}    # dock "NaxTV - Layouts" (reutiliza CollapsibleSection)
└── ws/
    ├── ws_protocol.{hpp,cpp}    # requests/eventos layout.* (testável sem OBS)
    └── layout_ws_bridge.{hpp,cpp}# integração com naxtv::ws::VendorHost
```

## Infraestrutura reutilizada da plataforma

| Componente | Origem | Uso no `layout` |
|---|---|---|
| `EasingSpec` / `evaluate_easing` | `common/anim/easing.hpp` | curvas de transição entre presets |
| `Result<T, E>` / `Diagnostic` | `common/util/result.hpp` | validação de presets e comandos |
| `Color` / `parse_color` | `common/util/color.hpp` | cor de fundo e bordas dos slots |
| `resolve_package_path` / `read_package_file_bounded` | `common/util/safe_path.hpp` | carregamento seguro de presets JSON |
| `TexrenderPool` | `platform/render/texrender_pool.hpp` | render intermediário de fontes filhas |
| `CollapsibleSection` | `platform/ui/collapsible_section.hpp` | seções do dock `"NaxTV - Layouts"` |
| `VendorHost` / `WsRouter` | `platform/ws/` | rotas e eventos `layout.*` no vendor `naxtv` |

## Referência segura de fontes e anti-ciclo

- Cada slot armazena `obs_weak_source_t*` (nunca ponteiro bruto `obs_source_t*`).
- Em `video_render`, antes de desenhar uma fonte filha, o `layout_source`:
  1. Adquire temporariamente via `obs_weak_source_get_source(...)` (com RAII release).
  2. Mantém uma pilha thread-local de ponteiros de fonte em renderização para **detectar e abortar qualquer ciclo** (ex.: Layout A → Cena X → Layout A).
  3. Registra/desregistra o slot via `obs_source_add_active_child` / `obs_source_remove_active_child` ou `obs_source_inc_showing` / `obs_source_dec_showing` para garantir que fontes de vídeo/browser estejam ativas quando o layout estiver no ar.

## Pipeline GPU (`.effect` SDF)

1. Desenha fundo sólido (ou transparente).
2. Ordena slots por `zIndex` (crescente).
3. Para cada slot visível (com `opacity > 0` e dimensões válidas):
   - Renderiza a fonte filha em um `gs_texrender_t` do `naxtv::TexrenderPool` (ou diretamente quando sem crop/SDF).
   - Calcula retângulo UV conforme `fit`:
     - **`cover`**: preenche todo o slot mantendo proporção (corte centralizado ou offset `panX`/`panY`).
     - **`contain`**: exibe a fonte inteira dentro do slot mantendo proporção.
     - **`stretch`**: estica para ocupar todo o slot.
   - Aplica um único shader `.effect` usando *Signed Distance Field* (SDF) para:
     - recorte suave com cantos arredondados (`borderRadius`);
     - borda interna/externa nítida (`borderWidth`, `borderColor`);
     - opacidade interpolada (`opacity`).

## Transições no `video_tick`

- Quando `apply_preset`, `swap_slots` ou `set_slot` é enfileirado:
  - No `video_tick`, o `LayoutEngine` captura o estado interpolado atual de cada slot (permitindo interrupção suave em meio a uma transição!).
  - Avança `t` usando exclusivamente `seconds` do `video_tick`.
  - Calcula `u = evaluate_easing(easing, t / duration)` e interpola `x`, `y`, `width`, `height`, `opacity`, `borderRadius`, `borderWidth` e `borderColor`.
  - Slots que deixam de existir fazem fade-out antes de liberar a referência; slots novos fazem fade-in.
