# 0008 — Ações declarativas condicionais em vez de linguagem de script
- Status: Aceita
- Data: 2026-11-15

## Contexto
As `actions` atuais são sequências lineares (`play`, `stop`, `set`, `call`, `delay`) que não consultam o estado atual da cena ou dos clips em execução. Em fluxos reais de GC — como atualizar o texto de uma linha que já está no ar — é necessário decidir se a layer deve apenas entrar ou primeiro executar sua animação de saída, trocar o conteúdo e então entrar novamente.

## Decisão
Não introduzir linguagem de script própria nem VM embutida. Em vez disso, evoluir o `manifest.json` de forma **declarativa**, estendendo `actions` dentro do `core` com primitivas limitadas e determinísticas:
1. **Guardas condicionais (`if` / `else`)** avaliadas sobre propriedades da cena, estado de clips (ex.: em reprodução) ou variáveis/estados lógicos do template.
2. **Encadeamento por término de clip (`after`)** nos passos de ação, evitando `delay` fixo acoplado à duração do clip.
3. **Aplicação adiada de valores de controles** (modo *buffered* / `commit` em ação), permitindo que uma ação feche a layer, aplique o novo valor pendente e a abra novamente.

Como toda a lógica permanece no `core`, botões do painel Qt, hotkeys e `obs-websocket` acionam a mesma `action` com comportamento idêntico.

## Consequências
- (+) Preserva o contrato declarativo (ADR 0002), validação estática por JSON Schema e segurança/determinismo no `video_tick` (sem loops arbitrários).
- (+) Painel, hotkeys e WebSocket compartilham exatamente a mesma coreografia condicional.
- (−) Lógica arbitrária complexa (ex.: regras completas de placar esportivo) continua fora do manifest, devendo ser feita externamente via `obs-websocket`.
- (−) Exige definição cuidadosa da sintaxe final no `manifest.json` e no `schemas/manifest.schema.json` quando implementada.

## Alternativas consideradas
- **Linguagem de script própria (`NaxScript`):** alto custo de implementação, manutenção e superfície de bugs/segurança.
- **Script embutido (Lua/JS):** já descartado pela ADR 0002; excessivo para fluxos de entrada/saída condicional.
- **Delegar toda lógica condicional a clientes externos (WebSocket/Companion):** não resolve o uso direto pelo painel Qt do OBS.
