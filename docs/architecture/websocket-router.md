# Roteador WebSocket unificado (vendor `naxtv`)

O NaxTV registra **um único vendor** no `obs-websocket` 5.x: **`naxtv`**. Todos os módulos compartilham esse canal usando prefixos por módulo (`<modulo>.<acao>`).

## Componentes

| Classe | Arquivo | Papel |
|---|---|---|
| `WsRouter` | `src/platform/ws/ws_router.{hpp,cpp}` | Roteador JSON puro (testável sem OBS). Atende `system.*` e delega `<modulo>.*`. |
| `VendorHost` | `src/platform/ws/vendor_host.{hpp,cpp}` | Dono de `obs_websocket_vendor`, mapa estável de `RequestBinding` e `SharedEventRelay` único. |
| `obs_data_json` | `src/platform/ws/obs_data_json.{hpp,cpp}` | Conversão segura `obs_data_t*` ↔ `nlohmann::json`. |

## Ciclo de vida

1. `VendorHost::start_listening()` assina `OBS_FRONTEND_EVENT_FINISHED_LOADING` e `OBS_FRONTEND_EVENT_EXIT`.
2. Ao receber `FINISHED_LOADING`, chama `obs_websocket_register_vendor("naxtv")`, registra `system.get_info` e `system.list_modules`, e invoca `ModuleRegistry::register_ws_all(*this)`.
3. Cada módulo chama `vendor_host.register_request("<id>.<acao>", handler)` durante `register_ws`.
4. Ao encerrar, `unregister_ws_all` remove as rotas dos módulos em ordem inversa, desregistra `system.*` e finaliza a thread do relay.

## Rotas built-in da plataforma (`system.*`)

### `system.get_info`
Retorna versão do NaxTV, nome do vendor e módulos ativos:
```json
{
  "ok": true,
  "name": "NaxTV",
  "vendor": "naxtv",
  "version": "0.1.0",
  "modules": [
    {
      "id": "gc",
      "displayName": "NaxTV GC",
      "version": "0.1.0",
      "description": "Declarative SVG/JSON character generator"
    }
  ]
}
```

### `system.list_modules`
Retorna módulos ativos e as rotas registradas por cada um:
```json
{
  "ok": true,
  "modules": [
    {
      "id": "gc",
      "displayName": "NaxTV GC",
      "version": "0.1.0",
      "description": "Declarative SVG/JSON character generator",
      "requests": [
        { "name": "gc.action" },
        { "name": "gc.apply_state" },
        { "name": "gc.get_state" }
      ]
    }
  ]
}
```

> **Atenção (`obs_data_array_t`):** por limitação do `libobs`, **todos os arrays** em respostas e eventos devem ser **`array<object>`** (nunca arrays de strings ou primitivos). Por isso `requests` usa `[{ "name": "..." }]`.

## Prefixos por módulo

| Prefixo | Módulo | Contrato |
|---|---|---|
| `system.*` | Plataforma NaxTV | Este documento |
| `gc.*` | Módulo GC | [`../modules/gc/api/websocket-gc.md`](../modules/gc/api/websocket-gc.md) |
| `layout.*` | Módulo Layout *(futuro)* | [`../modules/layout/websocket-layout.md`](../modules/layout/websocket-layout.md) |

## Códigos de erro da plataforma (`NXT-*`)

| Código | Significado |
|---|---|
| `NXT-W001` | Request desconhecido / rota não registrada |
| `NXT-W002` | Erro interno inesperado no roteador ou adaptador |

Erros específicos de domínio usam o prefixo de cada módulo (`NXG-*` no GC, `NXL-*` no futuro Layout).

## Segurança e desempenho

- `RequestBinding` é armazenado em `std::unordered_map<std::string, std::unique_ptr<RequestBinding>>` garantindo ponteiros `priv_data` estáveis para o `obs-websocket`.
- Nenhuma rota ou evento vaza caminhos absolutos do sistema de arquivos.
- `VendorHost::emit_event_deferred(...)` evita qualquer alocação JSON em `video_tick`.
