# engine

Engine de jogo própria em C++20 sobre OpenGL 4.6: renderer 2D, renderer 3D com shadow map, carregador glTF, editor com gizmo e undo, e o Pong jogável feito só com ela. As dependências externas são só bibliotecas vendorizadas em [`third_party/`](third_party) (SDL3 para janela, ImGui para o editor, glm e stb) — o resto é código deste repositório.

Versão em inglês para portfólio: [`PORTFOLIO.md`](PORTFOLIO.md). Checklist por marco em
[`docs/M1.md`](docs/M1.md), [`docs/M2.md`](docs/M2.md) e [`docs/M3.md`](docs/M3.md).

## Estado em 21/11/2026

| Camada | O que existe |
|---|---|
| Plataforma | janela SDL3 + **OpenGL 4.6 Core** (Mesa 26.0.8, Intel UHD 630), loop de passo fixo com teto, log, assert/crash com backtrace, arena allocator, input por ação |
| Render | `IRenderer` (GL 4.6 e nulo), sprite batch com ordenação por layer/textura, atlas PNG via `stb_image`, rotação de sprite, câmera 2D, alvo offscreen (FBO) com blit letterbox |
| 3D (M4/M5) | `Camera3D` com órbita, mesh com VAO/VBO, forward shading de uma luz direcional + ambiente, depth test, **shadow map 1024x1024 com PCF 3x3** e **carregador glTF mínimo** (`.gltf` com data URI e `.glb`) ([`docs/M4.md`](docs/M4.md)) |
| Jogo | Pong (P1): AABB, placar em 7 segmentos, IA com atraso de reação, modos janela e `--headless` |
| Editor | dock, hierarquia, inspetor, cena em JSON, gizmo de mover/girar/escalar com snap, undo/redo, multi-seleção, hot reload de cena e de atlas, play-in-editor |
| Instrumentação | `logs/frame.csv` (tick, render, frame, memória, draw calls, sprites), profiler de primitivas do driver |

## Compilar (cmake 3.31.8 em `~/opt/engine-deps`)

```sh
export PATH=$HOME/opt/engine-deps/cmake/bin:$PATH
export CMAKE_PREFIX_PATH=$HOME/opt/engine-deps/usr
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_BUILD_RPATH=$HOME/opt/engine-deps/usr/lib/x86_64-linux-gnu
cmake --build build -j4
```

As dependências (SDL3 3.4.2, headers de GL) foram **extraídas de `.deb` sem root** em
`~/opt/engine-deps` (aprovado pelo Felipe em 21/11). Desfazer: `rm -rf ~/opt/engine-deps`.
Esta máquina tem o runtime do Mesa (`libGL.so.1`) e não o symlink de dev, então o
`CMakeLists.txt` linka `-l:libGL.so.1`; com `libgl-dev` de verdade, `find_package(OpenGL)`
assume.

O `Makefile` faz o mesmo build sem cmake (`make`, `make test`, `make run`), mas escreve em
`build/` — o mesmo diretório do cmake, então não misture os dois sem `make clean`.

## Rodar

```sh
./build/engine_tests                     # suíte de lógica: 561 checagens
./build/engine_gl_tests                  # suíte de GL (FBO + glReadPixels): 208 checagens
./build/engine bench 200 --frames 40     # desempenho 3D em 1920x1080 (400 chamadas, 9,8 ms em 30/11/2026)
./build/engine bench 200 --frames 40 --instanced   # 2 chamadas, 2,7 ms
./build/engine 600                       # smoke headless: 600 frames, 600 ticks, 0 descartados
./build/engine window 300                # janela real (ESC fecha)
./build/engine window sprites 10000 60   # demo do batch (acrescente --naive para comparar)
./build/engine game                      # o Pong jogável (ESC fecha)
./build/engine game --headless 6000 --to-end      # partida inteira, resultado determinístico
./build/engine editor                    # o editor (ESC sai)
./build/engine editor --frames 120 --play --probe # verificação automática do play-in-editor
./build/engine demo                      # demo 3D jogável: WASD/setas (ESC sai)
./build/engine demo --headless 20000 --to-end      # bot joga e imprime o placar
./build/engine crash                     # prova o handler de crash
```

| Arquivo | O que tem |
|---|---|
| `logs/frame.csv` | uma linha por frame: `frame,tick_ms,render_ms,frame_ms,mem_kb,draw_calls,entities` (é a fonte dos números abaixo) |
| `logs/engine.log` | log com categoria e timestamp |
| `logs/crash.log` | backtrace quando algo aborta |

## O Pong (P1)

![Pong rodando](docs/img/pong.gif)

GIF de 2,5 s (62 quadros, 640x360, 49 KB) gravado pelo próprio render com
`--screenshot-seq` — sem gravador de tela. Números medidos nesta máquina
(Intel UHD 630, Mesa 26.0.8):

