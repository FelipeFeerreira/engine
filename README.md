# engine (nome provisório)

Engine de jogo própria em C++20. Escopo em `30-Projetos/jogos/plano-engine-propria.md` (vault FelipeBrain); checklist do M1 em [`docs/M1.md`](docs/M1.md).

## Estado em 20/11/2026

Roda **sem tela** neste PC: loop de passo fixo com teto, log, assert/crash handler com backtrace, arena allocator e profiler em CSV. Janela (SDL3), OpenGL e glm estão **bloqueados**: esta máquina não tem `cmake`, `ninja` nem headers de SDL3/GL/glm (medido em 20/11).

## Compilar e testar (Linux, sem cmake)

```sh
make            # build/engine e build/engine_tests
make test       # 38 checagens do núcleo
make run        # 600 frames headless -> logs/frame.csv e logs/engine.log
./build/engine crash   # prova o handler de crash: logs/crash.log com backtrace
```

## Build oficial (quando a toolchain existir)

```sh
cmake -B build && cmake --build build && ctest --test-dir build
```

Windows: Visual Studio 2022 + vcpkg (`sdl3`, `glm`). **A janela só é verificável no Windows** — CI não tem tela.

## Números medidos (Release `-O2`, headless, g++ 15.2, 20/11/2026)

| Medida | Valor |
|---|---|
| Frame vazio (min/avg/max) | **0,14 µs / 0,14 µs / 0,23 µs** (600 frames) |
| 6.000 frames | 6.000 ticks, **0 passos descartados**, max 5,46 µs |
| Teto do loop (3 s de trava, teto 5) | 5 passos executados, 175 descartados, sem espiral (teste `test_loop_cap`) |
| Arena | 100 mil alocações de 32 B em 8 MB, OOM devolve `nullptr` |
| Testes do núcleo | **38/38** |

## Estrutura

| Pasta | O que tem |
|---|---|
| `src/core` | log, fatal/assert, arena, loop de passo fixo, profiler |
| `src/platform` | interface + backend `headless` + backend SDL3 (compila só com `ENGINE_HAVE_SDL3`) |
| `tests` | 38 checagens do núcleo, sem framework externo |
| `third_party/glm` | glm 1.0.1 vendorizado (header-only) — não instala nada no sistema |

## Pendências do M1

Falta só a **janela** (item 3): precisa de headers SDL3 — 6 pacotes neste PC (pergunta 80) ou o PC Windows. O CI já está escrito em `.github/workflows/ci.yml` e roda quando o repo existir no GitHub.
