# Pipeline de renderização

Implementado em `src/modules/gc/render/`. Toda chamada `gs_*` roda na thread gráfica.

## Visão geral

```
Carga (worker)                 Tick (gráfica)                 Render (gráfica)
SVG ──► prepare() + bboxes ─►  layers sujas?  ─► rasteriza ─►  para cada layer em z-order:
fontes ─► FontRegistry (UI)     (texto/cor)     (DOM lunasvg/Qt) matriz × opacidade × (máscara 1-pass)
                                                   │               gs_draw_sprite
                                                   ▼
                                            gs_texture_t (cache)
```

## Rasterização

### Layers `svg`
- Para cada layer, renderiza **apenas o nó** (e descendentes que não sejam outras layers) com lunasvg: `getElementById(id)` → bbox → bitmap (escrita direta sem cópia extra no buffer final).
- Na preparação off-thread (`SvgRasterizer::prepare`), o documento SVG isolado por layer já é pré-parseado em `CachedLayerSvgDoc` e os bboxes de repouso são calculados fora da thread gráfica.
- **Isolamento de nós aninhados:** para preservar filtros, gradientes, `<defs>` e transformações acumuladas, os nós ancestrais até o `<svg>` raiz permanecem visíveis (`display` normal), enquanto elementos irmãos fora da linhagem são ocultados.
- **Prevenção de duplicatas:** se um grupo SVG contiver filhos que foram declarados como layers próprias no manifest, esses elementos filhos recebem `display="none"` durante a rasterização da camada-pai, impedindo que os pixels dos filhos sejam "queimados" na textura do pai.
- Textura com **bbox justo** (+ margem de 2 px para antialias) em vez de canvas inteiro; guarda o `offset` (posição do bbox no canvas obtida via `elem.getBBox().transformed(elem.getAbsoluteTransform())`) para desenhar no lugar certo. Reduz memória e tempo de upload.
- Formato: BGRA 8 bits, alfa **pré-multiplicado**.
- Mudança de `fill`/`stroke`/`strokeWidth` → para formas diretas (`rect`, `path`, `circle`, etc.), aplica `setAttribute` + `updateLayout()` no DOM `lunasvg` em cache sem re-parsear o XML; para grupos complexos, reescreve e re-rasteriza **só essa layer**.

### Layers `text`
- Quadro vem do `<rect id="txt_*">` (bbox no SVG). Texto desenhado com `QPainter` em `QImage` (ARGB32 pré-multiplicado) do tamanho do quadro (cópia em bloco único quando stride é contíguo).
- Fonte: família + peso + tamanho; fontes do pacote são deduplicadas por hash no `FontRegistry` e carregadas na thread UI via `QFontDatabase::addApplicationFontFromData` (zero chamadas de fonte na thread gráfica).
- Overflow: `shrink` (reduz até `minSize` via busca binária em ≤ 8 passos), `clip`, `ellipsis`, `wrap` (com `maxLines`).
- Alinhamento horizontal/vertical, `letterSpacing`, `lineHeight`, `uppercase`.

### Escala e qualidade (estratégia híbrida)
- Rasteriza em `canvas_scale × effectiveRasterScale`.
- **Detecção automática:** se `rasterScale` não for informado na layer, o loader inspeciona a base, `states` e tracks de `clips` daquela layer para descobrir o maior `scale`/`scaleX`/`scaleY` atingido (mínimo `1.0`, limitado a um teto de segurança como `4.0` para proteger VRAM).
- **Override manual:** se a layer declarar `rasterScale` no manifest (ex.: `1.5`), esse valor prevalece sobre o cálculo automático.
- Filtro linear; sem mipmaps (evita borrão em animações de escala).

## Texturas e cache

