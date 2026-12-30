# Especificação de Presets — Módulo Layout (`schema: 1`)

> **Rascunho de especificação (pré-L0).** O schema JSON final será publicado em `schemas/layout/preset.schema.json` no marco **L6**.

## Princípios

- Coordenadas normalizadas **`[0.0 .. 1.0]`** relativas ao canvas de saída da fonte `naxtv_layout_source`, facilitando uso em 1080p, 720p, 4K ou vertical (9:16).
- `gap` e `padding` globais em pixels de referência (escalados proporcionalmente se necessário) ou fração do canvas.
- Presets embutidos de fábrica seguem exatamente o mesmo modelo de dados (`LayoutPreset`) dos presets JSON carregados do disco.

## Exemplo de preset JSON

```json
{
  "$schema": "../../../schemas/layout/preset.schema.json",
  "schema": 1,
  "id": "custom.debate-3up",
  "name": "Debate 3 Câmeras",
  "style": {
    "background": "#0a0f1c",
    "padding": 0.02,
    "gap": 0.015,
    "borderRadius": 12.0,
    "borderWidth": 2.0,
    "borderColor": "#2a3b5c"
  },
  "transition": {
    "duration": 0.45,
    "ease": "outCubic"
  },
  "slots": [
    {
      "id": "host",
      "x": 0.0,
      "y": 0.0,
      "w": 0.65,
      "h": 1.0,
      "zIndex": 0,
      "fit": "cover"
    },
    {
      "id": "guest1",
      "x": 0.665,
      "y": 0.0,
      "w": 0.335,
      "h": 0.4925,
      "zIndex": 1,
      "fit": "cover"
    },
    {
      "id": "guest2",
      "x": 0.665,
      "y": 0.5075,
      "w": 0.335,
      "h": 0.4925,
      "zIndex": 1,
      "fit": "cover"
    }
  ]
}
```

## Catálogo de presets embutidos previstos (L2)

| ID | Descrição | Nº de slots |
|---|---|---|
| `1-up` | Tela cheia única (ideal para transicionar de/para divisão de tela) | 1 |
| `2-up-side-by-side` | Duas fontes lado a lado (50% / 50%) | 2 |
| `2-up-asymmetric` | Destaque principal (65%) + lateral (35%) | 2 |
| `3-up-grid` | Dois no topo + um centralizado embaixo | 3 |
| `3-up-focus` | Um principal à esquerda + dois empilhados à direita | 3 |
| `4-up-grid` | Grade 2×2 simétrica | 4 |
| `pip` | Fundo tela cheia + janela *Picture-in-Picture* no canto inferior direito | 2 |

## Campos de um slot

| Campo | Tipo | Padrão | Descrição |
|---|---|---|---|
| `id` | `string` | obrigatório | Identificador único do slot dentro do preset (`main`, `guest1`…) |
| `x`, `y` | `number` (`0..1`) | obrigatório | Canto superior esquerdo normalizado |
| `w`, `h` | `number` (`0..1`) | obrigatório | Largura e altura normalizadas (`> 0`) |
| `zIndex` | `integer` | `0` | Ordem de empilhamento (maior = por cima) |
| `fit` | `"cover" \| "contain" \| "stretch"` | `"cover"` | Modo de encaixe da proporção da fonte |
| `panX`, `panY` | `number` (`0..1`) | `0.5` | Ponto focal usado no modo `cover` |
| `borderRadius` | `number` | herda `style` | Sobrescrita opcional do raio de canto em pixels |
| `borderWidth` | `number` | herda `style` | Sobrescrita opcional da espessura da borda em pixels |
| `borderColor` | `string` (`#rrggbb[aa]`) | herda `style` | Sobrescrita opcional da cor da borda |
