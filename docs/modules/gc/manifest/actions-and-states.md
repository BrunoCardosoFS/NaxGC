# Ações e estados

## States

Snapshots nomeados de propriedades e variáveis: `states.<nome>` é um mapa `caminho → valor` (`layers.<layer>.<prop>` ou `vars.<nome>`).

```json
"states": {
  "offair": { "vars.gc_state": "closed", "layers.linha1.x": -1200, "layers.logo.scale": 0 },
  "tema_vermelho": { "layers.linha1.fill": "#b00020" }
}
```

- Aplicar um state grava a **base** de cada propriedade listada.
- `initialState` (topo do manifest) é aplicado ao carregar o template.
- Usos típicos: pose **fora do ar**, **temas** (via `dropdown.apply`), variantes de layout.
- Valores devem ser compatíveis com o tipo da propriedade.

> O estado `offair` mantém as layers escondidas antes da primeira entrada. Depois de `out`, os valores finais dos clips (com `onEnd: hold`) já coincidem com a pose fora do ar; aplicar `offair` novamente é seguro (reset).

## Actions

Sequências de passos executadas, em ordem, ao acionar a ação (via botão, atalho, WebSocket ou `submitAction`).

Uma ação pode ser declarada como lista de passos (forma curta, usando `"queue": "default"` e `"policy": "queue"`) ou como objeto com fila e política explícitas:

```json
"actions": {
  "show": [ { "play": "main.in" }, { "play": "loop_vivo", "delay": 0.8 } ],
  "gc.show_text": {
    "queue": "gc",
    "policy": "queue",
    "steps": [ { "play": "gc.in" } ]
  },
  "gc.panic": {
    "queue": "gc",
    "policy": "interrupt",
    "steps": [ { "set": "offair" } ]
  }
}
```

### Filas e política de execução (`queue` e `policy`)

| Campo | Padrão | Descrição |
|---|---|---|
| `steps` | — | Lista de passos (obrigatória no formato objeto) |
| `queue` | `"default"` | Nome da fila de execução; filas diferentes rodam em paralelo sem se bloquear (ex.: `"logo"`, `"gc"`, `"relogio"`) |
| `policy` | `"queue"` | `"queue"`: se a fila ainda estiver executando clips não-loop ou passos pendentes, aguarda terminar para rodar em seguida (substituindo outra ação ainda na espera da mesma fila); `"interrupt"`: cancela imediatamente passos/clips não-loop da fila e executa na hora |

- **Padrão do NaxTV GC (`"queue"`)**: evita colisões de animação ao clicar rápido em sequência (ex.: clicar em sair ou atualizar texto enquanto a entrada ainda está ocorrendo).
- Clips com `loop: true` **não** bloqueiam a fila.
- Chamadas internas via `call` herdam a fila da ação chamadora e executam inline sem entrar no fim da fila.

### Passos

| Passo | Campos | Descrição |
|---|---|---|
| play | `play: <clip>`, `delay?`, `after?`, `group?` | Inicia o clip |
| stop | `stop: <clip>`, `delay?`, `after?`, `group?` | Para o clip (e filhos `linked`) |
| set | `set: <state>`, `delay?`, `after?`, `group?` | Aplica um state |
| call | `call: <action>`, `delay?`, `after?`, `group?` | Executa outra ação (sem ciclos) |
| setVar | `setVar: <var>`, `value`, `delay?`, `after?`, `group?` | Atualiza variável declarativa em `vars` |
| commit | `commit: "all" \| <key> \| [<keys>]`, `delay?`, `after?`, `group?` | Aplica valores *buffered* dos controles às layers vinculadas |
| cancelGroup | `cancelGroup: <group>`, `delay?`, `after?`, `group?` | Cancela passos pendentes (`delay`/`after`) marcados com o mesmo `group` |
| if | `if: <condição>`, `then: [...]`, `else?: [...]`, `delay?`, `after?`, `group?` | Desvio condicional determinístico |

- `delay` (segundos) é relativo ao instante em que o passo foi agendado (ou após o término de `after`) e usa o relógio do tick.
- `after` aguarda a conclusão natural da instância ativa mais recente do clip indicado (se o clip for interrompido por `stop`, o passo é descartado; se não houver instância ativa, executa imediatamente).
- **Condições (`if`)**:
  - Comparações: `eq`, `ne`, `gt`, `gte`, `lt`, `lte` com `[lhs, rhs]` (literais ou referências `vars.<nome>`, `controls.<key>`, `layers.<layer>.<prop>`).
  - Texto vazio / não vazio: `empty`, `notEmpty` sobre uma referência (string vazia ou apenas espaços).
  - Estado de clip: `clipActive` com o nome do clip.
  - Booleanos: `and` (array), `or` (array), `not` (condição).

### Ações reservadas (por convenção)

| Nome | Uso |
|---|---|
| `show` | Entrar no ar |
| `hide` | Sair do ar |

Não são obrigatórias, mas painel e documentação assumem esses nomes nos exemplos. Qualquer nome é permitido (`show_urgente`, `reset`…).

## Padrões úteis

- **Reset duro**: `{ "set": "offair" }` como ação `reset`.
- **Trocar texto no ar**: defina o controle com `"buffered": true` e use `if` + `after` + `commit`: toque um clip de saída do texto, aguarde (`"after"`), aplique o novo texto (`"commit": "all"`) e toque o clip de entrada. Veja [`template_news/manifest.json`](../../../../template_news/manifest.json).
- **Auto-saída**: `{ "play": "main.out", "delay": 8.0 }` ao final de `show` retira o GC após 8 s (verifique se o `hide` manual deve cancelar: use `stop` do clip correspondente).

## Validação

`NXG-E040` (clip/state/action inexistente num passo), `NXG-E041` (ciclo de `call`). Ver [validation](validation.md).
