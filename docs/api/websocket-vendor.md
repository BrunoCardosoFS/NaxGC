# API WebSocket (vendor `naxgc`)

O NaxGC usa a **vendor API** do obs-websocket 5.x: requests chegam via `CallVendorRequest` com `vendorName: "naxgc"`, e eventos saem como `VendorEvent`. Tudo converge para a [API do Engine](engine-api.md).

Exemplos prontos para Bitfocus Companion, Node.js (`obs-websocket-js`) e Python (`obsws-python`) estão em [Guia de integração WebSocket](../guides/websocket-integration.md).

## Registro

- Header `obs-websocket-api.h` (copiado para `third_party/obs-websocket/`).
- `obs_websocket_register_vendor("naxgc")` é chamado **após** `OBS_FRONTEND_EVENT_FINISHED_LOADING` (o obs-websocket só fica disponível após o carregamento dos módulos).
- Requests registrados com `obs_websocket_vendor_register_request`; eventos emitidos fora da thread gráfica via fila assíncrona dedicada com `obs_websocket_vendor_emit_event`.
- Callbacks rodam na thread do WebSocket → nunca tocam a `Scene` diretamente, apenas enfileiram comandos no `Engine` (ver [threading-model](../architecture/threading-model.md)).

## Convenções

- `source`: nome da fonte NaxGC alvo. **Opcional** se houver apenas uma instância ativa; obrigatório (erro `NXG-R010`) se houver zero ou várias instâncias.
- Nomes de requests em `snake_case`.
- Resposta (`responseData`): `{ "ok": true, ... }` ou `{ "ok": false, "error": { "code": "NXG-R001", "message": "..." } }`.
- **Arrays como `array<object>`**: por limitação do `obs_data_t` do `libobs` (`obs_data_add_json_array`), todos os arrays em respostas e eventos são arrays de objetos (ex.: `activeClips: [{ "name": "loop_vivo" }]`, `warnings: [{ "code", "path", "message" }]`).
- Requests de mutação são **assíncronas quanto ao efeito**: `ok: true` significa "validado, aceito e enfileirado"; o resultado visual acontece no próximo `video_tick` e é notificado por eventos.

## Exemplo de chamada (obs-websocket 5.x)

```json
{
  "op": 6,
  "d": {
    "requestType": "CallVendorRequest",
    "requestId": "abc-1",
    "requestData": {
      "vendorName": "naxgc",
      "requestType": "set",
      "requestData": { "source": "NaxGC Lower Third", "key": "linha1", "value": "Maria Souza" }
    }
  }
}
```

## Requests

### `get_state`
Retorna o snapshot imutável mais recente da fonte.
```json
{ "source": "NaxGC Lower Third" }
→ {
  "ok": true,
  "source": "NaxGC Lower Third",
  "loaded": true,
  "template": { "id": "naxgc.default.lower-third", "name": "Lower Third Jornal", "version": "0.1.0" },
  "controls": { "linha1": "Maria", "aovivo": true, "tema": "tema_azul", "cor_borda": "#ffd23f" },
  "activeClips": [{ "name": "loop_vivo" }]
}
```
Se nenhum template estiver carregado na fonte: `loaded: false`, `controls: {}`, `activeClips: []` (sem o campo `template`).

### `set`
Define o valor de **um controle** (`key`) ou de **uma propriedade** (`path`). Quando `path` está ligado ao `bind` de um controle do painel, o controle correspondente é atualizado no painel e no snapshot.
```json
{ "source": "…", "key": "linha1", "value": "Maria Souza" }
{ "source": "…", "path": "layers.linha1texto.text", "value": "Maria Souza" }
{ "source": "…", "path": "layers.linha1.fill", "value": "#b00020" }
```

### `set_many`
Aplica vários valores (`key` ou `path`) atomicamente no mesmo tick. Se qualquer item for inválido, nada é aplicado.
```json
{
  "source": "…",
  "items": [
    { "key": "linha1", "value": "Maria" },
    { "key": "linha2", "value": "Repórter" },
    { "path": "layers.tag_aovivo.visible", "value": true }
  ]
}
```

