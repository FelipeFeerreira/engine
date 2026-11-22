# Devlog — small 3D engine in C++20

Milestone log, one section per milestone. Every number here was produced by a command in
this repository on the machine described at the bottom; the command is quoted next to it.

## What it is

A game engine written from scratch: SDL3 for windowing and input, OpenGL 4.6 Core for
rendering (2D sprite batch and 3D meshes with a directional shadow map), Dear ImGui for the
editor, JSON for scenes, and a minimal glTF 2.0 loader. Two things run on it: a Pong and a
3D collect-the-cubes demo. No engine, font, model or library was downloaded — glm,
stb_image, ImGui and nlohmann/json are vendored in `third_party/`.

## M1 — platform (12–16 h budget, done in ~1 day of work)

Windowing behind an `IPlatform` interface (headless and SDL3 backends), fixed 60 Hz timestep
with a step cap, logging with categories, assert/crash handler with backtrace, arena
allocator, action-based input with a file map, and a profiler writing one CSV row per frame.
Decision: fixed timestep with a cap of 5 steps, so a 3 s stall produces 5 steps and 175
dropped instead of a death spiral (`./build/engine_tests`, case `test_loop_cap`).

## M2 — renderer 2D

`IRenderer` seam (GL 4.6 and a null backend), sprite batch sorted by layer/texture, PNG
atlas through stb_image, 2D camera, vertex rotation on the CPU. Decision: no OpenGL types
above the backend file, so a Vulkan backend stays additive.
Measured: 10k sprites in **1 draw call, 4.47 ms/frame** against **10,000 calls, 70.87 ms**
with `--naive`, same 776,216 px (`./build/engine window sprites 10000 60`, and `--naive`).

## M3 — editor

Docking UI, hierarchy, inspector, scene as JSON with `version` (save → load → save is
byte-identical), translate/rotate/scale gizmo with grid snap, undo/redo as 64 JSON snapshots,
multi-select, hot reload of scene and atlas, play-in-editor. The game viewport runs in an FBO
at 1280x720 and is blitted with a 16:9 letterbox.
Decision: undo stores whole-scene snapshots instead of invertible commands — one drag is one
`Ctrl+Z`, and no per-widget inverse code to maintain.
Measured: same scene 1280x720 → box **716x403** (1.7767) and 1600x900 → **896x504** (1.7778)
(`./build/engine editor --size 1280x720 --frames 90 --probe`).

## M4 — 3D

Camera 3D with orbit, mesh with VAO/VBO, forward shading (one directional light + ambient),
depth test, then a 1024x1024 shadow map with PCF 3x3, then instancing, per-object material
with alpha and back-to-front ordering, and a glTF loader that grew to several meshes and
primitives, external `.bin`, node hierarchy and textures.
Measured: shadow A/B on the same pixels — **768 px darkened, 0 brightened**, max drop 423
levels (`./build/engine_gl_tests`); 1080p with 200 objects = **400 draw calls, 5.25 ms/frame
(190 fps)**, shadow off = 200 calls, 2.09 ms (`./build/engine bench 200 --frames 40`, and
`--no-shadow`).

## M5 — asset pipeline and text

glTF hierarchy (`translation + quaternion + scale` composed to the root), `TEXCOORD_0`,
`baseColorFactor` × `baseColorTexture`. The hierarchy sample puts the child origin at
**(1.7321, 0, −1.0)** and lands on screen at 70x56 px in (168,62) against 168.5..238.0
expected from projecting the corners. Text is a 5x7 bitmap font embedded in code, with a
48x48 atlas generated at runtime.
Measured: two lines of HUD in **1 draw call, 21 sprites**, and HUD cost **0.008 ms/frame**
(`./build/engine_gl_tests`, `./build/engine demo --headless 20000 --to-end`).

## M5.2 — skinning and animation

`skins[]` with joints and inverse bind matrices, `JOINTS_0`/`WEIGHTS_0` (four influences,
weights normalised at deform time), and `animations[]` with channels/samplers (LINEAR with
slerp for rotations, STEP), time in seconds, looping on the longest input.
Decision: deform on the **CPU** — the model is small and the test can compare the result with
a hand computation; GPU skinning is a declared optimisation.
Measured: fingertip vertex (2, -0.25) becomes **(1.2500, 1.0000)** at 90° and the same vertex
**without skin** would be (2.0000, -0.2500) (`./build/engine_tests`); silhouette **2.304 px /
96x24** at rest against **1.752 px / 66x61** at 90°, 2.120 px changed (`./build/engine_gl_tests`).

