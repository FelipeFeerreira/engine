# engine (nome provisório)

Engine de jogo própria em C++20. Escopo em `30-Projetos/jogos/plano-engine-propria.md` (vault FelipeBrain); checklist por marco em [`docs/M1.md`](docs/M1.md), [`docs/M2.md`](docs/M2.md) e [`docs/M3.md`](docs/M3.md).

## Estado em 21/11/2026

Roda **com janela** neste PC: SDL3 + OpenGL 4.6 Core (Mesa 26.0.8, Intel UHD 630), loop de passo fixo com teto, log, assert/crash handler com backtrace, arena, input por ação, profiler em CSV e glm vendorizado.

## Compilar e testar (Linux, sem cmake)

```sh
make                     # build/engine e build/engine_tests
make test                # 114 checagens (núcleo + render + jogo)
make run                 # 600 frames headless -> logs/frame.csv e logs/engine.log
./build/engine window 300   # janela real (ESC fecha), com CSV de frame
./build/engine window sprites 10000 60   # demonstração do batch (--naive compara)
./build/engine game                  # o P1: Pong jogável (ESC fecha)
./build/engine game --headless 6000 --to-end   # partida inteira, resultado determinístico
./build/engine crash     # prova o handler de crash: logs/crash.log com backtrace
```

Dependências de SDL3/GL foram extraídas de `.deb` em `~/opt/engine-deps` (sem root, aprovado em 21/11). Desfazer: `rm -rf ~/opt/engine-deps`. O `Makefile` detecta esse prefixo sozinho.

## Build oficial (cmake 3.31.8, desde 21/11)

```sh
export PATH=$HOME/opt/engine-deps/cmake/bin:$PATH
export CMAKE_PREFIX_PATH=$HOME/opt/engine-deps/usr
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_BUILD_RPATH=$HOME/opt/engine-deps/usr/lib/x86_64-linux-gnu
cmake --build build -j4
./build/engine_tests          # 38/38
./build/engine 600            # headless: 600 frames, 600 ticks, 0 descartados
```

Medido em 21/11: configure e build ok, **38/38** testes, headless 600/600/0 e janela
1280×720 em **GL 4.6 Core** com o pixel `20,23,31,255`. Esta máquina tem o runtime do
Mesa (`libGL.so.1`) e não o symlink de dev, então o `CMakeLists.txt` linka
`-l:libGL.so.1` nesse caso; com `libgl-dev` de verdade, `find_package(OpenGL)` assume.

Windows: Visual Studio 2022 + vcpkg (`sdl3`, `glm`). **A janela só é verificável no Windows** — CI não tem tela.

Windows: Visual Studio 2022 + vcpkg (`sdl3`, `glm`). **A janela só é verificável no Windows** — CI não tem tela.

## Números medidos (RelWithDebInfo, UHD 630 + Mesa 26.0.8, 21/11/2026)

| Medida | Valor |
|---|---|
| Frame vazio headless (min/avg/max) | **0,21 µs / 0,21 µs / 0,32 µs** (600 frames) |
| Frame com janela e vsync (min/avg/max) | **5,1 ms / 17,7 ms / 78,1 ms** (60 frames, 1280×720, GL 4.6 Core) |
| Pixel lido do framebuffer | `20,23,31,255` em (10,10) = cor de clear `0.08,0.09,0.12` |
| 6.000 frames | 6.000 ticks, **0 passos descartados**, max 5,46 µs |
| Teto do loop (3 s de trava, teto 5) | 5 passos executados, 175 descartados, sem espiral (teste `test_loop_cap`) |
| Arena | 100 mil alocações de 32 B em 8 MB, OOM devolve `nullptr` |
| Testes | **114/114** (M1 núcleo + render + jogo) |

| **10.000 sprites em 1 chamada** | **4,47 ms**/frame sem vsync (batch) x **70,87 ms** em 10.000 chamadas (`--naive`) — mesmos 776.216 px |

| **Jogo (Pong) na janela** | **1 chamada**, **16,72 ms**/frame, 237 sprites |
| Partida completa headless | 5 pontos em **5.049 ticks**, 1 chamada/frame |

## Editor (M3a)

```sh
./build/engine editor                                # dock, hierarquia, inspetor, play (F5), salvar (Ctrl+S)
./build/engine editor --frames 300 --play --probe    # verificacao automatica do play-in-editor
```

Medido em 21/11: **220/220** testes de lógica + **16/16** de GL; viewport do jogo em FBO
1280x720 com letterbox (1280x720 -> caixa 716x403, 1600x900 -> 896x504, proporção 16:9);
rotação de sprite provada por `glReadPixels` (1600 px com 90°); undo/redo com limite; cena de 6 entidades salva em `2230` bytes e recarregada
igual (JSON byte-identico no teste); play-in-editor com **300 ticks e 1 chamada** de desenho
por frame; painel do jogo 100% coberto (516.800 px de 760x680). ImGui 1.93.1 (docking)
vendorizado em `third_party/imgui`.

## Estrutura

| Pasta | O que tem |
|---|---|
| `src/core` | log, fatal/assert, arena, loop de passo fixo, profiler |
| `src/platform` | interface + backend `headless` + backend SDL3 |
| `src/render` | `IRenderer`, sprite batch, atlas, câmera 2D, cena demo, backend GL 4.6 e nulo |
| `tests` | 114 checagens (núcleo + render + jogo), sem framework externo |
| `src/game` | o Pong do P1: colisão AABB, placar em quads, IA com atraso, modos `game` / `--headless` |
| `third_party/glm` | glm 1.0.1 vendorizado (header-only) — não instala nada no sistema |

## Pendências do M1

Falta só o **CI no GitHub** (item 9, arquivo pronto) — o cmake fechou em 21/11.
