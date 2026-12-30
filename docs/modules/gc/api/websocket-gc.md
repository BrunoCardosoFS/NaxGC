# API WebSocket — Módulo GC (`gc.*`)

O módulo **GC** expõe suas rotas e eventos através do vendor único **`naxtv`** do `obs-websocket` 5.x (ver [`../../../architecture/websocket-router.md`](../../../architecture/websocket-router.md)). Tudo converge para a [API do Engine](engine-api.md).

Exemplos prontos para Companion, Node.js e Python estão em [`../../../guides/websocket-integration.md`](../../../guides/websocket-integration.md).

## Convenções

- Prefixo obrigatório: **`gc.`** (requests e eventos).
- `source`: nome da fonte `naxtv_gc_source` alvo. **Opcional** se houver apenas uma instância ativa; obrigatório (erro `NXG-R010`) se houver zero ou várias.
- Resposta: `{ "ok": true, ... }` ou `{ "ok": false, "error": { "code": "NXG-R001", "message": "..." } }`.
- **Arrays como `array<object>`**: compatibilidade com `obs_data_array_t` do `libobs`.
- Requests de mutação são assíncronas quanto ao efeito visual (`ok: true` = validado e enfileirado para o próximo `video_tick`).
- Eventos são serializados fora de `video_tick` via `VendorHost::emit_event_deferred(...)`.

## Requests (`vendorName: "naxtv"`)

| Request | Payload | Descrição |
|---|---|---|
| `gc.get_state` | `{ source? }` | Retorna snapshot imutável (`loaded`, `template`, `controls`, `activeClips`) |
| `gc.set` | `{ source?, key \| path, value }` | Define um controle ou propriedade |
| `gc.set_many` | `{ source?, items: [{ key \| path, value }] }` | Aplica múltiplos valores atomicamente |
| `gc.take` | `{ source?, items?, action }` | Valida/aplica `items` e executa `action` no mesmo tick |
| `gc.action` | `{ source?, name }` | Executa uma ação do manifest |
| `gc.play` | `{ source?, clip }` | Inicia um clip pelo nome |
| `gc.stop` | `{ source?, clip }` | Interrompe um clip pelo nome |
| `gc.apply_state` | `{ source?, state }` | Aplica um estado nomeado do manifest |
| `gc.load_template` | `{ source?, id \| path }` | Carrega template da allowlist da sessão (`NXG-R020` fora da allowlist) |
| `gc.reload_template` | `{ source? }` | Recarrega template ativo preservando controles compatíveis |
| `gc.reset_controls` | `{ source? }` | Restaura controles aos valores padrão do manifest |
| `gc.list_sources` | `{}` | Lista fontes `naxtv_gc_source` ativas (sem caminhos absolutos) |
| `gc.list_templates` | `{}` | Lista templates permitidos na sessão (sem caminhos absolutos) |

## Eventos (`VendorEvent`, `vendorName: "naxtv"`)

| `eventType` | `eventData` |
|---|---|
| `gc.state_changed` | `{ source, key?, path?, value, origin }` |
| `gc.clip_started` | `{ source, clip, parent? }` |
| `gc.clip_finished` | `{ source, clip, reason }` (`"end"` \| `"stopped"`) |
| `gc.template_loaded` | `{ source, id, name, warnings: [{ code, path, message, line?, column? }] }` |
| `gc.template_error` | `{ source, errors: [{ code, path, message, line?, column? }] }` |

## Erros (`NXG-*`)

| Código | Significado |
|---|---|
| `NXG-R001` | Chave/caminho inexistente ou especificação ambígua (`key` vs `path`) |
| `NXG-R002` | Valor ou payload incompatível |
| `NXG-R003` | Ação/clip/state inexistente |
| `NXG-R004` | Nenhum template carregado |
| `NXG-R005` | Fila de comandos cheia |
| `NXG-R010` | `source` ausente, inexistente ou ambígua |
| `NXG-R020` | Template não permitido pela allowlist da sessão |
| `NXG-R999` | Erro interno inesperado no adaptador |
