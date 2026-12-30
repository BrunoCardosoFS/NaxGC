# Guia completo de autoria de templates

Um template do **NaxTV GC** é um pacote declarativo em pasta local contendo o visual vetorial (`layout.svg`), a coreografia e controles (`manifest.json`) e as fontes do projeto (`fonts/`). Não há HTML, JavaScript ou código C++ específico por template.

Use o pacote [`templates/gc/default/`](../../../../templates/gc/default/) como ponto de partida e consulte a referência completa da especificação em [`manifest/specification.md`](../manifest/specification.md).

---

## 1. Estrutura do pacote e segurança

Um pacote típico tem a seguinte organização:

```text
meu-template/
  manifest.json        # contrato, layers, painel, animações, estados e ações (máx. 1 MB)
  layout.svg           # visual vetorial em z-order (máx. 8 MB)
  fonts/
    Inter.ttf          # fontes TTF/OTF usadas nas layers de texto (máx. 20 MB/arquivo)
    OFL.txt            # licença da fonte (boa prática para distribuição)
```

Regras de segurança aplicadas no carregamento:
- **Caminhos relativos estritos**: nunca use caminhos absolutos, `..` (traversal) ou symlinks apontando para fora da pasta do template (`NXG-E003`).
- **Sem rede nem recursos externos**: referências `href` HTTP/arquivo no SVG são bloqueadas; embuta vetores diretamente no SVG.
- **Limites padrão**: até 512 layers, 512 clips, 64 triggers por clip, profundidade máxima de 16 triggers encadeados e 256 instâncias simultâneas (`NXG-E060`).

---

## 2. Configurando o VS Code com JSON Schema

O repositório fornece [`schemas/gc/manifest.schema.json`](../../../../schemas/gc/manifest.schema.json) (JSON Schema Draft 2020-12). Ao adicionar `"$schema"` no topo do `manifest.json`, editores como o VS Code passam a oferecer autocomplete, documentação inline e validação de tipos enquanto você digita:

```json
{
  "$schema": "../schemas/gc/manifest.schema.json",
  "schema": 1,
  "meta": {
    "id": "meu.estudio.lower-third",
    "name": "Lower Third Principal",
    "version": "0.1.0",
    "requires": { "naxtv": ">=0.1.0" }
  }
}
```

> [!TIP]
> Se o seu template estiver fora do repositório do NaxTV GC, aponte `"$schema"` para o caminho relativo ou local do arquivo `manifest.schema.json`, ou configure `json.schemas` no `.vscode/settings.json`. Campos experimentais ou metadados privados podem usar o prefixo `x-` sem gerar avisos `NXG-W004`.

---

## 3. Passo a passo: construindo um GC do zero (estudo de caso `templates/gc/default/`)

### Passo 1 — Desenhe o SVG na pose final ("no ar")

1. Crie o documento no Inkscape ou Figma com `width`, `height` e `viewBox` idênticos ao `canvas` do manifest (ex.: `1920×1080`).
2. **Desenhe tudo na posição de repouso (no ar)**. No NaxTV GC, `x` e `y` das animações são **deslocamentos em pixels a partir do SVG**, não coordenadas absolutas.
3. **Ordem dos elementos = z-order**: o que aparece primeiro no SVG fica atrás; o que aparece depois fica na frente.
4. **Texto usa quadro `<rect>`**: nunca use `<text>` para conteúdo dinâmico. Crie um `<rect id="txt_..." fill="none"/>` indicando a área útil onde o Qt vai rasterizar o texto.
5. **Máscaras ficam em um grupo dedicado ao final** (ex.: `<g id="masks">`) com formas sólidas.

Veja o exemplo de [`templates/gc/default/layout.svg`](../../../../templates/gc/default/layout.svg):

```xml
<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080" viewBox="0 0 1920 1080">
  <!-- Linha 1: rastro/borda atrás, barra principal no meio, quadro de texto na frente -->
  <rect id="linha1border" x="260" y="820" width="1100" height="84" fill="#ffd23f"/>
  <rect id="linha1"       x="260" y="820" width="1100" height="84" fill="#0b2a5b"/>
  <rect id="txt_linha1"   x="292" y="820" width="1036" height="84" fill="none"/>

  <!-- Grupo com filho aninhado: tag_aovivo_dot herda matriz e opacidade de tag_aovivo -->
  <g id="tag_aovivo">
    <rect x="96" y="772" width="148" height="36" rx="18" fill="#d00000"/>
    <circle id="tag_aovivo_dot" cx="120" cy="790" r="7" fill="#ffffff"/>
    <rect id="txt_aovivo" x="138" y="772" width="98" height="36" fill="none"/>
  </g>

  <!-- Máscaras: nunca são desenhadas diretamente -->
  <g id="masks">
    <rect id="linha1mask" x="260" y="820" width="1100" height="84" fill="#ffffff"/>
  </g>
</svg>
```

