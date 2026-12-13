# Guia de Integração WebSocket (vendor `naxgc`)

Este guia mostra como controlar o **NaxGC** remotamente usando o **obs-websocket 5.x** (incluso no OBS Studio 28+) com exemplos prontos para **Bitfocus Companion / Stream Deck**, **Node.js (`obs-websocket-js`)** e **Python (`obsws-python`)**.

Todos os exemplos usam o template padrão [`template/manifest.json`](../../template/manifest.json) (`naxgc.default.lower-third`), que possui:
- Controles: `linha1` (Nome), `linha2` (Cargo), `tema` (`tema_azul` | `tema_vermelho`), `cor_borda` (`#ffd23f`), `aovivo` (`true` | `false`).
- Ações: `show` (entra no ar + inicia `loop_vivo`) e `hide` (sai do ar + para `loop_vivo`).
- Estados: `offair`, `tema_azul`, `tema_vermelho`.

Para a referência completa de payloads, códigos de erro e eventos, veja [`docs/api/websocket-vendor.md`](../api/websocket-vendor.md).

---

## Pré-requisitos no OBS Studio

1. Abra **Ferramentas → Configurações do Servidor WebSocket** no OBS Studio.
2. Marque **Habilitar Servidor WebSocket** (porta padrão `4455`) e configure uma senha forte.
3. Adicione uma fonte **NaxGC** na sua cena (ex.: nome `NaxGC Lower Third`) e aponte para a pasta `template/`.
4. Confira no log do OBS (**Ajuda → Arquivos de Log → Ver Log Atual**) a linha:
   `[NaxGC] obs-websocket vendor 'naxgc' registered (13 requests)`

> [!TIP]
> Se você tiver apenas **uma** fonte NaxGC no OBS, o campo `"source"` é opcional nos requests. Com duas ou mais fontes, informe sempre `"source": "<nome exato da fonte>"`.

---

## 1. Bitfocus Companion / Stream Deck

No Companion, use a conexão oficial **OBS Studio** (módulo `obs-studio` para obs-websocket 5.x) e adicione a ação **`Custom Command`** (ou `Send Custom Request`), selecionando o request **`CallVendorRequest`**:

### Botão "Entrar no ar com texto fixo" (`take`)
- **Request Type:** `CallVendorRequest`
- **Request Data (JSON):**
  ```json
  {
    "vendorName": "naxgc",
    "requestType": "take",
    "requestData": {
      "source": "NaxGC Lower Third",
      "items": [
        { "key": "linha1", "value": "Maria Souza" },
        { "key": "linha2", "value": "Repórter" }
      ],
      "action": "show"
    }
  }
  ```

### Botão "Entrar (usar texto atual do painel)" (`action`)
```json
{
  "vendorName": "naxgc",
  "requestType": "action",
  "requestData": {
    "source": "NaxGC Lower Third",
    "name": "show"
  }
}
```

### Botão "Sair" (`action`)
```json
{
  "vendorName": "naxgc",
  "requestType": "action",
  "requestData": {
    "source": "NaxGC Lower Third",
    "name": "hide"
  }
}
```

### Botão "Tema Plantão (Vermelho)" (`apply_state`)
```json
{
  "vendorName": "naxgc",
  "requestType": "apply_state",
  "requestData": {
    "source": "NaxGC Lower Third",
    "state": "tema_vermelho"
  }
}
```

### Botão "Trocar Template" (`load_template`)
Funciona para qualquer template já configurado em alguma fonte NaxGC da sessão (descubra os IDs com `list_templates`):
```json
{
  "vendorName": "naxgc",
  "requestType": "load_template",
  "requestData": {
    "source": "NaxGC Lower Third",
    "id": "naxgc.default.lower-third"
  }
}
```

---

## 2. Node.js (`obs-websocket-js` v5)

Instalação:
```bash
npm install obs-websocket-js
```