## M5.3 — PBR and normal maps

`metallicRoughnessTexture` (G roughness, B metallic) and `normalTexture` with tangents: the
loader reads `TANGENT` when the file has it and otherwise computes tangents from UVs on the
CPU. Shader is GGX + Smith/Schlick + Schlick Fresnel, single-scatter, one directional light
plus the diffuse fill, no IBL and no tone mapping.
Measured against a hand computation of the same math: metal 0 / roughness 0.3 expects **234**
and renders **234**; metal 1 / roughness 0.8 expects **50** and renders **50**; a 45-degree
normal map expects **111** and renders **111**; roughness 0.2 gives **255** against **135** for
0.9 (`./build/engine_gl_tests`). The integration bug that pixel test caught: the new material
block was not applied, so glTF materials came out white (191,191,191) instead of their colour.

## M5.4 — gamma, tone mapping

The working target became **RGBA16F** (linear HDR) and a full-screen present pass applies
**exposure → ACES (Narkowicz) → exact sRGB transfer**. Colour textures are stored as
`GL_SRGB8_ALPHA8` (base, emissive) while data textures stay `GL_RGBA8` (metallicRoughness,
normal).
Measured: 0.50 linear → **188**, 0.18 → **118**, 1.00 → **255**, all with difference 0 from
the transfer function; double gamma would give 223 and the test rejects it. 8.0 linear at
exposure 0.15 clips to **255** without tone mapping and compresses to **236** with ACES while
2.0 gives **177** (`./build/engine_gl_tests`).
Cost, measured: the PBR shader alone took the 1080p bench from 3.920 ms to 4.297 ms (**+9.6%**),
and the present pass costs **+6.5 ms** at 1080p (10.937 ms with it, 4.435 ms with
`ENGINE_SEM_APRESENTAR=1`) — still 91 fps, but it is the most expensive thing in the frame now.

## M5.5 — calibrating the image

Correct math, wrong picture: exposure 1.0 with a constant 0.22 diffuse ambient washed the
colours out (mean HSV saturation fell from 83 to 51 on the OpenCV scale). Calibration:
ambient **0.22 → 0.03**, exposure **0.80** in the demo and **0.85** in the editor, a graded sky
(8 bands) and more saturated scene colours; the HUD moved to a pass **after** tone mapping so
white stays 255.
Measured (mean luma / stddev / saturation OpenCV / clipping): before 60.3 / 41.5 / 83.5 / 0.80%;
first tone-mapped pass 140.0 / 51.5 / **51.3** / 0.00%; now demo 115.2 / **42.3** / 80.6 / 0.80%
(HUD only, scene 0.00%) and editor 93.9 / **47.0** / 82.6 / 0.00%
(`python3 tools/medir_imagem.py docs/img/demo-tonemap.png docs/img/pbr.png`). The demo's
standard deviation is 2.7 short of 45: its frame is dominated by two large uniform areas, so
that column is the one sacrificed — a scene change, not a calibration, would fix it.

## M5.6 — the showcase scene

A generated glTF (`tools/gen_vitrine.py`) with a **tiled floor** (256x256 tile texture plus a
normal map, UVs 0..8) and **8 props / 6 materials** (brushed metal, warm concrete, emissive,
normal-mapped block, blue metal), two stacked and two tilted, rendered in the editor from a
fixed portfolio camera (target 0/0.8/0, distance 7.2, yaw 35, pitch 24, fov 60).
Measured: shadow edge transition pixels **148 with 1 tap against 157 with PCF 3x3 (9 taps)**;
suites **557/557** and **201/201**; bench 1080p **10.747 ms (93 fps)** with the present pass and
**4.450 ms (225 fps)** without. The showcase image misses the stddev target (37.7 against 45):
the floor is more than 60% of the pixels and every prop sits in the same mid-tone band, so the
histogram has nothing to spread — and the coloured floor needed for saturation is exactly what
flattens the variance. Scene design, not calibration, is the remaining work.

## M6 — the playable demo

Level with a floor, five obstacle boxes and six collectibles, player with AABB collision and
level bounds, camera following with a damped target, HUD (collected/total, time, controls),
title and end screens, and a deterministic bot for headless runs. Screenshots are written by
the engine itself: a PNG encoder (stored deflate, no zlib headers on this machine) and a GIF
encoder (GIF89a, own LZW, fixed 3-3-2 palette).
Measured: bot collects **6 of 6 in 499 ticks (8.3 s)**; demo **15 draw calls, 3.31 ms/frame
(302 fps) at 1280x720** and **5.20 ms (192 fps) at 1920x1080**, offscreen with `glFinish`
(`./build/engine demo --headless 20000 --to-end`, `--size 1920x1080`).

