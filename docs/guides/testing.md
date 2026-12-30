# Testes

## Estratégia

| Camada | Executável | Precisa do OBS? |
|---|---|---|
| `common` (`easing`, utilitários) | `naxtv_tests` | **Não** |
| `platform` (`WsRouter`, `system.*`) | `naxtv_tests` | **Não** |
| `modules/gc` (manifest, scene, rasterizer, animator, golden, mask, engine, control_factory, ws_protocol) | `naxtv_tests` | **Não** |
| Desempenho GC (0 alocações steady state + benchmark 10.000 ticks) | `naxtv_gc_perf_tests` | **Não** |
| Desacoplamento modular (`NAXTV_MODULE_GC=OFF`) | `naxtv_tests` (somente `common` + `platform`) | **Não** |
| Integração visual / frame time real | Checklist manual no OBS | Sim |

## Executando

```bash
ctest --preset <preset> --output-on-failure
```

No Windows com VS 2026:
```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe" --preset windows-x64 --output-on-failure
```

## O que é testado

- **`common`**: curvas de easing (`u = 0, 0.25, 0.5, 1`, `cubic-bezier`).
- **`platform`**: `WsRouter` (`system.get_info`, `system.list_modules` com `array<object>`, registro/remoção de rotas, rejeição de duplicatas, erros `NXT-W001`/`NXT-W002`).
- **`modules/gc`**:
  - `tests/modules/gc/fixtures/manifests/valid/*.json` e `templates/gc/default/` validam sem erros nem avisos.
  - `tests/modules/gc/fixtures/manifests/invalid/*.json`: cada fixture cobre um código `NXG-E0xx`.
  - Triggers, tempo residual, `linked`/`detached`, ciclos, loops, `onEnd: revert`, `Engine` e atomicidade de `set_many`/`take`.
  - Golden tests do template padrão a 60 fps.
  - `control_factory` e `CollapsibleSection`.
  - Contrato JSON `gc.*` e eventos `gc.*` compatíveis com `obs_data_t`.
  - `naxtv_gc_perf_tests`: garante **0 alocações no heap** em 1000 quadros em steady state (ocioso e `loop_vivo`).

## Convenções

- Um arquivo de teste por unidade (`easing_test.cpp`, `ws_router_test.cpp`, `animator_test.cpp`…).
- `QGuiApplication` instanciado na pilha em `tests/test_main.cpp` com escopo explícito.
- Testes determinísticos: nunca use relógio real; passe `dt` explícito.

## Checklist manual antes de release (OBS real)

- [ ] 60 fps por 10 min sem *missed/skipped/lagged frames* atribuíveis ao plugin
- [ ] Entrar/Sair repetidos 100× sem vazamento de memória/texturas
- [ ] Trocar texto durante animação sem *hitch*
- [ ] Recarga manual de template válido e inválido
- [ ] Duas instâncias simultâneas (dock **NaxTV - GC** + WebSocket `naxtv` com `source`)
- [ ] `system.list_modules` e `gc.list_sources` via obs-websocket
- [ ] Fechar o OBS com gráfico no ar (sem crash)
- [ ] Windows, Linux e macOS