Consulte mais regras de exportação de Inkscape e Figma em [svg-conventions.md](svg-conventions.md).

### Passo 2 — Declare fontes e layers no `manifest.json`

Cada elemento animado ou editável do SVG vira uma entrada em `layers`:

```json
"fonts": [
  { "family": "Inter", "file": "fonts/Inter.ttf" }
],

"layers": {
  "linha1":       { "type": "svg", "id": "linha1" },
  "linha1border": { "type": "svg", "id": "linha1border" },
  "linha1mask":   { "type": "svg", "id": "linha1mask", "role": "mask" },
  "linha1texto": {
    "type": "text", "id": "txt_linha1",
    "text": "", "font": "Inter", "weight": 700, "size": 46, "color": "#ffffff",
    "align": "left", "valign": "middle", "overflow": "shrink", "minSize": 28,
    "mask": "linha1mask", "maskMode": "alpha"
  },
  "logo":           { "type": "svg", "id": "logo", "origin": [0.5, 0.5] },
  "tag_aovivo":     { "type": "svg", "id": "tag_aovivo" },
  "tag_aovivo_dot": { "type": "svg", "id": "tag_aovivo_dot", "origin": [0.5, 0.5] }
}
```

Pontos-chave:
- **`origin`**: pivô normalizado `[0..1, 0..1]` do bbox da layer. O padrão `[0, 0]` (canto superior esquerdo) faz `scaleX: 0 → 1` abrir da esquerda para a direita; `[0.5, 0.5]` centraliza rotações e escalas (ideal para `logo` e pontos pulsantes).
- **`role: "mask"`**: oculta a layer do desenho normal e a disponibiliza para `mask` em outras layers.
- **Formas diretas vs grupos**: use `<rect>`, `<circle>` ou `<path>` diretamente como layer sempre que quiser animar ou vincular `fill`, `stroke` ou `strokeWidth`.

### Passo 3 — Defina `states` e `initialState`

Use `initialState: "offair"` para que o template carregue escondido e limpo antes do primeiro "Entrar", e crie estados adicionais para temas visuais:

```json
"initialState": "offair",
"states": {
  "offair": {
    "layers.linha1.scaleX": 0,
    "layers.linha1border.scaleX": 0,
    "layers.linha1mask.scaleX": 0,
    "layers.logo.scale": 0,
    "layers.tag_aovivo.opacity": 0
  },
  "tema_azul": {
    "layers.linha1.fill": "#0b2a5b",
    "layers.linha1texto.color": "#ffffff"
  },
  "tema_vermelho": {
    "layers.linha1.fill": "#b00020",
    "layers.linha1texto.color": "#ffffff"
  }
}
```

### Passo 4 — Construa a coreografia com `animations` e `triggers`

Divida a animação em clips pequenos e reutilizáveis, orquestrados por um clip-pai (`main.in` / `main.out`):

```json
"animations": {
  "main.in": {
    "triggers": [
      { "play": "logo.in",   "at": 0.0 },
      { "play": "linha1.in", "at": 0.15 }
    ]
  },
  "linha1.in": {
    "tracks": [
      { "layer": "linha1", "prop": "scaleX", "from": 0, "to": 1, "start": 0.08, "dur": 0.8, "ease": "outCubic" }
    ],
    "triggers": [
      { "play": "linha1border.in", "at": 0.0,  "mode": "linked" },
      { "play": "linha1mask.in",   "at": 0.08, "mode": "linked" }
    ]
  },
  "linha1.out": {
    "tracks": [
      { "layer": "linha1", "prop": "scaleX", "to": 0, "dur": 0.65, "ease": "inCubic" }
    ]
  },
  "loop_vivo": {
    "loop": true,
    "duration": 2.0,
    "tracks": [
      { "layer": "tag_aovivo_dot", "prop": "opacity", "keys": [[0, 1], [1, 0.35], [2, 1]], "ease": "inOutSine" }
    ]
  }
}
```

