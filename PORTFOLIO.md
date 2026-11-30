# engine — small 3D game engine in C++20

A from-scratch game engine: SDL3 windowing, an OpenGL 4.6 Core renderer (2D sprite batch +
3D meshes with a directional shadow map), a Dear ImGui editor (scene JSON, gizmo, undo,
hot reload) and two playable things built on it — a Pong and a small 3D collect-the-cubes
demo. Everything is vendored or written here; no engine and no assets were downloaded.

Every number below comes from a command in this repo, run on the machine described at the
bottom. Nothing here is estimated. Test suites and frame timings were re-measured on
**30 Nov 2026** (release build, median of 5 runs; the machine was running other services, so
timings are noisy). The image calibration row is an earlier measurement, not re-run.

## Measured numbers

| Measurement | Value | Command |
|---|---|---|
| Logic suite (no GPU) | **561/561** (30 Nov 2026) | `./build/engine_tests` |
| GL suite (FBO + `glReadPixels`) | **208/208** (30 Nov 2026) | `./build/engine_gl_tests` |
| Gamma (linear → sRGB) | 0.50 → **188**, 0.18 → **118**, 1.00 → **255**, difference 0 each | `./build/engine_gl_tests` |
| Tone mapping (ACES) | 8.0 linear at exposure 0.15: **255** without, **236** with; 2.0 gives **177** | `./build/engine_gl_tests` |
| Image calibration (mean luma / stddev / saturation / clipping) | demo **115 / 42 / 81 / 0.8% (HUD only)**, editor **94 / 47 / 83 / 0%** | `python3 tools/medir_imagem.py docs/img/demo-tonemap.png docs/img/pbr.png` |
| PBR vs hand computation (GGX) | metal 0/rough 0.3: expected **234**, measured **234**; metal 1/rough 0.8: expected **50**, measured **50** | `./build/engine_gl_tests` |
| Normal map and roughness attenuation | 45-degree normal: expected **111**, measured **111**; roughness 0.2 → **255**, 0.9 → **135** | `./build/engine_gl_tests` |
| 3D bench, 1920x1080, 200 objects, one draw each | **400 draw calls, 9.8 ms/frame (102 fps)**, range 81–120 fps; present pass off: **10.4 ms (96 fps)** | `./build/engine bench 200 --frames 40` (and `ENGINE_SEM_APRESENTAR=1`) |
| Same scene, instanced | **2 draw calls, 5.5 ms/frame (181 fps)** | `./build/engine bench 200 --frames 40 --instanced` |
| Directional shadow map cost (same bench, shadow off) | 200 calls, **7.8 ms** → shadow ≈ **+2.0 ms** (within run-to-run noise) | `./build/engine bench 200 --frames 40 --no-shadow` |
| Demo, 1280x720, offscreen | **16 draw calls, 5.1 ms/frame (196 fps)** | `./build/engine demo --headless 20000 --to-end` |
| Demo, 1920x1080, offscreen | 16 draw calls, **5.8 ms/frame (173 fps)**, range 171–180 fps | `./build/engine demo --headless 20000 --to-end --size 1920x1080` |
| Demo rule check (deterministic bot) | collects **6 of 6 items in 499 ticks (8.3 s)** | `./build/engine demo --headless 20000 --to-end` |
| Pong, deterministic match | **5x0 in 5049 ticks** | `./build/engine game --headless 20000 --to-end` |
| Shadow correctness (pixel A/B) | **768 px darkened, 0 brightened**, max drop 423 levels | `./build/engine_gl_tests` |

Timing uses `glFinish()` after each frame submitted to an offscreen framebuffer, so GPU work
is included but window presentation is not. A window run is vsync-limited instead.

## The demo

```sh
./build/engine demo                      # window: title screen, WASD/arrows, HUD, end screen
./build/engine demo --headless 20000 --to-end   # bot plays, prints the score and exits
```

