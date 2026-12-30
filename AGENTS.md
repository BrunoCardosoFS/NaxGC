# AGENTS.md

Instruções para agentes de código e para humanos que contribuem com o **NaxTV**.
Este arquivo segue o formato aberto [agents.md](https://agents.md/). Detalhes mais longos ficam em [`docs/`](docs/README.md); aqui está só o que é preciso para trabalhar sem errar.

## Visão geral do projeto

**NaxTV** é uma suíte modular nativa **C++17 para OBS Studio**, entregue em um **único plugin** (`naxtv.dll` / `naxtv.so` / `naxtv.plugin`). Ela reúne módulos independentes que compartilham infraestrutura comum de plataforma:

- **Módulo `gc` (`naxtv::gc`)**: gerador de caracteres (GC) declarativo baseado em `manifest.json` + `layout.svg` + fontes, renderizado direto na GPU no relógio do OBS (`video_tick`), com dock Qt gerado do manifest e controle via WebSocket (`gc.*`).
- **Módulo `layout` (`naxtv::layout`)** *(especificado, implementação futura)*: divisão de tela e composição multi-fontes nativa na GPU com presets embutidos + JSON customizável, transições suaves, bordas, cantos arredondados e crop (`layout.*`).
- **Plataforma compartilhada (`naxtv::` / `naxtv::ws` / `naxtv::ui`)**: registro de módulos (`IModule` / `ModuleRegistry`), roteador WebSocket único (vendor `naxtv`, rotas `system.*` + `<modulo>.*`), pool de `gs_texrender_t`, easing, cores, matrizes 2D, paths seguros e widgets Qt reutilizáveis.

Estado atual: **dev**. Veja [`docs/ROADMAP.md`](docs/ROADMAP.md) e os roadmaps individuais em `docs/modules/<id>/roadmap.md`.

## Fonte da verdade

1. `docs/architecture/` define a plataforma NaxTV, contrato de módulos, threads e roteador WebSocket.
2. `docs/modules/<id>/` define o contrato público e arquitetura interna de cada módulo (ex.: `docs/modules/gc/manifest/` para o formato do manifest do GC). Se o código e a spec divergirem, a spec manda — ou a spec é atualizada **no mesmo PR**.
3. `docs/decisions/` registra o porquê das decisões (ADRs). Não contrarie uma ADR aceita sem criar outra que a substitua.
4. `templates/gc/default/` é o template de referência do GC; ele deve **sempre** carregar e validar com a versão atual do módulo `gc`.

## Layout do repositório

```text
AGENTS.md  README.md
docs/                     # documentação global + docs/modules/{gc,layout}/
templates/                # templates de referência por módulo
  gc/default/             # manifest.json, layout.svg, fonts/
schemas/                  # JSON Schemas por módulo
  gc/manifest.schema.json
src/
  plugin-main.cpp         # bootstrap mínimo: registra módulos habilitados no ModuleRegistry
  common/                 # C++17 puro (SEM OBS, Qt, lunasvg ou nlohmann_json): Result, Color, Mat2D, SafePath, Easing
  platform/               # host compartilhado: IModule, ModuleRegistry, TexrenderPool, CollapsibleSection, WsRouter, VendorHost
  modules/
    gc/                   # vertical slice do módulo GC (CMakeLists.txt próprio)
      core/               # lógica pura do GC (manifest, scene, anim, engine)
      render/             # rasterização (lunasvg + Qt texto) e renderer GPU
      obs/                # fonte naxtv_gc_source, registry, settings, hotkeys
      ui/                 # dock "NaxTV - GC", control_factory, instance_selector
      ws/                 # protocolo gc.* + bridge para VendorHost
    layout/               # (a criar, L0) vertical slice do módulo de divisão de tela
tests/
  common/                 # testes de naxtv_common
  platform/               # testes de WsRouter e sistema de módulos
  modules/gc/             # testes do GC, fixtures e perf_test
third_party/              # headers de terceiros (SYSTEM no CMake)
cmake/ CMakeLists.txt CMakePresets.json buildspec.json
```

**Regras de dependência (nunca inverter):**
- `common` ← `platform` ← `modules/<id>`
- `common` **não** inclui headers de `libobs`, Qt, `lunasvg` ou `nlohmann_json`.
- `platform` **não** depende de nenhum módulo em `src/modules/*`.
- **Módulos nunca dependem uns dos outros.** Código reutilizável entre dois ou mais módulos deve ser promovido para `src/common/` ou `src/platform/`.

## Setup, build e testes

Base: [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) (CMake presets, `buildspec.json`, CI).

```bash
# configurar e compilar (exemplo Linux; use o preset da sua plataforma)
cmake --preset ubuntu-x86_64
cmake --build --preset ubuntu-x86_64

# testes unitários e de desempenho (não precisam do OBS instalado)
ctest --preset ubuntu-x86_64 --output-on-failure
```

- Windows: preset `windows-x64` (com Visual Studio 2026, use o `cmake.exe` incluso no VS 2026 ou CMake 4.x). macOS: preset `macos`.
- Opções CMake: `NAXTV_MODULE_GC` (`ON`), `NAXTV_MODULE_LAYOUT` (`OFF`), `NAXTV_BUILD_TESTS` (`ON`), `NAXTV_ENABLE_PCH` (`ON`).
- Sempre valide que o host compila sem acoplamento ao GC usando `-DNAXTV_MODULE_GC=OFF` ao mexer em `common/`, `platform/` ou `plugin-main.cpp`.
- Antes de abrir PR: formatar (`clang-format` para `src/` e `gersemi` para `CMakeLists.txt`/`cmake/*.cmake`, limite de 120 colunas e indentação de 2 espaços), compilar sem warnings novos (`/WX` / `-Werror`) e rodar os testes.
- Headers de terceiros ficam em `third_party/` (fora de `src/` e incluídos com `SYSTEM` no CMake).

## Convenções de código

- **C++17**, estilo do `.clang-format`. Tipos em `PascalCase`, funções/variáveis em `snake_case`, constantes `kPascalCase`.
- Namespaces: `naxtv` (`common`/`platform`), `naxtv::ui`, `naxtv::ws`, e `naxtv::<modulo>` (ex.: `naxtv::gc`, `naxtv::gc::ui`, `naxtv::gc::ws`).
- Identificadores e comentários de código em **inglês**; documentação (`docs/`, `README.md`) em **português (pt-BR)**.
- Logs: `blog(LOG_INFO/WARNING/ERROR, "[NaxTV] ...")` na plataforma e `"[NaxTV][GC] ..."` / `"[NaxTV][LAYOUT] ..."` nos módulos. Nunca `printf`/`std::cout`.
- Códigos de erro/diagnóstico: `NXT-*` (plataforma), `NXG-*` (módulo GC), `NXL-*` (reservado para o módulo Layout).
- Sem exceções atravessando callbacks do OBS: capture na borda (`obs_source_info`, handlers do WebSocket, slots do Qt) e converta em log/erro de resposta.
- Prefira RAII (`std::unique_ptr` com deleters para `gs_texture_t`, `gs_texrender_t`, `obs_data_t`).
- WebSocket: vendor único `naxtv`, rotas `system.*` e `<modulo>.*`, eventos `<modulo>.*`. Arrays sempre como `array<object>` (limitação do `obs_data_array_t` do `libobs`).

## Regras de threads e renderização (críticas)

- Chamadas `gs_*` só no contexto gráfico (`video_render` ou entre `obs_enter_graphics()` / `obs_leave_graphics()`).
- **Nada de bloqueio, I/O de disco, parse de JSON ou alocação grande em `video_render`/`video_tick`.**
- UI (thread Qt) e WebSocket **não** mexem nas cenas/estados dos módulos diretamente: enfileiram `Command`s que o `video_tick` consome (ver [`docs/architecture/threading-model.md`](docs/architecture/threading-model.md)).
- O tempo das animações vem **exclusivamente** do `seconds` do `video_tick`. Proibido usar `std::chrono::steady_clock` para avançar animações ou transições.
- Nenhum módulo serializa JSON ou aloca `obs_data_t` em `video_tick`: use `VendorHost::emit_event_deferred(...)` para delegar à thread única compartilhada do relay.
- No módulo GC, rasterização acontece só quando o conteúdo da layer muda (texto, cor); movimento, escala, rotação e opacidade são matrizes/uniforms na GPU.

## Segurança

- Arquivos externos (templates GC, presets JSON) são **entrada não confiável**: valide caminhos com `naxtv::resolve_package_path` (sem `..`, sem caminhos absolutos, sem symlinks escapando da raiz), limite tamanhos e profundidades.
- Nenhum acesso à rede pelo plugin. SVGs não podem carregar recursos externos.
- Respostas e eventos do WebSocket nunca devem vazar caminhos absolutos do sistema de arquivos.

## Documentação e fluxo de trabalho

- Commits no padrão **Conventional Commits** (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`), escopo opcional (`feat(gc): ...`, `feat(layout): ...`, `refactor(platform): ...`).
- Mudança de comportamento público → atualizar `docs/` e, se aplicável, `templates/` e o roadmap correspondente.
- Novo módulo → seguir [`docs/guides/creating-a-module.md`](docs/guides/creating-a-module.md).
- Decisão arquitetural nova → criar ADR em `docs/decisions/` (próximo número livre).

## Armadilhas conhecidas

- **`.gitignore` em modo *allowlist* (`/*`)**: qualquer nova pasta ou arquivo de topo precisa de entrada explícita `!` no `.gitignore` (ex.: `!/templates`).
- **Locale do OBS**: não usar `OBS_MODULE_USE_DEFAULT_LOCALE` enquanto não houver arquivos `data/locale/en-US.ini` reais.
- **Instalação de plugins no Windows**: extrair `naxtv/naxtv.dll` em `%ProgramData%\obs-studio\plugins\naxtv\bin\64bit\`.
- **`FetchContent` e `EXCLUDE_FROM_ALL`**: obrigatório em dependências como `lunasvg` para que `cmake --install` não tente gravar em `/usr`.
- **`QGuiApplication` em testes**: instanciar na pilha em `tests/test_main.cpp` com escopo explícito antes do término de `main()`, nunca global/static.
- **RPATH e Hardened Runtime no macOS**: executáveis de teste (`naxtv_tests`, `naxtv_gc_perf_tests`) precisam de `-rpath` explícito para Qt e `ENABLE_HARDENED_RUNTIME NO`.
- **Ponteiros `priv_data` estáveis no `obs_websocket_vendor_register_request`**: `VendorHost` armazena `RequestBinding` em `std::unordered_map<std::string, std::unique_ptr<RequestBinding>>`, nunca por valor em `std::vector`.
- **Convenção de matrizes do `libobs`**: vetores-linha (`mul(float4(pos, 1.0), ViewProj)`), com translação em `m.t`.
- **GC específico**: `x`/`y` são deslocamentos relativos ao repouso do SVG; z-order vem do SVG; texto usa `<rect id="txt_*">`; máscara (`role: "mask"`) nunca é desenhada diretamente; clip com `triggers` só termina quando suas tracks e filhos `linked` terminam.