The animation [`img/demo.gif`](img/demo.gif) is 480x270, **529 frames at 6/100 s each =
31.7 s, 3.084.102 bytes**, written by the engine's own GIF89a encoder (own LZW, fixed 3-3-2
palette) from the rendered frames — no screen recorder
(`./build/engine demo --headless 300 --to-end --size 480x270 --gif docs/img/demo.gif --fps 15`).

## Suites

| Suite | Count | Command |
|---|---|---|
| Logic (no GPU) | **507** | `./build/engine_tests` |
| GL (FBO + `glReadPixels`) | **132** | `./build/engine_gl_tests` |

## What is not there, and why

| Not there | Why |
|---|---|
| Skinning, animation, morph targets | Out of the milestone budget; the loader rejects them with a message instead of drawing wrong. |
| Full PBR | Only `baseColorFactor` × `baseColorTexture`; metallic/roughness, normal map and emissive would need a material system and more shader variants. |
| Cascaded shadows, more than one light | One directional light with PCF 3x3 was the agreed scope; cascades are a project of their own. |
| Transparency per triangle | Objects are sorted, triangles are not; per-triangle sorting needs a different render path. |
| Physics beyond AABB | The demo is a plane game: no gravity, no jump, no rotating obstacles. |
| Audio | Deferred by the team; nothing in the engine plays sound yet. |
| Font scaling and accents | A 5x7 ASCII bitmap; accents would need a bigger glyph set and a real text layout. |
| Window presentation timing | 1080p numbers are offscreen (`glFinish`); this Wayland desktop cannot automate windowed presentation or screen recording. |
| GitHub remote | The repository is local; publishing is the owner's decision, not a technical gap. |

Machine: Ubuntu 26.04, Intel UHD 630 (integrated), Mesa 26.0.8, g++ 15.2.0, `RelWithDebInfo`.

## M5.7 — Sky, penumbra and the exposure pass (21/11)

The sky was drawing eight quads that read as white slabs; it is now one full-screen
triangle with a continuous gradient, no depth test or write, drawn before the 3D pass.
The largest jump between neighbouring scanlines in the sky area fell from **174 to 1**.

Darkening the gradient top (0.42/0.62/0.86 -> 0.20/0.30/0.45) cost the calibrated
exposure, so the defaults moved to **0.70** (demo) and **1.05** (editor). Measured on the
generated images: showcase scene mean **114.1**, stdev 56.9, saturation 99.4, clipping 0%;
demo mean **122.3**, stdev 35.6, saturation 83.9, clipping 0.8% (HUD text only).

The PCF loop was a fixed -8..8 square with a `continue` (289 texels every sample); it is
now two nested loops bounded by the radius, with `set_luz_ortho()` and
`ENGINE_SHADOW_MAPA` exposed for measurement. Isolated penumbra test, ortho +-8, texel
0.0078: **1 tap = 0.00 px**, 9 taps radius 1 = **0.75 px**, radius 3 = **2.21 px**,
radius 8 = **8.91 px** — **11.93x** over radius 1. At radius 8 the 17x17 window covers
most of the blob, so that width is an upper bound.

Shadow map stays at **2048**: at 400 draw calls in 1080p the medians are 10.69 ms (1024),
11.05 ms (2048) and 11.94 ms (4096), so 2048 buys quality for ~3% over 1024.

Suites: **557** logic, **208** GL. Demo 6/6 in 499 ticks, Pong 5x0.

The skinned character had an inverted index buffer: all four triangles carried a geometric
normal of **-z** against a declared **+z** (dot -0.75 to -0.25). The generator now emits
`[0,3,1, 0,2,3, 2,5,3, 2,4,5]`, and a new test fails on the old order (**4 of 4 triangles
inverted, min dot -1.000**) and passes on the new one (0 of 4, min dot 1.000).

An earlier reading of "0.78 world units instead of 2.7" was wrong: framed on its own the
character occupies **324x177 px** at 1280x720, which matches its 2.7x1.35 world size in
that camera; in the showcase shot it is ~91 px wide because the scene camera sits farther
back. Framing, not scale. Fixing the winding changed **zero pixels** of the rendered
image, so culling was not what hid the ribbon.
