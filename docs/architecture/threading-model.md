# Modelo de threads (global — NaxTV)

As regras abaixo valem para **todos os módulos** do NaxTV. Detalhes específicos de cada módulo ficam em `docs/modules/<id>/`.

## Threads envolvidas

| Thread | O que roda | Pode tocar em |
|---|---|---|
| **Gráfica do OBS** | `video_tick`, `video_render`, chamadas `gs_*` | Estado vivo da fonte/cena, animações/transições, texturas, `TexrenderPool` |
| **UI (Qt)** | Docks de cada módulo, diálogos, persistência coalescida em `obs_data_t` | APIs públicas enfileiradas e widgets Qt |
| **WebSocket** | Callbacks `CallVendorRequest` do vendor `naxtv` (`WsRouter`) | Validação leve e enfileiramento de comandos |
| **Relay WebSocket (única)** | `VendorHost::SharedEventRelay` | Serialização JSON diferida e `obs_websocket_vendor_emit_event` |
| **Workers de carga** | Leitura/validação de templates/presets, probing SVG, I/O de disco | Apenas dados próprios; entrega atômica para o `video_tick` |

## Regra de ouro

**O estado vivo renderizado por uma fonte só é mutado na thread gráfica, dentro de `video_tick`.**
UI (Qt) e WebSocket **nunca** mutam estado vivo diretamente: enviam `Command`s via fila thread-safe (ex.: `CommandQueue` do GC) ou lêm snapshots imutáveis (`std::shared_ptr<const Snapshot>`).

## Relógio único

- Toda animação e transição (clips do GC, interpolação de slots do Layout) avança **exclusivamente** usando o `seconds` recebido em `video_tick`.
- É proibido usar `std::chrono::steady_clock` para avançar lógica visual.

## Eventos e serialização JSON fora do `video_tick`

- O `VendorHost` mantém **uma única thread de relay** (`SharedEventRelay`) compartilhada por todos os módulos.
- Em caminhos quentes como `video_tick`, módulos **não** devem montar objetos `nlohmann::json` nem alocar `obs_data_t`. Em vez disso, usam `VendorHost::emit_event_deferred(builder)` para adiar a serialização para a thread do relay.
- Persistência em `obs_data_t` e atualização de UI são coalescidas na thread UI via `obs_queue_task(OBS_TASK_UI, ...)`.

## Proibições em `video_tick` / `video_render`

- Leitura/escrita de disco, rede, `std::this_thread::sleep`, waits longos em mutex.
- Parse de JSON/SVG ou validação de pacotes/presets.
- Alocações grandes ou criação de `gs_texrender_t` por quadro (use `naxtv::TexrenderPool`).
- Chamadas a callbacks externos dentro de `video_render`.

## Fluxo específico do módulo GC

Para detalhes da garantia "texto pronto antes da animação", `Snapshot` sob demanda e `SharedTemplateLoader`, veja o [modelo de threads e Engine do GC](../modules/gc/api/engine-api.md) e [animation-engine.md](../modules/gc/architecture/animation-engine.md).
