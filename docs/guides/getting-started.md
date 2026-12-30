# Primeiros passos

## O que você precisa

- OBS Studio **30.0+** instalado (somente Qt 6).
- Git, CMake 3.28+ (com Visual Studio 2026, use o CMake incluso no VS 2026 ou CMake 4.x), compilador C++17.
- Um editor com suporte a JSON Schema (VS Code recomendado).

## Para quem vai criar templates GC (sem compilar)

1. Copie [`templates/gc/default/`](../../templates/gc/default/) para uma pasta própria.
2. Edite `layout.svg` no Inkscape/Figma mantendo os `id`s (ver [svg-conventions](../modules/gc/guides/svg-conventions.md)).
3. Ajuste `manifest.json` (layers, painel, animações). Com `$schema` apontando para `schemas/gc/manifest.schema.json`, o VS Code valida enquanto você edita.
4. No OBS: adicionar fonte **NaxTV GC** → escolher a pasta do template → usar o dock **NaxTV - GC**.
5. Ao salvar alterações no template, clique em **Reload** no dock para aplicar sem reiniciar o OBS (valores compatíveis dos controles são preservados).

Leitura recomendada: [authoring-templates](../modules/gc/guides/authoring-templates.md).

## Para quem vai desenvolver o NaxTV

1. Leia [architecture/overview](../architecture/overview.md), [module-system](../architecture/module-system.md) e [threading-model](../architecture/threading-model.md).
2. Veja o [ROADMAP](../ROADMAP.md) global e o roadmap do módulo alvo ([GC](../modules/gc/roadmap.md) / [Layout](../modules/layout/roadmap.md)).
3. Prepare o ambiente: [building](building.md).
4. Rode os testes: [testing](testing.md).
5. Para criar um módulo novo: [creating-a-module](creating-a-module.md).
6. Siga [contributing](contributing.md) e o [AGENTS.md](../../AGENTS.md).

## Primeira verificação do ambiente

- O plugin compila com o preset da sua plataforma gerando `naxtv.dll` / `naxtv.so` / `naxtv.plugin`.
- O módulo aparece no OBS (log: `[NaxTV] plugin loaded successfully (version 0.1.0, 1 module(s))`).
- `templates/gc/default/` carrega sem erros nem avisos.