Boas práticas de animação:
- **Omita `from` nas saídas (`*.out`)**: quando `from` é omitido, o motor captura o valor efetivo atual no instante do disparo, tornando interrupções no meio da entrada suaves e sem saltos.
- **`mode: "linked"` vs `"detached"`**: filhos `linked` são interrompidos junto com o pai e o pai só emite `clip_finished` quando todos os filhos `linked` terminarem.
- **`loop: true`**: exige sempre `duration` explícita para definir o período de repetição.

### Passo 5 — Monte `panel` e `actions`

```json
"panel": {
  "title": "Lower Third",
  "sections": [
    {
      "title": "Conteúdo",
      "controls": [
        { "key": "linha1", "label": "Nome", "type": "text", "bind": "layers.linha1texto.text", "default": "", "placeholder": "Nome do entrevistado", "maxLength": 80 }
      ]
    },
    {
      "title": "Exibição",
      "controls": [
        { "type": "button", "label": "▶ Entrar", "action": "show", "style": "primary", "hotkey": "NaxTV GC: Entrar" },
        { "type": "button", "label": "■ Sair",   "action": "hide", "hotkey": "NaxTV GC: Sair" }
      ]
    }
  ]
},
"actions": {
  "show": [
    { "play": "main.in" },
    { "play": "loop_vivo", "delay": 1.2 }
  ],
  "hide": [
    { "play": "main.out" },
    { "stop": "loop_vivo", "delay": 1.0 }
  ]
}
```

---

## 4. Receitas de recursos avançados

### Controles completos do painel (`panel`)

- **`number` com slider e unidade** (ideal para placares, tempos ou escalas):
  ```json
  { "key": "placar_casa", "label": "Gols Casa", "type": "number", "bind": "layers.placar_a.text", "default": 0, "min": 0, "max": 99, "step": 1 }
  ```
  Ou com slider visual:
  ```json
  { "key": "largura_extra", "label": "Escala X", "type": "number", "bind": "layers.barra.scaleX", "default": 1.0, "min": 0.5, "max": 1.5, "step": 0.05, "slider": true, "unit": "x" }
  ```
- **`text` multilinha com quebra ou reticências**:
  Configure `overflow: "wrap"` (`maxLines: 2`, `lineHeight: 1.2`) ou `overflow: "ellipsis"` na layer `text`, e use `"multiline": true` no controle do painel. Para disparar uma ação ao pressionar Enter em campos de uma linha, use `"submitAction": "minha_acao"`.
- **`dropdown` atribuindo valor direto (`value` + `bind`) vs temas (`apply`)**:
  ```json
  {
    "key": "alinhamento", "label": "Alinhamento", "type": "dropdown", "bind": "layers.titulo.align", "default": "left",
    "options": [
      { "label": "Esquerda", "value": "left" },
      { "label": "Centralizado", "value": "center" }
    ]
  }
  ```
- **`label` e `separator`**: organizam seções extensas sem precisar de `key`.
- **`columns: 2` ou `3`** na seção: dispõe controles lado a lado (ótimo para placar Casa × Visitante ou par de botões Entrar/Sair).

### Animações avançadas, markers e máscaras inversas

- **Curva `cubic-bezier`** (no lugar do nome de easing):
  `"ease": [0.22, 1.0, 0.36, 1.0]` (`x1` e `x2` devem estar em `[0, 1]`).
- **Triggers por `markers` (`on: "marker:<nome>"`) e fim de clip (`on: "end"`)**:
  ```json
  "entrada_card": {
    "markers": { "revela_texto": 0.25 },
    "tracks": [
      { "layer": "card", "prop": "x", "from": -600, "to": 0, "dur": 0.5, "ease": [0.22, 1, 0.36, 1] }
    ],
    "triggers": [
      { "play": "texto.in", "on": "marker:revela_texto", "mode": "linked" },
      { "play": "brilho.in", "on": "end", "mode": "detached" }
    ]
  }
  ```
- **Efeito temporário com `onEnd: "revert"`**:
  Um clip de destaque (ex.: flash de gol) com `"onEnd": "revert"` restaura automaticamente o valor `base` real das propriedades animadas ao terminar.
- **Máscara invertida (`maskMode: "inverse"`)**:
  Recorta e oculta a região coberta pela máscara em vez de revelá-la (útil para vazamentos/recortes dinâmicos sem `gs_texrender` adicional).
- **Composição de ações com `call` e auto-saída**:
  ```json
  "actions": {
    "flash_alerta": [
      { "set": "tema_vermelho" },
      { "call": "show" },
      { "call": "hide", "delay": 6.0 }
    ]
  }
  ```
