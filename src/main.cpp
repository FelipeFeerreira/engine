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
    int frames_alvo = 600;
    if (argc > 1) frames_alvo = std::atoi(argv[1]);
    const bool provar_crash = (argc > 1 && std::strcmp(argv[1], "crash") == 0);
    if (frames_alvo <= 0) frames_alvo = 600;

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

    eng::IPlatform* platform = eng::create_headless_platform(frames_alvo);
    ENG_INFO("main", "plataforma: %s | %d frames alvo | tick %.4f s",
             platform->name(), frames_alvo, loop.tick_seconds());
    if (!platform->init("engine", 1280, 720)) {
        ENG_ERROR("main", "init da plataforma falhou");
        return 1;
    }

    const double dt_simulado = 1.0 / 60.0;  // tempo sintético: o smoke roda em segundos
    long long ticks = 0;
    int frames = 0;
    for (; frames < frames_alvo && !input.quit; ++frames) {
        profiler.begin_frame();

        const eng::StepPlan plan = loop.advance(dt_simulado);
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
