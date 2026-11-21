# engine (nome provisório)

Engine de jogo própria em C++20. Escopo em `30-Projetos/jogos/plano-engine-propria.md` (vault FelipeBrain); checklist do M1 em [`docs/M1.md`](docs/M1.md).

## Estado em 20/11/2026

Roda **com janela** neste PC: SDL3 + OpenGL 4.6 Core (Mesa 26.0.8, Intel UHD 630), loop de passo fixo com teto, log, assert/crash handler com backtrace, arena, input por ação, profiler em CSV e glm vendorizado.

## Compilar e testar (Linux, sem cmake)

```sh
make                     # build/engine e build/engine_tests
make test                # 38 checagens do núcleo
make run                 # 600 frames headless -> logs/frame.csv e logs/engine.log
./build/engine window 300   # janela real (ESC fecha), com CSV de frame
./build/engine crash     # prova o handler de crash: logs/crash.log com backtrace
```

Dependências de SDL3/GL foram extraídas de `.deb` em `~/opt/engine-deps` (sem root, aprovado em 21/11). Desfazer: `rm -rf ~/opt/engine-deps`. O `Makefile` detecta esse prefixo sozinho.

## Build oficial (quando a toolchain existir)

```sh
cmake -B build && cmake --build build && ctest --test-dir build
```

Windows: Visual Studio 2022 + vcpkg (`sdl3`, `glm`). **A janela só é verificável no Windows** — CI não tem tela.

## Números medidos (Release `-O2`, headless, g++ 15.2, 20/11/2026)

| Medida | Valor |
|---|---|
| Frame vazio headless (min/avg/max) | **0,21 µs / 0,21 µs / 0,32 µs** (600 frames) |
| Frame com janela e vsync (min/avg/max) | **5,1 ms / 17,7 ms / 78,1 ms** (60 frames, 1280×720, GL 4.6 Core) |
| Pixel lido do framebuffer | `20,23,31,255` em (10,10) = cor de clear `0.08,0.09,0.12` |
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

Falta só o **cmake** (fecha o item 1 com o build oficial) e o **CI no GitHub** (item 9, arquivo pronto).
