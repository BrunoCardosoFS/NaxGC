# Glossário — NaxTV

## Plataforma NaxTV

| Termo | Significado |
|---|---|
| **NaxTV** | Suíte modular nativa em C++17 para OBS Studio entregue em um único plugin (`naxtv`). |
| **Módulo** | Unidade funcional independente dentro do NaxTV (ex.: `gc`, `layout`) que implementa `IModule` e reside em `src/modules/<id>/`. |
| **`IModule`** | Interface C++ que define o ciclo de vida de um módulo (`register_sources`, `register_ui`, `register_ws`, `unregister_*`, `shutdown`). |
| **`ModuleRegistry`** | Registro central da plataforma que carrega e descarrega módulos habilitados em ordem determinística. |
| **Vendor `naxtv`** | Namespace único no `obs-websocket` 5.x para requests (`system.*`, `gc.*`, `layout.*`) e eventos (`gc.*`, `layout.*`). |
| **`WsRouter`** | Roteador JSON puro (testável sem OBS) que atende `system.*` e delega `<modulo>.*`. |
| **`VendorHost`** | Dono do registro `obs_websocket_vendor` e do `SharedEventRelay` assíncrono compartilhado por todos os módulos. |
| **`video_tick` / `video_render`** | Callbacks da fonte no OBS: atualização lógica por quadro e desenho na thread gráfica. |
| **Texrender (`gs_texrender_t`)** | Alvo de renderização na GPU reutilizado via `TexrenderPool` para evitar alocações por quadro. |
| **ADR** | *Architecture Decision Record*: registro curto de uma decisão arquitetural e seu contexto. |

## Módulo GC (`naxtv::gc`)

| Termo | Significado |
|---|---|
| **GC** | Gerador de caracteres: gráficos sobrepostos ao vídeo (lower thirds, tags, créditos). |
| **Lower third** | GC no terço inferior da tela (nome/cargo do entrevistado). |
| **Template** | Pasta com `manifest.json`, `layout.svg` e fontes que descreve um GC completo. |
| **Manifest** | Arquivo `manifest.json` do template GC: layers, painel, estados, animações e ações. |
| **Layer** | Unidade desenhável/animável ligada a um elemento do SVG (`svg`), quadro de texto (`text`) ou imagem (`image`). |
| **Máscara** | Layer com `role: "mask"`; define a região visível de outra layer via alfa. Não é desenhada diretamente. |
| **Bind** | Ligação de um controle do painel a uma ou mais propriedades (`layers.<nome>.<prop>`). |
| **Clip / Track / Trigger** | Primitivas declarativas de animação (`from/to` ou `keys`, easings, gatilhos `linked`/`detached`). |
| **Action / State** | Sequência de passos disparáveis (`show`/`hide`) e snapshots nomeados de propriedades (`offair`, temas). |
| **Engine** | Núcleo por instância do GC: cena + animator + fila de comandos (`CommandQueue`). |
| **Z-order (GC)** | Ordem de empilhamento; no GC vem da ordem dos elementos no `layout.svg`. |

## Módulo Layout (`naxtv::layout`)

| Termo | Significado |
|---|---|
| **Layout** | Composição visual multi-fontes (ex.: `2-up`, `3-up`, `4-up`, `pip`). |
| **Preset** | Definição de posições/estilos dos slots (embutida de fábrica ou carregada de JSON). |
| **Slot** | Região retangular normalizada (`0..1`) de um layout que referencia uma fonte do OBS. |
| **Aspect Fit (`cover`/`contain`)** | Estratégia de encaixe de uma fonte com proporção diferente da do slot. |
| **SDF (Signed Distance Field)** | Técnica de shader GPU usada para desenhar cantos arredondados e bordas nítidas em qualquer resolução. |
