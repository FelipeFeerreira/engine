// Entry point. Modos:
//   ./build/engine [frames]                 -> smoke headless do M1 (loop, arena, CSV)
//   ./build/engine sprites N [frames]       -> headless com cena: N sprites, sem GPU
//   ./build/engine window [frames]          -> janela + GL 4.6, só limpa (prova do M1)
//   ./build/engine window sprites N [frames]-> janela + GL, desenha N sprites
//   ./build/engine crash                    -> prova o handler de crash
// Flags: --naive (1 chamada de desenho por sprite, para o A/B do batch)
//        --vsync-off (mede frame sem o teto de 16,6 ms)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/arena.h"
#include "core/fatal.h"
#include "core/log.h"
#include "core/loop.h"
#include "core/profiler.h"
#include "platform/platform.h"
#include "bench/bench.h"
#include "demo/run.h"
#include "editor/editor.h"
#include "game/run.h"
#include "render/IRenderer.h"
#include "render/demo_scene.h"

namespace {

// Cor de clear do M1 (0.08,0.09,0.12 -> lida como 20,23,31,255).
const eng::Color kClearColor{0.08f, 0.09f, 0.12f, 1.0f};

struct Args {
    bool janela = false;
    bool game = false;
    bool editor = false;
    bool bench = false;
    bool demo = false;
    std::string screenshot;
    std::string editor_modelo = "assets/models/dois-meshes.gltf";
    float exposicao = 0.70f;  // demo (céu escuro de M5/6b)
    std::string screenshot_seq;
    std::string gif_path;
    int gif_fps = 15;
    int shot = 0;
    bool demo_finish = false;
    int demo_w = 1280;
    int demo_h = 720;
    int bench_objetos = 200;
    int bench_frames = 60;
    int bench_w = 1920;
    int bench_h = 1080;
    bool bench_instanciado = false;
    bool bench_sombra = true;
    int editor_frames = 0;
    bool editor_play = false;
    bool editor_save = false;
    bool editor_probe = false;
    bool editor_3d = false;
    std::string editor_scene = "assets/scenes/demo.json";
    int editor_w = 1400;
    int editor_h = 860;
    bool game_headless = false;
    bool game_to_end = false;
    long long game_ticks = 600;
    bool cena = false;
    bool naive = false;
    bool vsync = true;
    bool provar_crash = false;
    bool frames_explicito = false;
    int frames = 600;
    int sprites = 0;
};

Args parse_args(int argc, char** argv) {
    Args a;
    bool esperando_sprites = false;
    bool esperando_ticks = false;
    for (int i = 1; i < argc; ++i) {
        const char* t = argv[i];
        if (std::strcmp(t, "window") == 0) {
            a.janela = true;
        } else if (std::strcmp(t, "sprites") == 0) {
            a.cena = true;
            esperando_sprites = true;
        } else if (std::strcmp(t, "crash") == 0) {
            a.provar_crash = true;
        } else if (std::strcmp(t, "--naive") == 0) {
            a.naive = true;
        } else if (std::strcmp(t, "--vsync-off") == 0) {
            a.vsync = false;
        } else if (std::strcmp(t, "game") == 0) {
            a.game = true;
        } else if (std::strcmp(t, "editor") == 0) {
            a.editor = true;
        } else if (std::strcmp(t, "demo") == 0) {
            a.demo = true;
        } else if (std::strcmp(t, "--screenshot") == 0 && i + 1 < argc) {
            a.screenshot = argv[++i];
        } else if (std::strcmp(t, "--exposicao") == 0 && i + 1 < argc) {
            a.exposicao = static_cast<float>(std::atof(argv[++i]));
        } else if (std::strcmp(t, "--modelo") == 0 && i + 1 < argc) {
            a.editor_modelo = argv[++i];
        } else if (std::strcmp(t, "--screenshot-seq") == 0 && i + 1 < argc) {
            a.screenshot_seq = argv[++i];
        } else if (std::strcmp(t, "--gif") == 0 && i + 1 < argc) {
            a.gif_path = argv[++i];
        } else if (std::strcmp(t, "--fps") == 0 && i + 1 < argc) {
            a.gif_fps = std::atoi(argv[++i]);
            if (a.gif_fps <= 0) a.gif_fps = 15;
        } else if (std::strcmp(t, "--shot") == 0 && i + 1 < argc) {
            const std::string modo = argv[++i];
            if (modo == "intro") a.shot = 1;
            else if (modo == "meio") a.shot = 2;
            else if (modo == "fim") a.shot = 3;
        } else if (std::strcmp(t, "--finish") == 0) {
            a.demo_finish = true;
        } else if (std::strcmp(t, "bench") == 0) {
            a.bench = true;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
                a.bench_objetos = std::atoi(argv[++i]);
            }
        } else if (std::strcmp(t, "--instanced") == 0) {
            a.bench_instanciado = true;
        } else if (std::strcmp(t, "--no-shadow") == 0) {
            a.bench_sombra = false;
        } else if (std::strcmp(t, "--play") == 0) {
            a.editor_play = true;
        } else if (std::strcmp(t, "--save-on-exit") == 0) {
            a.editor_save = true;
        } else if (std::strcmp(t, "--probe") == 0) {
            a.editor_probe = true;
        } else if (std::strcmp(t, "--3d") == 0) {
            a.editor_3d = true;
        } else if (std::strcmp(t, "--size") == 0 && i + 1 < argc) {
            int lw = 0, lh = 0;
            if (std::sscanf(argv[++i], "%dx%d", &lw, &lh) == 2 && lw >= 160 && lh >= 90) {
                a.editor_w = lw;
                a.editor_h = lh;
                a.bench_w = lw;
                a.bench_h = lh;
                a.demo_w = lw;
                a.demo_h = lh;
            }
        } else if (std::strcmp(t, "--scene") == 0 && i + 1 < argc) {
            a.editor_scene = argv[++i];
        } else if (std::strcmp(t, "--frames") == 0 && i + 1 < argc) {
            a.editor_frames = std::atoi(argv[++i]);
            a.bench_frames = a.editor_frames;
        } else if (std::strcmp(t, "--headless") == 0) {
            a.game_headless = true;
            esperando_ticks = true;
        } else if (std::strcmp(t, "--to-end") == 0) {
            a.game_to_end = true;
        } else if (t[0] >= '0' && t[0] <= '9') {
            const int n = std::atoi(t);
            if (esperando_ticks) {
                a.game_ticks = n > 0 ? n : 600;
                esperando_ticks = false;
            } else if (esperando_sprites) {
                a.sprites = n;
                esperando_sprites = false;
            } else {
                a.frames = n;
                a.frames_explicito = true;
            }
        } else {
            std::fprintf(stderr, "argumento ignorado: %s\n", t);
        }
    }
    if (a.cena && a.sprites <= 0) a.sprites = 1000;
    if (!a.frames_explicito) a.frames = a.janela ? 180 : 600;
    if (a.frames <= 0) a.frames = a.janela ? 180 : 600;
    return a;
}