| Medida | Valor | Comando |
|---|---|---|
| Partida completa | **5x0 em 5049 ticks** (~84 s a 60 Hz) | `./build/engine game --headless 20000 --to-end` |
| Chamadas de desenho | **1 por quadro** | idem (log `chamadas/frame`) |
| Sprites por quadro | **237** | idem |
| Loop de lógica (sem GPU, Release) | 5049 ticks em **66 ms** | `time ./build/engine game --headless 20000 --to-end` |
| Binário jogável (Release, GL + editor) | **2.194.008 B** | `cmake -B build-rel-gl -DCMAKE_BUILD_TYPE=Release` |
| Binário do CI (Release, sem SDL3, só headless) | **783.048 B** | build do CI (`ci.yml`) |

![Demo 3D rodando](docs/img/demo.gif)

GIF de 31,7 s gerado pelo próprio render (529 quadros, 480x270, 2,9 MB) — sem gravador de
tela. Devlog com a decisão de cada marco: [`docs/DEVLOG.md`](docs/DEVLOG.md).

## Editor

```sh
./build/engine editor                              # cena assets/scenes/demo.json
./build/engine editor --scene /caminho/cena.json
./build/engine editor --size 1600x900               # tamanho da janela
./build/engine editor --frames 300 --play --probe   # play + sonda de pixel (falha se não houver sprite)
```

| Ação | Como |
|---|---|
| Girar / escalar / mover | gizmo nas teclas `1` (mover), `2` (girar, snap 15°), `3` (escalar); arrastar no painel "Jogo" |
| Grid snap | 10 unidades de mundo no mover, 1 unidade no escalar |
| Multi-seleção | `Shift`+clique no viewport ou na hierarquia |
| Apagar | `Delete` (apaga todas as selecionadas) |
| Desfazer / refazer | `Ctrl+Z` / `Ctrl+Y` (um arrasto = um passo; pilha de 64) |
| Play-in-editor | `F5`; `Esc` sai. No play há **autoplay** (bot) ou teclado (setas / W-S) quando desmarcado |
| Salvar | `Ctrl+S` → JSON da cena em `assets/scenes/demo.json` |
| Hot reload | editar a cena JSON ou trocar `assets/atlas.png` em disco atualiza a tela sem reiniciar |
| Ver em 3D | tecla `4` (cubo girando, plano, luz direcional); `--3d` na linha de comando. Sem sombra e sem glTF ainda |

O play roda num FBO de **1280x720** e o painel recebe um blit letterbox, então redimensionar
a janela não distorce. No editor, o painel do jogo mostra a cena (edição) ou o Pong (play).

## Números medidos

Atual, **medido em 30/11/2026** (Release, Intel UHD 630, mediana de 5 execuções fora da tela, com
outros serviços rodando na máquina):

| Medida | Valor |
|---|---|
| Suíte de lógica | **561/561** |
| Suíte de GL (precisa de display) | **208/208** |
| Demo 1920x1080 | **16 chamadas, 5,8 ms (173 fps)**, faixa de 171 a 180 fps |
| Demo 1280x720 | **5,1 ms (196 fps)** |
| `bench` 1080p, 200 objetos | **400 chamadas, 9,8 ms (102 fps)**; instanciado **2 chamadas, 5,5 ms (181 fps)** |

### Histórico: medido em 21/11/2026

RelWithDebInfo, g++ 15.2, Intel UHD 630 + Mesa 26.0.8, 21/11/2026. Todos saíram de execução
nesta máquina; o que veio de teste está marcado no `docs/`.