Script completo (`naxgc-demo.mjs`):
```js
import OBSWebSocket from 'obs-websocket-js';

const obs = new OBSWebSocket();

async function naxgcCall(requestType, requestData = {}) {
  const { responseData } = await obs.call('CallVendorRequest', {
    vendorName: 'naxgc',
    requestType,
    requestData,
  });
  if (!responseData.ok) {
    throw new Error(`${responseData.error.code}: ${responseData.error.message}`);
  }
  return responseData;
}

// Escutar eventos do NaxGC em tempo real
obs.on('VendorEvent', ({ vendorName, eventType, eventData }) => {
  if (vendorName !== 'naxgc') return;
  console.log(`[VendorEvent:${eventType}]`, JSON.stringify(eventData));
});

await obs.connect('ws://127.0.0.1:4455', 'SUA_SENHA_AQUI');

// 1. Listar fontes e templates conhecidos na sessão
const { sources } = await naxgcCall('list_sources');
const { templates } = await naxgcCall('list_templates');
console.log('Fontes:', sources);
console.log('Templates permitidos:', templates);

const source = sources[0]?.name;
if (!source) throw new Error('Nenhuma fonte NaxGC encontrada no OBS.');

// 2. Ler snapshot atual
const state = await naxgcCall('get_state', { source });
console.log('Estado inicial:', state);

// 3. Mudar tema e entrar no ar atomicamente com texto novo
await naxgcCall('apply_state', { source, state: 'tema_vermelho' });
await naxgcCall('take', {
  source,
  items: [
    { key: 'linha1', value: 'Maria Souza' },
    { key: 'linha2', value: 'Correspondente Internacional' },
    { key: 'aovivo', value: true },
  ],
  action: 'show',
});

// 4. Atualizar cor da borda após 3 segundos e tirar do ar após 6 segundos
setTimeout(async () => {
  await naxgcCall('set', { source, key: 'cor_borda', value: '#00e5ff' });
}, 3000);

setTimeout(async () => {
  await naxgcCall('action', { source, name: 'hide' });
  await obs.disconnect();
}, 6000);
```

---

## 3. Python (`obsws-python`)

Instalação:
```bash
pip install obsws-python
```

Script completo (`naxgc_demo.py`):
```python
import time
import obsws_python as obs

HOST = "127.0.0.1"
PORT = 4455
PASSWORD = "SUA_SENHA_AQUI"

req = obs.ReqClient(host=HOST, port=PORT, password=PASSWORD)
events = obs.EventClient(host=HOST, port=PORT, password=PASSWORD)


def naxgc_call(request_type: str, request_data: dict | None = None) -> dict:
    res = req.call_vendor_request(
        vendor_name="naxgc",
        request_type=request_type,
        request_data=request_data or {},
    )
    payload = res.response_data
    if not payload.get("ok"):
        err = payload.get("error", {})
        raise RuntimeError(f"{err.get('code')}: {err.get('message')}")
    return payload


def on_vendor_event(data):
    if data.vendor_name == "naxgc":
        print(f"[VendorEvent:{data.event_type}] {data.event_data}")


events.callback.register(on_vendor_event)

try:
    sources = naxgc_call("list_sources")["sources"]
    templates = naxgc_call("list_templates")["templates"]
    print("Fontes:", sources)
    print("Templates:", templates)

    source = sources[0]["name"]

    # Atualiza controles + dispara ação 'show' no mesmo tick
    naxgc_call(
        "take",
        {
            "source": source,
            "items": [
                {"key": "linha1", "value": "João Pedro"},
                {"key": "linha2", "value": "Apresentador"},
            ],
            "action": "show",
        },
    )
    time.sleep(2.0)

    # Alterna estado (sincroniza automaticamente o dropdown 'tema' no Dock Qt)
    naxgc_call("apply_state", {"source": source, "state": "tema_vermelho"})
    time.sleep(2.0)

    # Consulta snapshot atual (activeClips vem como [{"name": "..."}])
    snapshot = naxgc_call("get_state", {"source": source})
    print("Snapshot atual:", snapshot)

    # Sai do ar
    naxgc_call("action", {"source": source, "name": "hide"})
    time.sleep(1.5)
finally:
    events.disconnect()
    req.disconnect()
```