// Quantos pixels do framebuffer saíram da cor de clear: prova que o sprite chegou na
// tela, e não só que a chamada de desenho foi emitida.
long long count_covered_pixels(eng::IRenderer& r, int w, int h) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4, 0);
    if (!r.read_region(0, 0, w, h, px.data())) return -1;
    const int cr = static_cast<int>(kClearColor.r * 255.0f + 0.5f);
    const int cg = static_cast<int>(kClearColor.g * 255.0f + 0.5f);
    const int cb = static_cast<int>(kClearColor.b * 255.0f + 0.5f);
    long long n = 0;
    for (std::size_t i = 0; i < px.size(); i += 4) {
        const int dr = std::abs(static_cast<int>(px[i + 0]) - cr);
        const int dg = std::abs(static_cast<int>(px[i + 1]) - cg);
        const int db = std::abs(static_cast<int>(px[i + 2]) - cb);
        if (dr + dg + db > 6) ++n;
    }
    return n;
}

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);
    const int width = 1280;
    const int height = 720;

    eng::install_crash_handler("logs/crash.log");
    if (args.provar_crash) {
        ENG_INFO("main", "prova de assert/crash: vou abortar de proposito");
        eng::fatal_abort("prova-de-crash", __FILE__, __LINE__);
    }
    eng::log_open("logs/engine.log");
    eng::log_set_min_level(eng::LogLevel::Info);

    if (args.demo) {
#if defined(ENGINE_HAVE_GL)
        eng::DemoOptions o;
        o.windowed = args.janela;
        o.ticks = args.game_ticks;
        o.to_end = args.game_to_end;
        o.width = args.demo_w;
        o.height = args.demo_h;
        o.finish = !o.windowed || args.demo_finish;
        o.screenshot = args.screenshot;
        o.shot = args.shot;
        o.seq_prefixo = args.screenshot_seq;
        o.gif = args.gif_path;
        o.gif_fps = args.gif_fps;
        o.frames = args.editor_frames;
        o.exposicao = args.exposicao;
        if (!o.seq_prefixo.empty() || !o.gif.empty()) {
            o.ticks = args.game_ticks > 0 ? args.game_ticks : 100000;
            o.to_end = true;
        }
        const int rc = eng::run_demo(o);
        eng::log_close();
        return rc;
#else
        ENG_ERROR("main", "binario sem GL: demo indisponivel");
        eng::log_close();
        return 2;
#endif
    }

    if (args.bench) {
#if defined(ENGINE_HAVE_GL)
        const int rc = eng::run_bench(args.bench_objetos, args.bench_frames, args.bench_w,
                                      args.bench_h, args.bench_instanciado, args.bench_sombra);
        eng::log_close();
        return rc;
#else
        ENG_ERROR("main", "binario sem GL: bench indisponivel");
        eng::log_close();
        return 2;
#endif
    }

    // Modo editor: tem janela, ImGui e loop próprios.
    if (args.editor) {
#if defined(ENGINE_HAVE_EDITOR)
        eng::EditorOptions opts;
        opts.frames = args.editor_frames;
        opts.start_play = args.editor_play;
        opts.save_and_exit = args.editor_save;
        opts.probe = args.editor_probe;
        opts.view_3d = args.editor_3d;
        opts.scene_path = args.editor_scene;
        opts.screenshot = args.screenshot;
        opts.modelo = args.editor_modelo;
        opts.exposicao = args.exposicao;
        opts.width = args.editor_w;
        opts.height = args.editor_h;
        const int rc = eng::run_editor(opts);
        eng::log_close();
        return rc;
#else
        ENG_ERROR("main", "binario compilado sem o editor (ImGui/SDL3/GL ausentes)");
        eng::log_close();
        return 2;
#endif
    }

    // Modo jogo: tem loop próprio (plataforma, renderer, PongWorld), por isso sai antes.
    if (args.game) {
        eng::GameOptions opts;
        opts.windowed = args.janela;
        opts.ticks = args.game_headless ? args.game_ticks : 600;
        opts.play_to_end = args.game_to_end;
        opts.width = args.demo_w;
        opts.height = args.demo_h;
        opts.gif = args.gif_path;
        opts.seq_prefixo = args.screenshot_seq;
        opts.gif_fps = args.gif_fps;
        opts.frames_max = args.editor_frames;
        opts.exposicao = args.exposicao;
        if (!opts.gif.empty() || !opts.seq_prefixo.empty()) {
            opts.play_to_end = true;  // grava a partida inteira (ou até frames_max)
            opts.ticks = 100000;
        }
        const int rc = eng::run_game(opts);
        eng::log_close();
        return rc;
    }

    std::FILE* csv = std::fopen("logs/frame.csv", "w");
    if (!csv) ENG_WARN("main", "nao consegui abrir logs/frame.csv; sigo sem CSV");

    eng::Profiler profiler(csv);
    eng::FixedStepLoop loop(60.0, 5);
    eng::Arena frame_arena(4u << 20);
    eng::InputState input{};

    eng::IPlatform* platform =
        args.janela ? eng::create_sdl3_platform() : eng::create_headless_platform(args.frames);
    if (!platform) {
        ENG_ERROR("main", "modo janela pedido, mas o binario foi compilado sem SDL3");
        return 2;
    }
    ENG_INFO("main", "plataforma: %s | %d frames alvo | tick %.4f s | sprites %d%s%s",
             platform->name(), args.frames, loop.tick_seconds(), args.sprites,
             args.naive ? " | batch desligado" : "", args.vsync ? "" : " | vsync off");
    if (!platform->init("engine", width, height)) {
        ENG_ERROR("main", "init da plataforma falhou");
        return 1;
    }
    platform->set_vsync(args.vsync);

    // Renderer: GL na janela, nulo no headless. O jogo só conhece IRenderer.
    eng::IRenderer* renderer = nullptr;
    if (args.janela) {
        renderer = eng::create_gl_renderer();
        if (!renderer) {
            ENG_WARN("main", "binario sem backend GL: a janela vai ficar sem desenho");
        }
    } else if (args.cena) {
        renderer = eng::create_null_renderer();
    }
    if (renderer) {
        if (!renderer->init(width, height)) {
            ENG_ERROR("main", "init do renderer (%s) falhou", renderer->name());
            renderer->shutdown();
            delete renderer;
            renderer = nullptr;
            platform->shutdown();
            delete platform;
            return 1;
        }
        renderer->set_batch_enabled(!args.naive);
        ENG_INFO("main", "renderer: %s | batch %s", renderer->name(),
                 args.naive ? "desligado" : "ligado");
    }

    eng::Camera2D camera(static_cast<float>(width), static_cast<float>(height));
    const std::vector<eng::Sprite> cena =
        eng::make_demo_scene(args.sprites, static_cast<float>(width), static_cast<float>(height));

    const double dt_simulado = 1.0 / 60.0;
    long long ticks = 0;
    int frames = 0;
    double ultimo_frame_ms = eng::now_ms();
    double dt_real = 1.0 / 60.0;
    const int probe_frame = args.frames > 31 ? 30 : args.frames - 1;
    long long cobertura = -1;
    unsigned char pixel_probe[4] = {0, 0, 0, 0};

    for (; frames < args.frames && !input.quit; ++frames) {
        profiler.begin_frame();

        const eng::StepPlan plan = loop.advance(args.janela ? dt_real : dt_simulado);
        const double t0 = eng::now_ms();
        for (int i = 0; i < plan.steps; ++i) {
            (void)frame_arena.alloc(64, 16);
            ++ticks;
        }
        profiler.set_tick_ms(eng::now_ms() - t0);

        const double r0 = eng::now_ms();
        (void)frame_arena.alloc(256, 16);  // parte fixa do "render" do M1
        if (renderer) {
            // pan lento: prova que a cena é redesenhada a cada frame
            camera.set_position(eng::Vec2(20.0f * std::sin(static_cast<float>(frames) * 0.02f),
                                          10.0f * std::cos(static_cast<float>(frames) * 0.017f)));
            renderer->begin_frame();
            renderer->clear(kClearColor);
            renderer->set_camera(camera);
            for (const eng::Sprite& s : cena) renderer->draw_sprite(s);
            renderer->end_frame();
            if (frames == probe_frame) {
                cobertura = count_covered_pixels(*renderer, width, height);
                if (cobertura >= 0) {
                    // sonda pontual: canto vazio (10,10) e centro da tela
                    renderer->read_pixel(10, 10, pixel_probe);
                    unsigned char centro[4] = {0, 0, 0, 0};
                    renderer->read_pixel(width / 2, height / 2, centro);
                    ENG_INFO("main", "pixel (10,10)=%u,%u,%u,%u | centro=%u,%u,%u,%u",
                             pixel_probe[0], pixel_probe[1], pixel_probe[2], pixel_probe[3],
                             centro[0], centro[1], centro[2], centro[3]);
                }
            }
        }
        profiler.set_render_ms(eng::now_ms() - r0);
        profiler.set_memory_kb(static_cast<long>(frame_arena.used() / 1024));
        if (renderer) {
            profiler.set_counters(renderer->stats().draw_calls,
                                  static_cast<int>(renderer->stats().sprites));
        } else {
            profiler.set_counters(0, 1);
        }

        platform->pump(input);
        platform->present();
        frame_arena.reset();

        profiler.end_frame();
        if (args.janela) {
            const double agora = eng::now_ms();
            dt_real = (agora - ultimo_frame_ms) / 1000.0;
            ultimo_frame_ms = agora;
        }
    }

    if (renderer) {
        const eng::DrawStats st = renderer->stats();
        ENG_INFO("main",
                 "render: %d chamadas | %zu sprites | %zu vertices | %zu indices | "
                 "primitivas do driver %u | cobertura %lld px de %d",
                 st.draw_calls, st.sprites, st.vertices, st.indices,
                 renderer->driver_primitives(), cobertura, width * height);
        renderer->shutdown();
        delete renderer;
        renderer = nullptr;
    }

    platform->shutdown();
    delete platform;

    ENG_INFO("main",
             "frames=%d ticks=%lld descartados=%lld frame ms min/avg/max = %.5f/%.5f/%.5f",
             frames, ticks, loop.dropped_total(), profiler.min_frame_ms(),
             profiler.avg_frame_ms(), profiler.max_frame_ms());
    if (csv) std::fclose(csv);
    eng::log_close();
    return frames == args.frames ? 0 : 0;
}
