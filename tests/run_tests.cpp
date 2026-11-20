// Testes do núcleo sem framework externo: cada CHECK conta e o processo sai 1 se falhar.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/arena.h"
#include "core/input.h"
#include "core/loop.h"
#include "core/math.h"
#include "core/profiler.h"

namespace {
int g_pass = 0;
int g_fail = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (cond) {                                                     \
            ++g_pass;                                                   \
        } else {                                                        \
            ++g_fail;                                                   \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) < (eps))

void test_loop_60hz() {
    eng::FixedStepLoop loop(60.0, 5);
    long long ticks = 0;
    for (int i = 0; i < 600; ++i) ticks += loop.advance(1.0 / 60.0).steps;
    CHECK(ticks == 600);
    CHECK(loop.dropped_total() == 0);
}

void test_loop_cap() {
    eng::FixedStepLoop loop(60.0, 5);
    const eng::StepPlan plan = loop.advance(3.0);
    CHECK(plan.steps == 5);
    CHECK(plan.dropped >= 170);
    CHECK(plan.alpha >= 0.0 && plan.alpha < 1.0);
    CHECK(loop.advance(1.0 / 60.0).steps == 1);
}

void test_arena() {
    eng::Arena arena(8u << 20);
    const std::size_t mark = arena.marker();
    int falhas = 0;
    for (int i = 0; i < 100000; ++i) {
        void* p = arena.alloc(32, 16);
        if (!p) { ++falhas; break; }
        if (reinterpret_cast<std::uintptr_t>(p) % 16 != 0) ++falhas;
    }
    CHECK(falhas == 0);
    arena.rewind(mark);
    CHECK(arena.used() == 0);
    CHECK(arena.alloc(arena.capacity() + 1) == nullptr);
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
        CHECK(p.avg_frame_ms() >= 0.0);
        CHECK(p.min_frame_ms() <= p.max_frame_ms());
    }
    std::rewind(tmp);
    char line[256] = {};
    CHECK(std::fgets(line, sizeof line, tmp) != nullptr);
    static const char kHeader[] = "frame,tick_ms,render_ms,frame_ms,mem_kb,draw_calls,entities";
    CHECK(std::strncmp(line, kHeader, sizeof kHeader - 1) == 0);
    std::fclose(tmp);
}

// 5 checagens de matemática (M1 item 8): inversa, TRS, projeção, AABB, quaternion.
void test_math() {
    using namespace eng;
    const Mat4 m = glm::translate(Mat4(1.0f), Vec3(1.0f, 2.0f, 3.0f));
    const Mat4 inv = glm::inverse(m);
    const Vec4 back = inv * m * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(back.x, 0.0f, 1e-5f);
    CHECK_NEAR(back.z, 0.0f, 1e-5f);

    const Mat4 trs = glm::translate(Mat4(1.0f), Vec3(5.0f, 0.0f, 0.0f)) *
                     glm::scale(Mat4(1.0f), Vec3(2.0f));
    const Vec4 p = trs * Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(p.x, 7.0f, 1e-5f);

    const Mat4 proj = glm::perspective(deg_to_rad(60.0f), 16.0f / 9.0f, 0.1f, 1000.0f);
    const Vec4 centro = proj * Vec4(0.0f, 0.0f, -1.0f, 1.0f);
    CHECK(centro.w > 0.0f);                       // ponto à frente da câmera
    CHECK_NEAR(centro.x / centro.w, 0.0f, 1e-5f); // centro da tela

    struct Aabb { Vec3 min, max; };
    const Aabb a{{0, 0, 0}, {1, 1, 1}};
    const Aabb b{{0.5f, 0.5f, 0.5f}, {2, 2, 2}};
    const Aabb c{{1.5f, 1.5f, 1.5f}, {2, 2, 2}};
    const auto overlap = [](const Aabb& l, const Aabb& r) {
        return l.min.x <= r.max.x && r.min.x <= l.max.x && l.min.y <= r.max.y &&
               r.min.y <= l.max.y && l.min.z <= r.max.z && r.min.z <= l.max.z;
    };
    CHECK(overlap(a, b));
    CHECK(!overlap(a, c));

    const Quat q = glm::angleAxis(deg_to_rad(90.0f), Vec3(0, 0, 1));
    const Vec3 girado = q * Vec3(1, 0, 0);
    CHECK_NEAR(girado.x, 0.0f, 1e-5f);
    CHECK_NEAR(girado.y, 1.0f, 1e-5f);
}

void test_input() {
    eng::ActionMap map;
    CHECK(map.bind(eng::Action::Jump, 32));        // espaço
    CHECK(map.bind(eng::Action::MoveLeft, 30));    // A
    CHECK(!map.bind(eng::Action::MoveRight, 32));  // tecla já usada
    CHECK(map.key_for(eng::Action::Jump) == 32);

    std::array<bool, eng::ActionMap::kKeyCount> keys{};
    map.update(keys);                              // frame 0: nada pressionado
    CHECK(!map.held(eng::Action::Jump));

    keys[32] = true;
    map.update(keys);                              // frame 1: aperta
    CHECK(map.held(eng::Action::Jump));
    CHECK(map.just_pressed(eng::Action::Jump));

    map.update(keys);                              // frame 2: continua apertado
    CHECK(map.held(eng::Action::Jump));
    CHECK(!map.just_pressed(eng::Action::Jump));   // justPressed dura 1 tick exato

    keys[32] = false;
    map.update(keys);                              // frame 3: solta
    CHECK(!map.held(eng::Action::Jump));
    CHECK(map.just_released(eng::Action::Jump));

    // mapa vindo de arquivo
    std::FILE* f = std::fopen("/tmp/opencode/engine-keymap.txt", "w");
    if (f) {
        std::fputs("# mapa de teste\njump=57\nleft=30\nlixo=99\n", f);
        std::fclose(f);
        eng::ActionMap lido;
        CHECK(lido.load_from_file("/tmp/opencode/engine-keymap.txt"));
        CHECK(lido.key_for(eng::Action::Jump) == 57);
        CHECK(lido.key_for(eng::Action::MoveLeft) == 30);
    }
}
}  // namespace

int main() {
    test_loop_60hz();
    test_loop_cap();
    test_arena();
    test_profiler();
    test_math();
    test_input();
    std::printf("%d passaram, %d falharam\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