Controls: **WASD / arrow keys** to move, **Enter or Space** to start and to play again,
**Esc** to quit. Touch a cube to collect it; the run ends when all six are collected.

## Screenshots

Rendered by the engine itself (`--screenshot`, PNG written by the engine's own encoder),
because this desktop cannot capture the screen.

| Image | Size |
|---|---|
| [Demo, playing with HUD](docs/img/demo-jogando.png) — 960x540 | 2.074.363 bytes |
| [Title screen](docs/img/demo-inicio.png) — 960x540 | 2.074.363 bytes |
| [End screen with the score](docs/img/demo-fim.png) — 960x540 | 2.074.363 bytes |
| [Editor 3D with the textured glTF model](docs/img/editor-3d.png) — 1280x720 | 3.687.468 bytes |
| [PBR cube (metallic-roughness + normal map)](docs/img/pbr.png) — 1280x720 | 3.687.468 bytes |
| [Demo with gamma and tone mapping](docs/img/demo-tonemap.png) — 960x540 | 2.074.363 bytes |
| [Showcase scene in the editor](docs/img/vitrine.png) — 1280x720 | 3.687.468 bytes |
| Shadow penumbra by PCF radius | 0.00 px at 1 tap, 2.21 px at radius 3, **8.91 px at radius 8 (11.93x)** |
| [`docs/img/demo.gif`](docs/img/demo.gif) — 480x270, 529 frames, 31.7 s | 3.689.749 bytes |

The PNG encoder uses uncompressed deflate blocks (valid PNG, larger file) because the
machine has the zlib runtime but not its development headers.

## What it does

- **Materials**: glTF PBR metallic-roughness (`baseColorTexture`, `metallicRoughnessTexture`,
  `normalTexture` with tangents from UVs, `emissiveFactor`), GGX + Smith + Schlick Fresnel,
  single-scatter, one directional shadow-casting light plus a diffuse fill; linear HDR
  (RGBA16F) pipeline with exposure, ACES tone mapping, exact sRGB output, and the HUD drawn
  after tone mapping in display space.
- **Rendering**: sprite batch with layer/texture sorting, atlas textures, sprite rotation,
  camera 2D; 3D meshes (VAO/VBO), instancing (matrix + colour + texture per instance),
  directional light with a 1024x1024 PCF 3x3 shadow map, per-object material colour and
  alpha with back-to-front ordering, offscreen FBO with a 16:9 letterbox blit.
- **glTF 2.0**: embedded data URIs and external `.bin`, several meshes and primitives,
  node hierarchy (translation + quaternion + scale composed to the root), `TEXCOORD_0`,
  `baseColorFactor` x `baseColorTexture`, file camera (perspective) and a directional light.
- **Editor**: ImGui docking, hierarchy, inspector, JSON scene with version and byte-identical
  round-trip, translate/rotate/scale gizmo with grid snap, undo/redo (64 steps), multi-select,
  hot reload of scene and atlas, play-in-editor.
- **Diagnostics**: `logs/frame.csv` (tick/render/frame ms, draw calls, sprites), driver-side
  primitive counter, pixel probe that counts content instead of background.

## Honest limits

No skinning, no animation, no morph targets. PBR is reduced to `baseColorFactor` x
`baseColorTexture` (no metallic/roughness, normal map, emissive or occlusion). Shadows are
one directional light with PCF 3x3, no cascades. Transparency is per object, not per
triangle, and transparent objects do not cast shadows. The physics is AABB collision on a
plane (no gravity, no jump, no rotating obstacles). The demo bot is greedy with a
side-step, not pathfinding. There is no audio, no on-screen menu beyond the two text
screens, no font scaling or accents (a 5x7 ASCII bitmap font), and the editor does not show
a node tree. 1080p timing is offscreen: windowed presentation is not automated on this
Wayland desktop. The repository is local only — a GitHub remote is a pending decision.

Machine: Ubuntu 26.04, Intel UHD 630 (integrated), Mesa 26.0.8, g++ 15.2, `RelWithDebInfo`.
