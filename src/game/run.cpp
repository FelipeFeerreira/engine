#include "game/run.h"

#if defined(ENGINE_HAVE_SDL3)
#include <SDL3/SDL.h>
#endif

#include <cstdio>
#include <vector>

#include "core/arena.h"
#include "core/log.h"
#include "core/loop.h"
#include "core/profiler.h"
#include "game/pong_render.h"
#include "platform/platform.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/capture.h"
#include "render/gif.h"
#include "render/png.h"

namespace eng {
namespace {

constexpr int kMaxFrames = 200000;

// Atlas: tenta o PNG de verdade (assets/atlas.png, via stb_image) e cai no procedural
// gerado em memória se o arquivo não existir. O jogo não sabe a diferença.
bool load_game_atlas(AtlasImage& atlas) {
    if (load_atlas_png("assets/atlas.png", atlas, 4, 4)) {
        ENG_INFO("game", "atlas do PNG: %dx%d, %d tiles de %d px", atlas.width, atlas.height,
                 atlas.tile_count(), atlas.tile_size);
        return true;
    }
    ENG_WARN("game", "assets/atlas.png indisponivel; usando o atlas procedural");
    atlas = make_demo_atlas(4, 4, 32);
    return false;
}

}  // namespace

int run_game(const GameOptions& opts) {
    const bool gravando = !opts.gif.empty() || !opts.seq_prefixo.empty();
#if defined(ENGINE_HAVE_SDL3)
    SDL_Window* janela = nullptr;
    SDL_GLContext ctx = nullptr;
    if (gravando) {
        // Alvo offscreen: janela escondida só para ter contexto GL, como na demo.
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            ENG_ERROR("game", "SDL_Init falhou para gravar: %s", SDL_GetError());
            return 1;
        }
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
        janela = SDL_CreateWindow("pong", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!janela) {
            ENG_ERROR("game", "SDL_CreateWindow falhou: %s", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        ctx = SDL_GL_CreateContext(janela);
        if (!ctx) {
            ENG_ERROR("game", "sem contexto GL: %s", SDL_GetError());
            SDL_DestroyWindow(janela);
            SDL_Quit();
            return 1;
        }
        SDL_GL_SetSwapInterval(0);
    }
#else
    if (gravando) {
        ENG_ERROR("game", "gravacao precisa de um build com SDL3 (ENGINE_HAVE_SDL3)");
        return 1;
    }
#endif

    IPlatform* platform = opts.windowed ? create_sdl3_platform()
                                        : create_headless_platform(static_cast<int>(opts.ticks));
    if (!platform) {
        ENG_ERROR("game", "modo janela pedido, mas o binario foi compilado sem SDL3");
        return 1;
    }
    if (!platform->init("pong", opts.width, opts.height)) {
        ENG_ERROR("game", "init da plataforma falhou");
        delete platform;
        return 1;
    }
    platform->set_vsync(opts.windowed);

    IRenderer* renderer = (opts.windowed || gravando) ? create_gl_renderer()
                                                     : create_null_renderer();
    if (!renderer) {
        ENG_ERROR("game", "sem backend de render para o modo pedido");
        platform->shutdown();
        delete platform;
        return 1;
    }
    if (!renderer->init(opts.width, opts.height)) {
        ENG_ERROR("game", "init do renderer (%s) falhou", renderer->name());
        delete renderer;
        platform->shutdown();
        delete platform;
        return 1;
    }

    AtlasImage atlas;
    const bool do_png = load_game_atlas(atlas);
    PongAssets assets;
    assets.texture = renderer->create_texture(atlas.width, atlas.height, atlas.rgba.data());
    assets.from_atlas(atlas);

    Camera2D camera(static_cast<float>(opts.width), static_cast<float>(opts.height));
    PongWorld world;
    FixedStepLoop loop(60.0, 5);
    Arena frame_arena(1u << 20);
    InputState input{};

    std::FILE* csv = std::fopen("logs/frame.csv", "w");
    Profiler profiler(csv);

    GifWriter gif;
    std::vector<std::uint8_t> pixels;
    int gravados = 0;
    if (!opts.gif.empty() && !gif.abrir(opts.gif, opts.width, opts.height, opts.gif_fps)) {
        ENG_ERROR("game", "nao consegui abrir o GIF %s", opts.gif.c_str());
    }

    ENG_INFO("game", "jogo: %s | atlas %s | alvo %d pontos | headless %lld ticks",
             renderer->name(), do_png ? "PNG" : "procedural", world.target_score, opts.ticks);

    const double dt = loop.tick_seconds();
    long long ticks = 0;
    int frames = 0;
    double ultimo = now_ms();
    const long long teto = opts.play_to_end ? 60LL * 900 : opts.ticks;  // 15 min de jogo

    while (frames < kMaxFrames && !input.quit) {
        const double agora = now_ms();
        const double dt_real = opts.windowed ? (frames == 0 ? 1.0 / 60.0 : (agora - ultimo) / 1000.0)
                                             : 1.0 / 60.0;
        ultimo = agora;

        profiler.begin_frame();
        const StepPlan plan = loop.advance(dt_real);

        // Entrada: no headless quem joga é o bot, para o resultado ser reprodutível.
        float axis = opts.windowed
                         ? (input.held[static_cast<int>(Action::MoveUp)] ? 1.0f : 0.0f) -
                               (input.held[static_cast<int>(Action::MoveDown)] ? 1.0f : 0.0f)
                         : world.auto_axis();
        // No headless quem "aperta" para começar é o bot; na janela, o jogador.
        if (world.phase() == PongPhase::Title) axis = opts.windowed ? axis : 1.0f;
        // Fim de partida: espaço recomeça (o Jump do ActionMap).
        // Só um toque NOVO reinicia: quem está segurando W/S no ponto final ficava
        // reiniciando na hora e a tela de fim nunca aparecia (achado do Revisor).
        if (opts.windowed && world.phase() == PongPhase::Over &&
            input.just_pressed[static_cast<int>(Action::Jump)]) {
            world.reset_match();
        }

        const double t0 = now_ms();
        for (int i = 0; i < plan.steps; ++i) {
            world.tick(static_cast<float>(dt), axis);
            (void)frame_arena.alloc(64, 16);
            ++ticks;
            if (opts.play_to_end && world.phase() == PongPhase::Over) break;
        }
        profiler.set_tick_ms(now_ms() - t0);

        const double r0 = now_ms();
        if (gravando) renderer->begin_target(opts.width, opts.height);
        renderer->begin_frame();
        renderer->clear(Color{0.03f, 0.04f, 0.07f, 1.0f});
        renderer->set_camera(camera);
        draw_pong(*renderer, world, assets);
        renderer->end_frame();
        if (gravando) {
            renderer->apresentar(opts.exposicao);
            if (ler_rgba(*renderer, opts.width, opts.height, pixels)) {
                if (gif.aberto()) {
                    gif.quadro(pixels.data());
                } else {
                    char nome[512];
                    std::snprintf(nome, sizeof nome, "%s%04d.png", opts.seq_prefixo.c_str(),
                                  gravados + 1);
                    write_png(nome, opts.width, opts.height, pixels.data());
                }
                ++gravados;
            }
        }
        profiler.set_render_ms(now_ms() - r0);
        profiler.set_counters(renderer->stats().draw_calls,
                              static_cast<int>(renderer->stats().sprites));
        profiler.set_memory_kb(static_cast<long>(frame_arena.used() / 1024));

        platform->pump(input);
        if (gravando) {
            renderer->end_target();
        } else {
            platform->present();
        }
        frame_arena.reset();
        profiler.end_frame();
        ++frames;

        if (opts.play_to_end && world.phase() == PongPhase::Over) break;
        if (gravando && opts.frames_max > 0 && gravados >= opts.frames_max) break;
        if (!opts.windowed && !opts.play_to_end && ticks >= opts.ticks) break;
    }

    const DrawStats st = renderer->stats();
    ENG_INFO("game",
             "fim: jogador %d x %d IA | alvo %d | vencedor %d | fase %d | %lld ticks | "
             "%d frames | %d chamadas/frame | %zu sprites/frame",
             world.score_player(), world.score_ai(), world.target_score, world.winner(),
             static_cast<int>(world.phase()), ticks, frames, st.draw_calls, st.sprites);
    std::printf("placar: jogador %d x %d IA | alvo %d | vencedor %d\n", world.score_player(),
                world.score_ai(), world.target_score, world.winner());

    if (gif.aberto()) {
        gif.fechar();
        std::printf("gif: %d quadros, %ld bytes (%s)\n", gif.quadros(), gif.bytes(),
                    opts.gif.c_str());
    }
    if (!opts.seq_prefixo.empty()) {
        std::printf("sequencia: %d PNG em %s*.png\n", gravados, opts.seq_prefixo.c_str());
    }

    renderer->shutdown();
    delete renderer;
    platform->shutdown();
    delete platform;
    if (csv) std::fclose(csv);
#if defined(ENGINE_HAVE_SDL3)
    if (ctx) SDL_GL_DestroyContext(ctx);
    if (janela) SDL_DestroyWindow(janela);
    if (gravando) SDL_Quit();
#endif

    if (opts.play_to_end && world.phase() != PongPhase::Over &&
        !(gravando && opts.frames_max > 0)) {
        ENG_WARN("game", "partida nao terminou em %lld ticks", teto);
        return 1;
    }
    return 0;
}

}  // namespace eng
