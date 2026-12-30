# Contribuindo

## Fluxo

1. Escolha uma tarefa do [ROADMAP](../ROADMAP.md) ou do roadmap de um módulo (`docs/modules/<id>/roadmap.md`).
2. Crie um branch: `feat/layout-slots`, `fix/gc-mask-pool`, `docs/platform-modules`.
3. Faça mudanças **pequenas e focadas**.
4. Rode formatação, build (incluindo `-DNAXTV_MODULE_GC=OFF` se mexeu em `common/` ou `platform/`) e testes ([building](building.md), [testing](testing.md)).
5. Abra o PR com a descrição abaixo.

## Commits

[Conventional Commits](https://www.conventionalcommits.org/): `feat`, `fix`, `docs`, `refactor`, `perf`, `test`, `chore`. Escopo recomendado: `feat(gc): ...`, `feat(layout): ...`, `refactor(platform): ...`, `docs(modules): ...`.

## Descrição do PR

- **O quê** e **por quê**.
- **Como testei** (testes unitários, decoupling, passos manuais no OBS, plataforma).
- **Desempenho**, se mexeu em render/animator/hot-path (antes/depois).
- **Documentação**: links atualizados.

## Checklist do PR

- [ ] Compila sem warnings novos
- [ ] Testes adicionados/atualizados e passando (`ctest`)
- [ ] `templates/gc/default/` ainda valida sem erros/avisos (quando mexer no GC)
- [ ] Host compila com `-DNAXTV_MODULE_GC=OFF` (quando mexer em `common/`, `platform/` ou `plugin-main.cpp`)
- [ ] Nenhum módulo depende diretamente de outro módulo
- [ ] Spec, schema e template atualizados juntos se mudou contrato público
- [ ] ADR criada/atualizada se mudou decisão arquitetural
- [ ] Regras de threads/render respeitadas ([AGENTS.md](../../AGENTS.md))

## Estilo

C++17, `clang-format` para `src/`, `gersemi` para CMake, nomes e comentários em inglês; documentação em pt-BR. Detalhes em [AGENTS.md](../../AGENTS.md).

## Licença

GPL v2 (ver [`LICENSE`](../../LICENSE) e [`README.md`](../../README.md)).
