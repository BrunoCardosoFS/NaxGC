# Guia de Integração WebSocket (vendor `naxtv`)

Este guia mostra como controlar o **NaxTV** remotamente usando o **obs-websocket 5.x** (incluso no OBS Studio 28+) através do vendor único **`naxtv`**, com exemplos para **Bitfocus Companion / Stream Deck**, **Node.js (`obs-websocket-js`)** e **Python (`obsws-python`)**.

- Roteador e rotas `system.*`: [`../architecture/websocket-router.md`](../architecture/websocket-router.md)
- Referência completa do módulo GC (`gc.*`): [`../modules/gc/api/websocket-gc.md`](../modules/gc/api/websocket-gc.md)
- Contrato planejado do módulo Layout (`layout.*`): [`../modules/layout/websocket-layout.md`](../modules/layout/websocket-layout.md)

---

## Pré-requisitos no OBS Studio

1. Abra **Ferramentas → Configurações do Servidor WebSocket** no OBS Studio.
2. Habilite o servidor (porta padrão `4455`) e configure uma senha forte.
3. Adicione uma fonte **NaxTV GC** e aponte para [`templates/gc/default/`](../../templates/gc/default/).
4. Confira no log do OBS:
   `[NaxTV] obs-websocket vendor 'naxtv' registered (15 requests)` *(2 rotas `system.*` + 13 rotas `gc.*`)*.

> Se houver apenas **uma** fonte NaxTV GC ativa, `"source"` é opcional nas chamadas `gc.*`. Com duas ou mais, informe sempre `"source": "<nome exato da fonte>"`.

---

## 1. Bitfocus Companion / Stream Deck

Use a ação **`Custom Command`** / **`CallVendorRequest`** com `vendorName: "naxtv"`:

### Descobrir módulos ativos (`system.list_modules`)
```json
{
  "vendorName": "naxtv",
  "requestType": "system.list_modules",
  "requestData": {}
}
```

### Entrar no ar com texto fixo (`gc.take`)
```json
{
  "vendorName": "naxtv",
  "requestType": "gc.take",
  "requestData": {
    "source": "NaxTV GC Lower Third",
    "items": [
      { "key": "linha1", "value": "Maria Souza" },
      { "key": "linha2", "value": "Repórter" }
    ],
    "action": "show"
  }
}
```

### Sair do ar (`gc.action`)
```json
{
  "vendorName": "naxtv",
  "requestType": "gc.action",
  "requestData": {
    "source": "NaxTV GC Lower Third",
    "name": "hide"
  }
}
```

---

## 2. Node.js (`obs-websocket-js` v5)

```js
import OBSWebSocket from 'obs-websocket-js';

const obs = new OBSWebSocket();

async function naxtvCall(requestType, requestData = {}) {
  const { responseData } = await obs.call('CallVendorRequest', {
    vendorName: 'naxtv',
    requestType,
    requestData,
  });
  if (!responseData.ok) {
    throw new Error(`${responseData.error.code}: ${responseData.error.message}`);
  }
  return responseData;
}

obs.on('VendorEvent', ({ vendorName, eventType, eventData }) => {
  if (vendorName !== 'naxtv') return;
  console.log(`[VendorEvent:${eventType}]`, JSON.stringify(eventData));
});

await obs.connect('ws://127.0.0.1:4455', 'SUA_SENHA_AQUI');

const info = await naxtvCall('system.get_info');
console.log('NaxTV:', info);

const { sources } = await naxtvCall('gc.list_sources');
const source = sources[0]?.name;
if (!source) throw new Error('Nenhuma fonte NaxTV GC encontrada.');

await naxtvCall('gc.take', {
  source,
  items: [
    { key: 'linha1', value: 'Maria Souza' },
    { key: 'linha2', value: 'Correspondente' },
  ],
  action: 'show',
});

setTimeout(async () => {
  await naxtvCall('gc.action', { source, name: 'hide' });
  await obs.disconnect();
}, 5000);
```

---

## 3. Python (`obsws-python`)

```python
import time
import obsws_python as obs

req = obs.ReqClient(host="127.0.0.1", port=4455, password="SUA_SENHA_AQUI")
events = obs.EventClient(host="127.0.0.1", port=4455, password="SUA_SENHA_AQUI")


def naxtv_call(request_type: str, request_data: dict | None = None) -> dict:
    res = req.call_vendor_request(
        vendor_name="naxtv",
        request_type=request_type,
        request_data=request_data or {},
    )
    payload = res.response_data
    if not payload.get("ok"):
        err = payload.get("error", {})
        raise RuntimeError(f"{err.get('code')}: {err.get('message')}")
    return payload


def on_vendor_event(data):
    if data.vendor_name == "naxtv":
        print(f"[VendorEvent:{data.event_type}] {data.event_data}")


events.callback.register(on_vendor_event)

try:
    modules = naxtv_call("system.list_modules")["modules"]
    print("Módulos ativos:", [m["id"] for m in modules])

    sources = naxtv_call("gc.list_sources")["sources"]
    source = sources[0]["name"]

    naxtv_call(
        "gc.take",
        {
            "source": source,
            "items": [
                {"key": "linha1", "value": "João Pedro"},
                {"key": "linha2", "value": "Apresentador"},
            ],
            "action": "show",
        },
    )
    time.sleep(2.5)
    naxtv_call("gc.action", {"source": source, "name": "hide"})
finally:
    events.disconnect()
    req.disconnect()
```
