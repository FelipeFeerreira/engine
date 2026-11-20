// Testes do núcleo sem framework externo: cada CHECK conta e o processo sai 1 se falhar.
#include <cstdio>
#include <cstring>
#include <cstdint>

#include "core/arena.h"
#include "core/loop.h"
#include "core/profiler.h"

namespace {
int g_pass = 0;
int g_fail = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (cond) {                                                          \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                    \
    } while (0)

void test_loop_60hz() {
    eng::FixedStepLoop loop(60.0, 5);
    long long ticks = 0;
    for (int i = 0; i < 600; ++i) ticks += loop.advance(1.0 / 60.0).steps;
    CHECK(ticks == 600);                 // 600 ticks em 600 frames de 1/60 s
    CHECK(loop.dropped_total() == 0);
}

void test_loop_cap() {
    eng::FixedStepLoop loop(60.0, 5);
    const eng::StepPlan plan = loop.advance(3.0);  // travada de 3 s
    CHECK(plan.steps == 5);                        // teto respeitado
    CHECK(plan.dropped >= 170);                    // 180 ticks - 5 = 175
    CHECK(plan.alpha >= 0.0 && plan.alpha < 1.0);  // sem acumulado infinito
    const eng::StepPlan next = loop.advance(1.0 / 60.0);
    CHECK(next.steps == 1);                        // volta ao normal, sem espiral
}

void test_arena() {
    eng::Arena arena(8u << 20);  // 100k x 32 B = 3,2 MB + padding
    const std::size_t mark = arena.marker();
    int falhas = 0;
    for (int i = 0; i < 100000; ++i) {
        void* p = arena.alloc(32, 16);
        if (!p) { ++falhas; break; }
        if (reinterpret_cast<std::uintptr_t>(p) % 16 != 0) ++falhas;
    }
    CHECK(falhas == 0);
    CHECK(arena.used() <= arena.capacity());
    arena.rewind(mark);
    CHECK(arena.used() == 0);
    CHECK(arena.alloc(arena.capacity() + 1) == nullptr);  // OOM devolve nullptr, não aborta
}

void test_profiler() {
    std::FILE* tmp = std::tmpfile();
    CHECK(tmp != nullptr);
    if (!tmp) return;
    {
        eng::Profiler p(tmp);
        for (int i = 0; i < 3; ++i) {
            p.begin_frame();
            p.set_tick_ms(0.5);
            p.set_render_ms(0.25);
            p.end_frame();
        }
        CHECK(p.frames() == 3);
        CHECK(p.max_frame_ms() >= 0.0);
        CHECK(p.min_frame_ms() <= p.max_frame_ms());
    }
    std::rewind(tmp);
    char line[256] = {};
    CHECK(std::fgets(line, sizeof line, tmp) != nullptr);
    static const char kHeader[] = "frame,tick_ms,render_ms,frame_ms,mem_kb,draw_calls,entities";
    CHECK(std::strncmp(line, kHeader, sizeof kHeader - 1) == 0);
    std::fclose(tmp);
}
}  // namespace

int main() {
    test_loop_60hz();
    test_loop_cap();
    test_arena();
    test_profiler();
    std::printf("%d passaram, %d falharam\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