- **Nitidez em zoom (`rasterScale`)**:
  O motor detecta automaticamente a maior escala nas tracks e `states` (até `4.0`). Se você escalar uma layer dinamicamente via WebSocket ou quiser forçar resolução maior/menor de rasterização, defina `"rasterScale": 2.0` na layer.

---

## 5. Fluxo de iteração e depuração no OBS

1. Adicione uma fonte **NaxTV GC** à cena e selecione a pasta do seu template nas **Propriedades**.
2. Edite `manifest.json` ou `layout.svg` no seu editor de texto/SVG.
3. No painel dock **NaxTV GC**, clique em **Reload** (não é preciso reiniciar o OBS).
   - Se o template for válido, a nova versão entra no ar imediatamente preservando os valores atuais dos controles compatíveis.
   - Se houver erro de validação, **o template anterior continua ativo** e o banner vermelho no topo do dock exibe todos os problemas com **linha, coluna e caminho JSON**:
     ```text
     • NXG-E021 (line 134, col 7) animations.linha1.in.triggers[0]: trigger cycle: linha1.in -> linha1mask.in -> linha1.in
     ```
   - Use o botão **Copy** no banner de erros/avisos para copiar o relatório completo.
4. Para inspecionar geometria, pivôs e desempenho, clique em **Properties** no dock e ative:
   - **Show debug overlay**: desenha na cena:
     - caixas **ciano** para layers `svg`, **verde** para layers `text` e **magenta** para `mask` (cinza translúcido quando oculta);
     - cruzes **amarelas** no pivô (`origin`) de cada layer;
     - rótulos `nome (#svg_id)` sobre cada layer ativa;
     - painel HUD no canto superior esquerdo com **FPS do animator**, **tempo médio/máximo de `video_tick` e `video_render`**, **texturas GPU**, **re-rasterizações/s** e **clips ativos**.
   - **Verbose logging**: registra no log do OBS (`Ajuda → Arquivos de log`, prefixo `[NaxTV][GC][Verbose]`) cada clip iniciado/finalizado, mudança de estado e tempo de re-rasterização por layer.

> [!IMPORTANT]
> Desative **Show debug overlay** antes de ir ao ar — a opção é intencionalmente restrita às Propriedades da fonte para evitar ativação acidental durante a transmissão.

---

## 6. Solução de problemas rápidos

| Sintoma | Onde olhar | Solução típica |
|---|---|---|
| Erro `NXG-E001 (line L, col C)` | Banner do Dock | Vírgula sobrando, aspas não fechadas ou chave duplicada na linha indicada |
| Erro `NXG-E010` | Banner do Dock | `id` no manifest não bate com `id="..."` no SVG (confira se o editor renomeou IDs ao exportar) |
| Borda ou máscara desalinhada | **Show debug overlay** | Verifique `origin`, `scaleX`/`x` e `at`/`ease` entre a barra e a máscara |
| Texto cortado ou encolhendo demais | **Show debug overlay** (caixa verde) | Ajuste o `<rect id="txt_*">` no SVG, `minSize` ou `overflow` (`shrink`/`wrap`/`ellipsis`) |
| Cor de controle não altera SVG | `layout.svg` | Aplique `id` diretamente em `<rect>`/`<path>`/`<circle>` em vez de um `<g>` pai |
| Queda de FPS ao editar texto | **Verbose logging** + HUD | Confira `reraster/s` e `ms` por layer; evite `rasterScale` excessivo em textos grandes |

---

## 7. Checklist de qualidade antes de distribuir

- [ ] Manifest valida sem erros e **sem avisos** (`NXG-W001`–`NXG-W006`, inclusive sem layers não utilizadas ou divergência de `canvas`)
- [ ] `show`/`hide` repetidos e interrupção rápida no meio da entrada não deixam resíduos na tela
- [ ] Textos longos cabem no quadro (`shrink`/`wrap`/`ellipsis`) e `maxLength` não gera `NXG-W003`
- [ ] Controles do painel têm rótulos claros, seções organizadas e `default` coerentes
- [ ] **Show debug overlay** desativado e testado a 60 fps sem re-rasterizações inesperadas em steady state
- [ ] Licença das fontes incluída em `fonts/` e `meta.id`, `meta.version` e `requires` preenchidos
- [ ] Apenas arquivos dentro da pasta do pacote (sem `..` ou caminhos externos)