### `take`
Atalho atômico para entrada no ar: valida e aplica todos os `items` (opcionais) e executa uma `action` **no mesmo tick**, garantindo que o primeiro quadro da animação já use os valores novos.
```json
{
  "source": "…",
  "items": [
    { "key": "linha1", "value": "Maria" },
    { "key": "linha2", "value": "Repórter" }
  ],
  "action": "show"
}
```

### `action`
Executa uma ação do manifest.
```json
{ "source": "…", "name": "show" }
```

### `play` / `stop`
Inicia ou interrompe um clip pelo nome.
```json
{ "source": "…", "clip": "loop_vivo" }
```

### `apply_state`
Aplica um estado nomeado do manifest (sincronizando dropdowns com `apply` correspondente e controles ligados).
```json
{ "source": "…", "state": "tema_vermelho" }
```

### `load_template`
Carrega em uma fonte um template previamente conhecido na sessão (allowlist formada pelas pastas configuradas nas fontes NaxGC do OBS). Aceita `id` **ou** `path` (exatamente um dos dois):
```json
{ "source": "…", "id": "naxgc.default.lower-third" }
{ "source": "…", "path": "C:/NaxGC/templates/jornal" }
```
Resposta imediata `ok: true`; o resultado assíncrono chega via `template_loaded` ou `template_error`. Templates fora da allowlist da sessão são recusados com `NXG-R020` (sem vazar caminhos do sistema na mensagem).

### `reload_template`
Recarrega do disco o template ativo da fonte, preservando os valores atuais dos controles compatíveis (equivalente ao botão **Reload** do painel).
```json
{ "source": "…" }
```

### `reset_controls`
Restaura todos os controles do painel da fonte para os valores padrão do manifest (equivalente ao botão **Reset** do painel).
```json
{ "source": "…" }
```

### `list_templates`
Lista os templates conhecidos na sessão atual a partir das fontes configuradas no OBS (sem expor caminhos absolutos do sistema):
```json
{}
→ {
  "ok": true,
  "templates": [
    { "id": "naxgc.default.lower-third", "name": "Lower Third Jornal", "version": "0.1.0" }
  ]
}
```

### `list_sources`
Lista as fontes NaxGC ativas no OBS:
```json
{}
→ {
  "ok": true,
  "sources": [
    {
      "name": "NaxGC Lower Third",
      "loaded": true,
      "template": { "id": "naxgc.default.lower-third", "name": "Lower Third Jornal", "version": "0.1.0" }
    }
  ]
}
```

## Eventos (`VendorEvent`, `vendorName: "naxgc"`)

| `eventType` | `eventData` |
|---|---|
| `state_changed` | `{ source, key?, path?, value, origin }` |
| `clip_started` | `{ source, clip, parent? }` |
| `clip_finished` | `{ source, clip, reason }` (`"end"` \| `"stopped"`) |
| `template_loaded` | `{ source, id, name, warnings: [{ code, path, message, line?, column? }] }` |
| `template_error` | `{ source, errors: [{ code, path, message, line?, column? }] }` |

Eventos são entregues após o tick por fila assíncrona dedicada; não há garantia de entrega quadro a quadro (use para sincronismo de UI/estado, não para sincronia de animação).

## Erros

| Código | Significado |
|---|---|
| `NXG-R001` | Chave/caminho inexistente ou especificação ambígua (`key` vs `path`) |
| `NXG-R002` | Valor ou payload incompatível |
| `NXG-R003` | Ação/clip/state/request inexistente |
| `NXG-R004` | Nenhum template carregado |
| `NXG-R005` | Fila de comandos cheia |
| `NXG-R010` | `source` ausente, inexistente ou ambígua |
| `NXG-R020` | Template não permitido pela allowlist da sessão |
| `NXG-R999` | Erro interno inesperado no adaptador |

## Segurança

- Autenticação, TLS/rede e porta são gerenciados pelo próprio `obs-websocket` (senha configurada pelo usuário). O plugin não abre portas próprias.
- `load_template` só aceita templates já configurados pelo operador nas fontes NaxGC da sessão (`NXG-R020` caso contrário).
- Nenhuma resposta ou evento expõe caminhos absolutos do sistema de arquivos do usuário.
