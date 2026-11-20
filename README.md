# engine (nome provisório)

Engine de jogo própria em C++20. Escopo em `30-Projetos/jogos/plano-engine-propria.md` (vault FelipeBrain); checklist do M1 em [`docs/M1.md`](docs/M1.md).

## Estado em 20/11/2026

Roda **sem tela** neste PC: loop de passo fixo com teto, log, assert/crash handler com backtrace, arena allocator e profiler em CSV. Janela (SDL3), OpenGL e glm estão **bloqueados**: esta máquina não tem `cmake`, `ninja` nem headers de SDL3/GL/glm (medido em 20/11).

## Compilar e testar (Linux, sem cmake)

```sh
make            # build/engine e build/engine_tests
make test       # 16 checagens do núcleo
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
| Testes do núcleo | **16/16** |

## Estrutura

| Pasta | O que tem |
|---|---|
| `src/core` | log, fatal/assert, arena, loop de passo fixo, profiler |
| `src/platform` | interface + backend `headless` + backend SDL3 (compila só com `ENGINE_HAVE_SDL3`) |
| `tests` | testes do núcleo, sem framework externo |

## Pendências do M1

Janela SDL3 (item 3), input real (6), glm/`ctest` (8) e CI (9) dependem de toolchain e de repo público — pergunta 80 do Felipe.
