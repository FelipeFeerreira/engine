// Smoke do M1: roda o loop de passo fixo sem tela (headless), mede cada frame
// e grava logs/frame.csv. É o número que vai para o README.
#include <cstdio>
#include <cstring>

#include "core/arena.h"
#include "core/fatal.h"
#include "core/log.h"
#include "core/loop.h"
#include "core/profiler.h"
#include "platform/platform.h"

namespace {
struct World {
    double x = 0.0;
};

void tick(World& w, eng::Arena& frame_arena) {
    w.x += 1.0 / 60.0;
    // alocação por tick, solta no fim do frame: prova que a arena aguenta o laço
    (void)frame_arena.alloc(64, 16);
}
}  // namespace

int main(int argc, char** argv) {
    // modos: (vazio) headless N frames | "crash" prova do handler | "window [frames]" janela real
    const bool modo_janela = (argc > 1 && std::strcmp(argv[1], "window") == 0);
    const bool provar_crash = (argc > 1 && std::strcmp(argv[1], "crash") == 0);
    int frames_alvo = 600;
    const int arg_frames = modo_janela ? 2 : 1;
    if (argc > arg_frames) frames_alvo = std::atoi(argv[arg_frames]);
    if (frames_alvo <= 0) frames_alvo = modo_janela ? 180 : 600;

    eng::install_crash_handler("logs/crash.log");
    if (provar_crash) {
        ENG_INFO("main", "prova de assert/crash: vou abortar de proposito");
        eng::fatal_abort("prova-de-crash", __FILE__, __LINE__);
    }
    eng::log_open("logs/engine.log");
    eng::log_set_min_level(eng::LogLevel::Info);

    std::FILE* csv = std::fopen("logs/frame.csv", "w");
    if (!csv) ENG_WARN("main", "nao consegui abrir logs/frame.csv; sigo sem CSV");

    eng::Profiler profiler(csv);
    eng::FixedStepLoop loop(60.0, 5);
    eng::Arena frame_arena(4u << 20);
    eng::InputState input{};
    World world;

    eng::IPlatform* platform = modo_janela ? eng::create_sdl3_platform()
                                           : eng::create_headless_platform(frames_alvo);
    if (!platform) {
        ENG_ERROR("main", "modo janela pedido, mas o binario foi compilado sem SDL3");
        return 2;
    }
    ENG_INFO("main", "plataforma: %s | %d frames alvo | tick %.4f s",
             platform->name(), frames_alvo, loop.tick_seconds());
    if (!platform->init("engine", 1280, 720)) {
        ENG_ERROR("main", "init da plataforma falhou");
        return 1;
    }

    // headless usa tempo sintético (roda em segundos); janela usa o relógio real
    const double dt_simulado = 1.0 / 60.0;
    long long ticks = 0;
    int frames = 0;
    double ultimo_frame_ms = eng::now_ms();
    double dt_real = 1.0 / 60.0;
    for (; frames < frames_alvo && !input.quit; ++frames) {
        profiler.begin_frame();

        const eng::StepPlan plan = loop.advance(modo_janela ? dt_real : dt_simulado);
        const double t0 = eng::now_ms();
        for (int i = 0; i < plan.steps; ++i) {
            tick(world, frame_arena);
            ++ticks;
        }
        profiler.set_tick_ms(eng::now_ms() - t0);

        const double r0 = eng::now_ms();
        (void)frame_arena.alloc(256, 16);  // "render" stub
        profiler.set_render_ms(eng::now_ms() - r0);
        profiler.set_memory_kb(static_cast<long>(frame_arena.used() / 1024));
        profiler.set_counters(0, 1);

        platform->pump(input);
        platform->present();
        frame_arena.reset();

        profiler.end_frame();
        if (modo_janela) {
            const double agora = eng::now_ms();
            dt_real = (agora - ultimo_frame_ms) / 1000.0;
            ultimo_frame_ms = agora;
        }
    }

    platform->shutdown();
    delete platform;

    ENG_INFO("main",
             "frames=%d ticks=%lld descartados=%lld frame ms min/avg/max = %.5f/%.5f/%.5f",
             frames, ticks, loop.dropped_total(), profiler.min_frame_ms(),
             profiler.avg_frame_ms(), profiler.max_frame_ms());
    if (csv) std::fclose(csv);
    eng::log_close();
    return frames == frames_alvo ? 0 : 0;
}
