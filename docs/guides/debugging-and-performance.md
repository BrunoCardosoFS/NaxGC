# Depuração e desempenho

## Onde olhar

| O que | Onde |
|---|---|
| Logs do plugin | Ajuda → Arquivos de log do OBS; prefixo `[NaxGC]` |
| Quadros perdidos/atrasados | Janela **Estatísticas** do OBS (*Missed frames*, *Skipped frames*, *Frames rendering lag*) |
| Tempo de render da fonte | `obs_source_get_...` + medição interna (ver abaixo) |
| Erros de template | Painel do dock + log (`NXG-E…`/`NXG-W…`) |

## Opções de diagnóstico (previstas, M8)

- **Overlay de debug** (propriedade da fonte): desenha bounding boxes, `id`s das layers, clips ativos e tempo do tick.
- **Log verboso** (propriedade da fonte): eventos de clip, re-rasterizações e trocas de template.
- **Contadores internos**: tempo médio/máximo de `video_tick` e `video_render`, nº de texturas, re-rasterizações por segundo.

## Checklist de desempenho

- Nenhum I/O, parse, serialização JSON ou alocação grande em `video_tick`/`video_render` (ver regras no [AGENTS.md](../../AGENTS.md)).
- Re-rasterização somente para layers sujas (`O(1)` quando limpas); texto digitado com *debounce* no painel.
- Texturas com bbox justo; sem texturas do tamanho do canvas para elementos pequenos.
- Máscaras compostas em 1 passagem de shader (0 `gs_texrender` para sprites individuais; `TexrenderPool` reservado para casos futuros compostos).
- Layers invisíveis ou com opacidade 0 não são desenhadas.

## Suite automatizada de desempenho (`naxgc_perf_tests`)

O executável `naxgc_perf_tests` (rodado automaticamente via `ctest`) verifica:
- **`zero_allocations_idle_steady_state`**: 0 alocações no heap durante 1000 ticks ociosos do `template/`.
- **`zero_allocations_loop_vivo_steady_state`**: 0 alocações no heap durante 1000 ticks com o clip `loop_vivo` ativo.
- **`benchmark_template_choreography_10k_ticks`**: benchmark de 10.000 ticks alternando `show` / `loop_vivo` / `hide` no `template/`.
  - Referência medida (`RelWithDebInfo`, Windows x64): **~4,55 ms para 10.000 ticks (~0,00046 ms / 0,46 µs por tick)**.

## Reproduzindo problemas de fluidez

1. Cena controlada: apenas a fonte NaxGC, saída 1080p60.
2. Rode `show`/`hide` em loop (script via WebSocket) por 10 min.
3. Observe *Estatísticas* e compare com o Browser Source (mesma animação).
4. Se houver picos: ative contadores e cheque re-rasterizações e trocas de template.

## Problemas comuns

| Sintoma | Causas prováveis |
|---|---|
| Texto pisca ao trocar | re-rasterização + animação fora de ordem; use `take` (set + action no mesmo tick) |
| Borda/máscara desalinhada | ids/`x` diferentes entre clips; verifique `at` e `ease` dos triggers |
| Layer não aparece | `visible`/`opacity` base; estado `offair` não revertido; z-order do SVG |
| Cor não muda | `fill` aplicado em grupo sem formas diretas; use `rect`/`path` como layer |
| Borrão ao escalar | falta `rasterScale` |
| Fonte errada | `family` não declarada em `fonts` ou arquivo ausente (`NXG-W002`) |

## Ferramentas externas

- GPU: PIX/RenderDoc (Windows/Linux) para capturar quadros do OBS.
- CPU: Superluminal/Tracy (opcional) para *profiling* do tick.
