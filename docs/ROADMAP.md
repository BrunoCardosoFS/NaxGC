# Roadmap de Desenvolvimento - NaxGC

> **Fase Atual do Projeto: `dev` (pré-`0.1.0`)** — Marcos **M0 a M6 concluídos**. Ordem pensada para validar o maior risco primeiro (fluidez a 60 fps) e só depois construir o restante em cima. A partir da versão `0.1.0` o projeto entra em **Alpha (`0.x.x`)**, seguindo depois para **Beta**, **Release Candidates (`1.0.0-rc-x`)** e a primeira versão estável **`1.0.0`**.

Abaixo estão listados os marcos de desenvolvimento do **NaxGC**, o ciclo de versões, o detalhamento com critérios de aceite de cada marco, o checklist para a `v0.1.0` e o backlog pós-`0.1.0`.

**Legenda de Status:**
- ✅ Finalizado
- 🟡 Fazendo
- 🔴 Não iniciado

---

## 📊 Marcos de Desenvolvimento

| # | Marco | Status |
| :---: | :--- | :---: |
| **M0** | **Fundação:** repositório a partir do `obs-plugintemplate`, Qt6 e frontend API no CMake, `obs-websocket-api.h`, CI compilando e versão mínima do OBS definida (OBS 30.0+). | ✅ |
| **M1** | **Fonte nativa e prova de fluidez:** `obs_source_info` (`naxgc_source`) com `video_tick`/`video_render`, retângulo animado via `gs_matrix_*` guiado por `seconds`, propriedades da fonte e comportamento ao ocultar. | ✅ |
| **M2** | **Manifest (carregamento e validação):** parser `nlohmann/json` no `core`, validação semântica (`validation.md`), JSON Schema (`schemas/manifest.schema.json`), carregamento seguro e testes com `template/`. | ✅ |
| **M3** | **Rasterização e cena:** hierarquia de layers e propriedades tipadas, rasterização SVG via `lunasvg` com cache e escala híbrida, layers `text` via Qt (`shrink`/`clip`/`ellipsis`/`wrap`), z-order e re-rasterização sob demanda. | ✅ |
| **M4** | **Animator:** clips, tracks `from/to` e `keys`, easings (incl. `cubic-bezier`), triggers (`at`, `on: end`, `on: marker:*`), modos `linked`/`detached`, tempo residual, interrupção, `states`, `actions` e golden tests. | ✅ |
| **M5** | **Máscaras:** `gs_texrender` para layer mascarada e máscara, shader `.effect` de composição (`alpha` e `inverse`) e pool de `texrender` sem alocação por quadro. | ✅ |
| **M6** | **Painel de controle (dock Qt):** seletor de instância, factory de controles (`text`, `number`, `toggle`, `color`, `dropdown`, `button`, `label`), seções colapsáveis, persistência por template e hotkeys do OBS. | ✅ |
| **M7** | **Controle via obs-websocket:** registro do vendor `naxgc`, requests (`get_state`, `set`, `set_many`, `action`, `play`, `stop`, `load_template`), eventos, sincronismo com o painel e exemplos. | 🔴 |
| **M8** | **Experiência de autoria:** hot reload (`QFileSystemWatcher`) preservando valores, overlay de debug, mensagens de erro com linha/caminho do JSON, guia de autoria completo e segundo template. | 🔴 |
| **M9** | **Release 0.1:** empacotamento por plataforma, licença GPL v2, revisão de segurança do carregamento de templates, changelog e documentação de instalação. | 🔴 |

---

## 🔄 Ciclo de Versões e Estados do Projeto

- **`dev` (atual):** desenvolvimento inicial pré-`0.1.0` (M0 a M6 concluídos).
- **`0.1.0` e série `0.x.x` (`alpha`):** a partir do lançamento da `0.1.0`, o projeto passa a **Alpha** com entregas incrementais `0.x.x`.
- **Transição para `beta`:** quando o conjunto de funcionalidades principais estiver completo e em estabilização.
- **Release Candidates (`1.0.0-rc-x`):** versões candidatas após a fase Beta para validação final.
- **Primeira versão estável (`1.0.0`):** lançamento estável após o ciclo de RCs.

---

## 📋 Detalhamento dos Marcos e Critérios de Aceite

Cada marco só é marcado como finalizado (✅) quando todos os seus itens e seu critério de **Aceite** são atendidos.

### ✅ M0 — Fundação
- [x] Repositório criado a partir do `obs-plugintemplate` (nome, UUID e metadados no `buildspec.json`)
- [x] Qt e frontend API habilitados no CMake
- [x] `obs-websocket-api.h` incorporado ao projeto
- [x] CI compilando
- [x] Definir versão mínima do OBS suportada (OBS 30.0+, somente Qt6)

**Aceite:** plugin "vazio" compila e aparece na lista de módulos do OBS.

### ✅ M1 — Fonte nativa e prova de fluidez
- [x] `obs_source_info` registrada (`naxgc_source`), com `video_tick`/`video_render`
- [x] Retângulo animado desenhado com matrizes (`gs_matrix_*`) guiado por `seconds`
- [x] Propriedades da fonte: pasta do template, largura/altura e opção para resetar animação ao reexibir (desativada por padrão)
- [x] Decidir e documentar comportamento de tick quando a fonte está oculta (`show`/`hide`)

**Aceite:** animação a 60 fps por 10 min sem *missed/skipped/lagged frames* atribuíveis ao plugin (Estatísticas do OBS).