| Medida | Valor |
|---|---|
| Suíte de lógica | **507/507** |
| Suíte de GL (precisa de display) | **201/201** |
| Partida completa headless (`--to-end`) | **5x0 em 5.049 ticks** (1 chamada de desenho/frame) |
| Batch: 10.000 sprites | **1 chamada / 4,47 ms** por frame sem vsync; **10.000 chamadas / 70,87 ms** com `--naive` (mesmos 776.216 px) |
| Pong no editor (play, 1280x720) | **9.335 px de sprite** (3,24% da caixa), **1 chamada**, mundo **1,121 ms**, blit 0,007 ms, frame 16,171 ms (vsync) |
| Editor em edição (1280x720) | 3 chamadas sem seleção, 4 com destaque; 21.517 px de sprite |
| Caixa do jogo (letterbox) | 1280x720 → **716x403** (1,7767); 1600x900 → **896x504** (1,7778); alvo 16:9 = 1,7778 |
| Rotação de sprite (FBO 200x100) | 90° → **1.600 px**; 45° → **1.638 px**, caixa 70x70 (era 80x20) |
| Editor 3D (`--3d`) | 96.342 px de conteúdo, **6 chamadas** (3 cor + 3 sombra), mundo **2,278 ms** contra 1,225 ms no 2D |
| Sombra direcional | **768 px escurecidos, 0 clareados**, maior queda de **423 níveis** (`189,189,189` → `48,48,48`); +0,68 ms/frame |
| 3D em 1080p (`bench`, `glFinish`) | 200 objetos por objeto = **400 chamadas / 4,826 ms (207 fps)**; instanciado = **2 chamadas / 2,656 ms (377 fps)**; 1.000 instanciados = 3,398 ms |
| Instancing / material / transparência | 400 → **2 chamadas** com os mesmos 8.736 px; 3 cubos com pixels `191,10,10` / `10,191,10` / `10,10,191`; `alpha 0.5` mistura (azul 51 x 10 do opaco); segunda luz clareia **1.156 px**, 0 escurece |
| glTF (M5) | hierarquia pai/filho: origem do filho em (1,7321, 0, -1) e caixa na imagem 70x56 em (168,62) contra 168,5..238 esperado; textura 2x2 nos 4 quadrantes: `172,22,22` / `22,149,45` / `30,60,172` / `179,164,30` |
| glTF | `cubo.gltf`/`cubo.glb` (24 vértices), `dois-meshes.gltf` (**3 meshes, 4 primitivas, 96 vértices**, câmera 45° e luz do arquivo) e `externo.gltf` + `externo.bin` com **diferença zero** contra o embutido; cores do arquivo conferidas na imagem: `175,23,23` e `23,42,181` |
| Depth test (FBO 320x180) | centro `rgb=29,40,116` (cubo da frente, azul) com o de trás desenhado depois; lado `rgb=29,116,40` (verde, sem oclusão) |
| Cena padrão | 6 entidades, JSON de **2.230 bytes**, recarregada byte-idêntica (teste) |
| Frame vazio headless (M1) | 0,21 µs de média (600 frames) |
| Loop com 3 s de trava, teto 5 (M1) | 5 passos executados, 175 descartados, sem espiral |
| Arena (M1) | 100 mil alocações de 32 B em 8 MB, OOM devolve `nullptr` |

A sonda de pixel do editor mede **duas coisas**: a caixa do blit e os pixels de sprite
(que diferem do clear do jogo). Cena vazia dá caixa > 0 e **zero** sprite — e aí o
`--probe` sai com código 1, de propósito: contar caixa não prova desenho.

## Estrutura

| Pasta | O que tem |
|---|---|
| `src/core` | log, fatal/assert, arena, loop de passo fixo, profiler, input por ação |
| `src/platform` | interface `IPlatform` + backend headless + backend SDL3 |
| `src/render` | `IRenderer`, sprite batch, atlas, `stb_image`, câmera 2D/3D, mesh, glTF, fonte 5x7, backend GL 4.6 e nulo |
| `src/game` | Pong: lógica pura, render, 7 segmentos, modo jogo |
| `src/scene` | cena do editor (entidade + componentes) e JSON com `version` |
| `src/editor` | estado do editor, undo, sonda de pixel e app SDL3/ImGui |
| `assets` | `atlas.png` (gerado por `tools/gen_atlas.py`) e `scenes/demo.json` |
| `tests` | `run_tests.cpp` (lógica, sem framework) e `gl_tests.cpp` (FBO + `glReadPixels`) |
| `assets/models` | `cubo.gltf`, `cubo.glb`, `dois-meshes.gltf`, `embutido.gltf`, `externo.gltf` + `externo.bin`, `hierarquia.gltf`, `texturizado.gltf` + `textura-2x2.png` (gerados por `tools/gen_gltf*.py`) |
| `third_party` | glm, stb_image, ImGui 1.93.1 (docking), nlohmann/json 3.11.3 — vendorizados, sem instalar nada |

## Limites conhecidos

- **Sem repositório remoto**: nada foi para o GitHub (decisão do Felipe), então o CI do
  GitHub Actions (`.github/workflows/ci.yml`) está escrito e não roda.
- **Windows não testado**: o build de lá (VS 2022 + vcpkg) está documentado, não executado.
- Gizmo de escala é **uniforme** (não por eixo) e o snap do girar é fixo em 15°.
- 3D é mínimo: uma luz com sombra PCF 3x3, sem cascata; sem material/textura/transparência
  em 3D; glTF desenha todos os meshes/primitivas (com `.bin` externo e cor por material),
  com hierarquia de nós composta (translação + quaternion + escala) e textura por material
  (`baseColorTexture` × `baseColorFactor`), mas sem skin, animação, PBR completo ou pose de câmera.
  O critério "1080p com 200+ draw calls" do plano **não** foi medido (a cena 3D tem 6 chamadas).
- Id de entidade é reciclado **sem geração no handle**: id não serve como referência entre
  sessões (a seleção é limpa no apagar e o undo trabalha com o JSON da cena).
- O play-in-editor **não escreve** na cena; o stop restaura o estado de antes do play.
- Alto DPI: o retângulo do ImGui é convertido para pixels, mas só foi exercitado com escala 1.