- `TextureCache`: uma textura por layer; layers SVG puramente estáticas são criadas como imutáveis (flag `0`), enquanto layers `text` ou SVG com mutações dinâmicas usam `GS_DYNAMIC` e atualização in-place via `gs_texture_set_image`.
- Re-rasterização só quando `any_layer_dirty` estiver ativo (`O(1)` no steady state). Limite de re-rasterizações por tick configurável (`kDefaultMaxRerastersPerFrame`).
- Liberação em `destroy`, troca de template e `obs_module_unload`, sempre com `obs_enter_graphics()`.
- Ponteiros `gs_technique_t*` são cacheados na compilação dos effects (zero lookup por string durante o desenho).

## Desenho

Para cada layer visível, em z-order:

1. Calcular matriz mundial (`parent × local`, com `origin`/pivô) e opacidade efetiva. A composição de matriz afim 2D segue `T(pivot + offset) · R(rot) · S(scale) · T(-pivot)`.
2. O `libobs` adota vetores-linha (`mul(float4(pos, 1.0), ViewProj)`). A estrutura `struct matrix4` mapeia linhas e translação em:
   - `m.x = (a, b, 0, 0)`
   - `m.y = (c, d, 0, 0)`
   - `m.z = (0, 0, 1, 0)`
   - `m.t = (tx, ty, 0, 1)`
3. `gs_matrix_push()`; aplicar matriz combinada via `gs_matrix_mul(&m)`.
4. Blend pré-multiplicado: `gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA)`.
5. Efeito da layer (`kLayerEffectSource`) com conversão sRGB → linear e modulação de opacidade; desenha o quad com textura `gs_draw_sprite`.
6. `gs_matrix_pop()`.

Fonte registrada com `OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE | OBS_SOURCE_SRGB`. A flag `OBS_SOURCE_DO_NOT_DUPLICATE` garante que transições de cena e o Modo Estúdio (Preview vs Program) compartilhem a mesma instância viva da fonte por referência, evitando clones paralelos e garantindo sincronia perfeita ao cortar cenas.

## Máscaras

Layer com `mask: "<nome>"` é composta em **1 única passagem de GPU** (`kMaskEffectSource`), sem alvos intermediários (`gs_texrender`):

1. Na CPU, calcula-se a matriz afim 2D que mapeia as coordenadas UV `[0..1]` da layer diretamente para as coordenadas UV `[0..1]` da textura da máscara (`inv(mask_uv_to_canvas) * layer_uv_to_canvas`).
2. Se a matriz da máscara for singular (ex.: `scaleX == 0`), modo `alpha` é pulado e modo `inverse` é desenhado sem máscara.
3. No shader, o *vertex shader* projeta `mask_uv` e o *pixel shader* (*branchless*) amostra `image` e `target` com `step()` nos limites `[0, 1]`, aplicando `maskMode` (`alpha` ou `inverse`) e opacidade diretamente sobre o quad justo da layer.

O `TexrenderPool` é preservado no módulo para uso futuro em máscaras compostas (grupos com múltiplos descendentes).

Otimizações ativas:
- Zero alocações e zero render targets full-canvas por quadro para máscaras de sprite único.
- Pular layers/máscaras invisíveis ou com opacidade 0.

## Ordem e hierarquia

- z-order = ordem dos elementos no SVG.
- Layers filhas desenham logo após o pai (ordem do SVG) com matriz/opacidade herdadas.
- Máscaras com `role: mask` nunca entram na lista de desenho.

## Desempenho (metas)

| Item | Meta |
|---|---|
| Tempo de `video_tick` + `video_render` por fonte | < 1 ms típico (template de exemplo, 1080p) |
| Alocações por quadro | zero (steady state) |
| Re-rasterização de texto | < 2 ms por layer |
| Uploads de textura por quadro | apenas layers sujas |

Medição e ferramentas: [guides/debugging-and-performance](../guides/debugging-and-performance.md).

## Riscos conhecidos

- Suporte de `<text>` no lunasvg é limitado → por isso texto vive em layers `text` (Qt).
- Fidelidade de filtros SVG (blur, sombras) pode variar → preferir recursos simples no layout ou rasterizar sombras como layers separadas.
- Fontes: uso de fontes do pacote depende de licença; documentar no template.
