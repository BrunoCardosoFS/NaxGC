# API WebSocket — Módulo Layout (`layout.*`)

> **Contrato planejado (pré-L5).** Todos os requests e eventos operam sobre o vendor único **`naxtv`** ([`../../architecture/websocket-router.md`](../../architecture/websocket-router.md)).

## Convenções

- Prefixo obrigatório: `layout.*`.
- Arrays sempre como `array<object>` (compatibilidade `obs_data_array_t`).
- Erros de domínio usam o prefixo reservado **`NXL-*`**.
- `source`: nome da fonte `naxtv_layout_source` alvo (opcional se houver apenas uma).

## Requests planejados

| Request | Payload | Descrição |
|---|---|---|
| `layout.list_sources` | `{}` | Lista fontes `naxtv_layout_source` ativas |
| `layout.list_presets` | `{}` | Lista presets embutidos e customizados disponíveis na sessão |
| `layout.get_state` | `{ source? }` | Snapshot atual (preset ativo, slots e fontes vinculadas, estilo, transição ativa) |
| `layout.apply_preset` | `{ source?, preset, duration?, ease? }` | Aplica um preset com transição animada |
| `layout.set_slot` | `{ source?, slot, sourceName?, fit?, visible?, panX?, panY? }` | Atribui/atualiza a fonte ou propriedades de um slot |
| `layout.swap_slots` | `{ source?, slotA, slotB, animate? }` | Troca as fontes entre dois slots com transição suave opcional |
| `layout.set_style` | `{ source?, background?, borderWidth?, borderColor?, borderRadius?, gap? }` | Ajusta estilo visual global da composição |

## Eventos planejados (`VendorEvent`, `vendorName: "naxtv"`)

| Evento | `eventData` |
|---|---|
| `layout.changed` | `{ source, preset, slots: [{ id, sourceName, visible }] }` |
| `layout.transition_started` | `{ source, fromPreset, toPreset, duration }` |
| `layout.transition_finished` | `{ source, preset }` |

## Códigos de erro reservados (`NXL-*`)

| Código | Significado |
|---|---|
| `NXL-E001` | JSON de preset inválido |
| `NXL-E002` | Versão de schema de preset não suportada |
| `NXL-E003` | Caminho inseguro ou arquivo de preset ausente |
| `NXL-R001` | Slot ou propriedade inexistente |
| `NXL-R002` | Valor incompatível |
| `NXL-R003` | Preset ou fonte referenciada não encontrada |
| `NXL-R004` | Ciclo de referências detectado |
| `NXL-R010` | Fonte `naxtv_layout_source` ausente, inexistente ou ambígua |
