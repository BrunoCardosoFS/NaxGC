# 0010 — Módulo Layout como fonte composta nativa na GPU
- Status: Aceita
- Data: 2026-12-29

## Contexto
O segundo módulo do NaxTV precisa montar divisões de tela (2-up, 3-up, 4-up, PiP, etc.) com múltiplas fontes do OBS, transições animadas suaves, crop automático, bordas e cantos arredondados.

## Decisão
Implementar o módulo **`layout`** (`src/modules/layout/`, namespace `naxtv::layout`) como uma **fonte composta nativa na GPU** (`naxtv_layout_source`):

1. **Referência segura às fontes:** cada slot guarda `obs_weak_source_t*` (nunca ponteiro bruto `obs_source_t*`) e valida grafo/ciclos antes de desenhar para evitar recursão infinita caso um layout referencie a si mesmo ou a uma cena ancestral.
2. **Desenho 100% na GPU:** shader `.effect` com *aspect fit* (`cover`/`contain`), *signed distance field* (SDF) para cantos arredondados e bordas nítidas, cor de fundo e composição em z-order reaproveitando `naxtv::TexrenderPool` quando necessário.
3. **Transições determinísticas:** interpolação de posição, escala, crop e opacidade dos slots guiada exclusivamente pelo `seconds` do `video_tick` reutilizando `naxtv::evaluate_easing` (`src/common/anim/easing.hpp`).
4. **Modelo híbrido de presets:** presets embutidos de fábrica (`1-up`, `2-up-side-by-side`, `2-up-asymmetric`, `3-up-grid`, `3-up-focus`, `4-up-grid`, `pip`) combinados com presets JSON customizáveis e operação rápida no dock `"NaxTV - Layouts"` e via WebSocket (`layout.*`).

## Consequências
- (+) Totalmente encapsulado em uma única fonte OBS que pode ser colocada em qualquer cena ou transição.
- (+) Visual consistente e transições suaves a 60 fps sem manipular `obs_sceneitem_t` de cenas do usuário.
- (+) Reaproveita `common/anim/easing`, `common/util/safe_path`, `common/util/color`, `platform/render/texrender_pool`, `platform/ui/collapsible_section` e `platform/ws/vendor_host`.
- (−) Exige cuidado com ciclo de vida de `obs_weak_source_t`, detecção de ciclos de renderização e áudio das fontes filhas (a detalhar no marco L1).

## Alternativas consideradas
- **Controlar `obs_sceneitem_t` dentro de uma cena nativa do OBS:** acopla o plugin à árvore de cenas do usuário, dificulta máscaras SDF arredondadas/bordas e sofre com mutações concorrentes feitas pelo operador.
- **Reusar `manifest.json` + `layout.svg` do GC para definir slots:** adiciona complexidade desnecessária para grades geométricas simples onde um preset JSON normalizado (`0..1`) é muito mais direto.
