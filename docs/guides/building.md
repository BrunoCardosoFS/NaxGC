# Compilando

O projeto utiliza a estrutura de build do [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) com presets definidos em [`CMakePresets.json`](../../CMakePresets.json).

## Pré-requisitos por plataforma

| Plataforma | Ferramentas |
|---|---|
| Windows | Visual Studio 2022 ou 2026 (workload C++ e Windows 10/11 SDK), CMake 3.28+, PowerShell |
| macOS | Xcode 16+, CMake 3.28+ |
| Linux | GCC/Clang, CMake 3.28+, Ninja, pacotes de desenvolvimento do sistema |

As dependências do OBS (`libobs`, `obs-frontend-api`, `obs-deps`) e do `Qt6` são baixadas automaticamente em `.deps/` na primeira configuração conforme [`buildspec.json`](../../buildspec.json).

## Configurar e compilar

```bash
cmake --preset <preset>          # windows-x64 | macos | ubuntu-x86_64
cmake --build --preset <preset>
```

> **Dica (Windows com Visual Studio 2026):** use o CMake incluso no Visual Studio (`C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) ou CMake 4.x para suporte ao gerador `Visual Studio 18 2026`.

## Opções CMake

| Opção | Padrão | Efeito |
|---|---|---|
| `ENABLE_FRONTEND_API` | `ON` | dock, hotkeys, eventos do frontend |
| `ENABLE_QT` | `ON` | UI e rasterização de texto |
| `NAXTV_BUILD_TESTS` | `ON` | executáveis `naxtv_tests` e `naxtv_gc_perf_tests` |
| `NAXTV_ENABLE_PCH` | `ON` | headers pré-compilados (desligado automaticamente com `sccache` no MSVC) |
| `NAXTV_MODULE_GC` | `ON` | inclui o módulo GC (`src/modules/gc/`) |
| `NAXTV_MODULE_LAYOUT` | `OFF` | reserva para o futuro módulo Layout (`src/modules/layout/`) |

### Validar desacoplamento sem módulos
```bash
cmake -B build_nogc -DENABLE_FRONTEND_API=ON -DENABLE_QT=ON -DNAXTV_MODULE_GC=OFF
cmake --build build_nogc --config RelWithDebInfo
ctest --test-dir build_nogc -C RelWithDebInfo --output-on-failure
```

## Dependências do projeto

| Dependência | Como entra |
|---|---|
| `libobs` / `obs-frontend-api` / Qt 6 | `buildspec.json` |
| `obs-websocket-api.h` | `third_party/obs-websocket/` |
| `nlohmann/json` | `FetchContent` (v3.11.3, `EXCLUDE_FROM_ALL`) |
| `lunasvg` | `FetchContent` (v2.4.1, `EXCLUDE_FROM_ALL`) |
| `doctest` | `FetchContent` (v2.4.11, somente testes) |

## Instalar no OBS para testar

- **Windows:** copie `build_x64/RelWithDebInfo/naxtv.dll` (e `data/` se existir) para `C:\ProgramData\obs-studio\plugins\naxtv\bin\64bit\`.
- **Linux/macOS:** pasta de plugins do usuário (`~/.config/obs-studio/plugins/…`; macOS: `~/Library/Application Support/obs-studio/plugins/…`).
- Reinicie o OBS e confira em **Ajuda → Arquivos de Log → Ver Log Atual**:
  `[NaxTV] plugin loaded successfully (version 0.1.0, 1 module(s))`

## Formatação e `.gitignore` (CI)

- **C/C++ (`src/`):** `clang-format` (`-style=file -fallback-style=none`). Headers de terceiros ficam em `third_party/` (`SYSTEM`).
- **CMake (`CMakeLists.txt`, `cmake/**/*.cmake`):** `gersemi` (indentação de 2 espaços, máximo de 120 colunas).
- **`.gitignore` em modo *allowlist* (`/*`):** qualquer pasta/arquivo novo na raiz exige `!/nome`.