### ✅ M2 — Manifest: carregamento e validação
- [x] Parser (`nlohmann/json`) com modelo tipado no `core`
- [x] Validação semântica com códigos de erro (ver [`manifest/validation.md`](manifest/validation.md))
- [x] JSON Schema publicado em `schemas/manifest.schema.json`
- [x] Carregamento seguro do pacote (caminhos, limites de tamanho)
- [x] Testes com fixtures válidas/inválidas; `template/` valida sem avisos

**Aceite:** manifest inválido nunca derruba o OBS; erro legível no log e na UI.

### ✅ M3 — Rasterização e cena
- [x] Cena com layers, hierarquia (pai/filho) e propriedades tipadas
- [x] Rasterização de layers `svg` por `id` com `lunasvg` (bbox justo, cache e escala híbrida: detecção automática da escala máxima nos clips + override manual via `rasterScale`)
- [x] Layers `text` rasterizadas com Qt (fonte do pacote, overflow `shrink`/`clip`/`ellipsis`/`wrap`)
- [x] Desenho em z-order do SVG com opacidade e matrizes herdadas
- [x] Re-rasterização só quando conteúdo muda (texto, cor)

**Aceite:** `template/` renderiza estático e fiel ao `layout.svg` em 1080p.

### ✅ M4 — Animator
- [x] Clips, tracks `from/to` e `keys`, easings (incl. `cubic-bezier`)
- [x] Triggers (`at`, `on: end`, `on: marker:*`), modos `linked`/`detached`
- [x] Tempo residual ao disparar filhos no mesmo quadro
- [x] Interrupção (`from` omitido = valor atual), `onEnd: hold|revert`
- [x] Estados nomeados (`states`) e `initialState`
- [x] Ações (`actions`) com `play`, `stop`, `set`, `delay`
- [x] Testes de golden values (avaliação de animação por quadro, sem OBS)

**Aceite:** `main.in`/`main.out` do template reproduzem a coreografia esperada; testes do `core` passando.

### ✅ M5 — Máscaras
- [x] `gs_texrender` para layer mascarada e para a máscara
- [x] Effect (`.effect`) de composição (`alpha` e `inverse`)
- [x] Pool de `texrender` para evitar alocação por quadro

**Aceite:** texto do template é revelado pela máscara; sem custo perceptível em frame time.

### ✅ M6 — Painel de controle (dock Qt)
- [x] Dock com seletor de instância (fontes NaxGC alvo)
- [x] Factory de controles: `text`, `number`, `toggle`, `color`, `dropdown`, `button`, `label`
- [x] Seções (colapsáveis) e reconstrução ao trocar/recarregar template
- [x] Persistência dos valores por template nas settings da fonte
- [x] Hotkeys do OBS registradas para botões com `hotkey`

**Aceite:** painel do `template/` aparece e controla a cena; zero código específico do template no C++.

### 🔴 M7 — Controle via obs-websocket
- [ ] Registro do vendor `naxgc` após `OBS_FRONTEND_EVENT_FINISHED_LOADING`
- [ ] Requests: `get_state`, `set`, `set_many`, `action`, `play`, `stop`, `load_template`
- [ ] Eventos: `state_changed`, `clip_started`, `clip_finished`, `template_loaded`, `error`
- [ ] Painel reflete mudanças vindas do WebSocket
- [ ] Documentação de exemplos (Companion, script, `obs-websocket-js`)

**Aceite:** mesmo resultado ao acionar pelo painel ou pelo WebSocket, incluindo atualização do painel.

### 🔴 M8 — Experiência de autoria
- [ ] Hot reload (`QFileSystemWatcher`) preservando valores dos controles
- [ ] Overlay de debug (bounding boxes, ids, fps do animator)
- [ ] Mensagens de erro com linha/caminho do JSON
- [ ] Guia de autoria completo e segundo template de exemplo

**Aceite:** editar o JSON/SVG e ver o resultado no OBS em menos de 1 s, sem reiniciar.

### 🔴 M9 — Release 0.1
- [ ] Empacotamento (zip/instalador por plataforma)
- [x] Licença definida (GPL v2)
- [ ] Revisão de segurança do carregamento de templates
- [ ] Changelog e documentação de instalação

**Aceite:** instalação limpa em máquina sem ambiente de desenvolvimento.

---

## 🧪 Checklist Geral - Primeiro Alpha (`v0.1.0`)

O objetivo da **`v0.1.0`** é entregar o fluxo completo de operação e autoria do NaxGC sem código específico de template no C++:

- [x] Dock Qt gerado dinamicamente a partir do `manifest.json` (M6).
- [ ] Vendor `naxgc` no `obs-websocket` sincronizado com o painel (M7).
- [ ] Hot reload funcional com preservação de valores e mensagens de erro claras (M8).
- [ ] Revisão de segurança, empacotamento por plataforma e guia de instalação (M9).

---

## 🚀 Backlog (Pós `0.1.0`)

- Ações declarativas condicionais ([ADR 0008](decisions/0008-acoes-declarativas-condicionais-sem-script.md)): `if`/`else` sobre estado da cena/clips/flags, encadeamento `after` (aguardar término de clip) e aplicação adiada/`commit` de controles (`onChange` / modo *buffered*) — definir sintaxe final no manifest e no schema quando este item for iniciado
- Condições reativas: `visibleWhen`, `drive` (ex.: borda ligada à velocidade da layer) — definir sintaxe final no manifest quando este item for iniciado
- Tipo `list` (placares, crawler/ticker, múltiplas linhas repetidas)
- Layers de imagem raster e vídeo
- Texto com rich text (negrito/cor parcial)
- Múltiplos templates por fonte e troca animada de template
- Expressões simples em `bind` (ex.: concatenar campos)
- Rasterização de texto em thread separada com gating por quadro
- Importador de animações (Lottie/SVG SMIL → clips)
- Biblioteca de templates e validação via CLI
