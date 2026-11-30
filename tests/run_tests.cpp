// Testes do núcleo sem framework externo: cada CHECK conta e o processo sai 1 se falhar.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <array>
#include <cstring>
#include <filesystem>
#include <vector>

#include "core/arena.h"
#include "core/input.h"
#include "core/loop.h"
#include "core/math.h"
#include "core/profiler.h"
#include "game/collision.h"
#include "game/pong.h"
#include "editor/editor.h"
#include "editor/probe.h"
#include <cstdio>
#include "demo/demo.h"
#include "render/font.h"
#include "render/gif.h"
#include "render/modelo.h"
#include "editor/undo.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/camera2d.h"
#include "render/camera3d.h"
#include "render/gltf.h"
#include "render/image.h"
#include "render/mesh.h"
#include "render/demo_scene.h"
#include "render/sprite_batch.h"
#include "scene/scene.h"
#include "scene/scene_json.h"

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
// ---- M2: render 2D -------------------------------------------------------------

void test_camera2d() {
    using namespace eng;
    Camera2D cam(1280.0f, 720.0f);
    CHECK_NEAR(cam.world_width(), 1280.0f, 1e-4f);
    CHECK_NEAR(cam.world_height(), 720.0f, 1e-4f);

    // Mundo (0,0) com câmera em (0,0) cai no centro do clip space.
    const Mat4 vp = cam.view_proj();
    const Vec4 c = vp * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(c.x / c.w, 0.0f, 1e-5f);
    CHECK_NEAR(c.y / c.w, 0.0f, 1e-5f);

    // Borda direita e borda de cima do mundo em NDC = 1 (y para cima, não invertido).
    const Vec4 dir = vp * Vec4(640.0f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(dir.x / dir.w, 1.0f, 1e-4f);
    const Vec4 cima = vp * Vec4(0.0f, 360.0f, 0.0f, 1.0f);
    CHECK_NEAR(cima.y / cima.w, 1.0f, 1e-4f);

    // Zoom 2 mostra metade da largura.
    cam.set_zoom(2.0f);
    CHECK_NEAR(cam.world_width(), 640.0f, 1e-4f);

    // Tela <-> mundo: o centro da tela é a posição da câmera, e a conversão fecha.
    cam.set_zoom(1.0f);
    cam.set_position(Vec2(100.0f, -50.0f));
    const Vec2 centro = cam.screen_to_world(Vec2(640.0f, 360.0f));
    CHECK_NEAR(centro.x, 100.0f, 1e-4f);
    CHECK_NEAR(centro.y, -50.0f, 1e-4f);
    const Vec2 ida = cam.screen_to_world(Vec2(123.0f, 456.0f));
    const Vec2 volta = cam.world_to_screen(ida);
    CHECK_NEAR(volta.x, 123.0f, 1e-3f);
    CHECK_NEAR(volta.y, 456.0f, 1e-3f);
    // y da tela cresce para baixo: um ponto acima da câmera tem y de mundo maior.
    CHECK(cam.screen_to_world(Vec2(640.0f, 0.0f)).y > cam.position().y);
}

void test_atlas() {
    using namespace eng;
    const AtlasImage a = make_demo_atlas(4, 4, 32);
    CHECK(a.width == 128);
    CHECK(a.height == 128);
    CHECK(a.tile_count() == 16);
    CHECK(a.rgba.size() == static_cast<std::size_t>(128) * 128 * 4);

    const UvRect t0 = uv_for_tile(a, 0);
    CHECK_NEAR(t0.u0, 0.5f / 128.0f, 1e-6f);
    CHECK_NEAR(t0.v0, 0.5f / 128.0f, 1e-6f);
    const UvRect t15 = uv_for_tile(a, 15);
    CHECK_NEAR(t15.u1, 127.5f / 128.0f, 1e-6f);

    // Tile 5 = linha 1, coluna 1.
    const UvRect t5 = uv_for_tile(a, 5);
    CHECK_NEAR(t5.u0, 32.5f / 128.0f, 1e-6f);
    CHECK_NEAR(t5.v0, 32.5f / 128.0f, 1e-6f);
    CHECK(t5.u0 < t5.u1 && t5.v0 < t5.v1);

    // Todo tile fica dentro de [0,1] e não pisa no vizinho.
    bool dentro = true;
    for (int i = 0; i < a.tile_count(); ++i) {
        const UvRect u = uv_for_tile(a, i);
        if (!(u.u0 >= 0.0f && u.v0 >= 0.0f && u.u1 <= 1.0f && u.v1 <= 1.0f)) dentro = false;
        if (!(u.u0 < u.u1 && u.v0 < u.v1)) dentro = false;
    }
    CHECK(dentro);
}

void test_sprite_batch() {
    using namespace eng;
    // 10 mil sprites, mesma textura e mesmo layer: 1 chamada de desenho.
    SpriteBatch b;
    b.begin();
    for (int i = 0; i < 10000; ++i) {
        Sprite s;
        s.rect = Rect{static_cast<float>(i % 100), static_cast<float>(i / 100), 1.0f, 1.0f};
        s.uv = uv_for_tile(make_demo_atlas(), i % 16);
        b.submit(s);
    }
    b.end();
    CHECK(b.stats().draw_calls == 1);
    CHECK(b.stats().sprites == 10000);
    CHECK(b.stats().vertices == 10000 * kQuadVertices);
    CHECK(b.stats().indices == 10000 * kQuadIndices);
    CHECK(b.ranges().size() == 1);
    CHECK(b.ranges()[0].index_count == 10000 * kQuadIndices);

    // Faixa cheia quebra em outra chamada: capacidade 100, 250 sprites = 3 faixas.
    SpriteBatch pequeno(100);
    pequeno.begin();
    for (int i = 0; i < 250; ++i) pequeno.submit(Sprite{});
    pequeno.end();
    CHECK(pequeno.stats().draw_calls == 3);
    CHECK(pequeno.ranges().size() == 3);
    CHECK(pequeno.ranges()[2].index_count == 50 * kQuadIndices);

    // Troca de textura quebra o batch e é contada.
    SpriteBatch texturas;
    texturas.begin();
    Sprite a;
    a.texture = 0;
    Sprite c;
    c.texture = 0;
    Sprite d;
    d.texture = 1;
    texturas.submit(a);
    texturas.submit(d);
    texturas.submit(c);
    texturas.end();
    CHECK(texturas.stats().draw_calls == 2);
    CHECK(texturas.stats().texture_switches == 1);

    // Layer manda na ordem: quem tem layer menor desenha primeiro, mesmo submetido depois.
    SpriteBatch ordem;
    ordem.begin();
    Sprite frente;
    frente.layer = 5;
    frente.rect = Rect{100.0f, 0.0f, 1.0f, 1.0f};
    Sprite fundo;
    fundo.layer = 1;
    fundo.rect = Rect{-100.0f, 0.0f, 1.0f, 1.0f};
    ordem.submit(frente);
    ordem.submit(fundo);
    ordem.end();
    CHECK(ordem.ranges().size() == 2);
    CHECK(ordem.ranges()[0].layer == 1);
    CHECK(ordem.vertices()[0].x < 0.0f);  // o do fundo veio primeiro

    // Vertex do quad: y para cima, e o v0 da textura fica no vértice de cima.
    SpriteBatch quad;
    quad.begin();
    Sprite q;
    q.rect = Rect{0.0f, 0.0f, 2.0f, 2.0f};
    q.uv = UvRect{0.25f, 0.25f, 0.5f, 0.5f};
    quad.submit(q);
    quad.end();
    CHECK(quad.vertices().size() == 4);
    CHECK_NEAR(quad.vertices()[0].x, -1.0f, 1e-6f);
    CHECK_NEAR(quad.vertices()[0].y, -1.0f, 1e-6f);
    CHECK_NEAR(quad.vertices()[0].u, 0.25f, 1e-6f);
    CHECK_NEAR(quad.vertices()[0].v, 0.5f, 1e-6f);
    CHECK_NEAR(quad.vertices()[2].x, 1.0f, 1e-6f);
    CHECK_NEAR(quad.vertices()[2].y, 1.0f, 1e-6f);
    CHECK_NEAR(quad.vertices()[2].u, 0.5f, 1e-6f);
    CHECK_NEAR(quad.vertices()[2].v, 0.25f, 1e-6f);

    // Padrão de índices do quad, usado no index buffer que sobe uma vez só.
    std::uint32_t idx[12] = {};
    SpriteBatch::fill_quad_indices(idx, 2);
    CHECK(idx[0] == 0 && idx[1] == 1 && idx[2] == 2);
    CHECK(idx[3] == 2 && idx[4] == 3 && idx[5] == 0);
    CHECK(idx[6] == 4 && idx[7] == 5 && idx[8] == 6);
}

void test_null_renderer() {
    using namespace eng;
    IRenderer* r = create_null_renderer();
    CHECK(r != nullptr);
    if (!r) return;
    CHECK(r->init(1280, 720));
    r->begin_frame();
    r->clear(Color{});
    Camera2D cam(1280.0f, 720.0f);
    r->set_camera(cam);
    for (int i = 0; i < 10000; ++i) r->draw_sprite(Sprite{});
    r->end_frame();
    CHECK(r->stats().draw_calls == 1);
    CHECK(r->stats().sprites == 10000);
    CHECK(r->stats().vertices == 10000 * kQuadVertices);

    // Batch desligado: 1 sprite = 1 chamada (é o outro lado do A/B).
    r->set_batch_enabled(false);
    r->begin_frame();
    for (int i = 0; i < 250; ++i) r->draw_sprite(Sprite{});
    r->end_frame();
    CHECK(r->stats().draw_calls == 250);
    r->shutdown();
    delete r;
}

void test_demo_scene() {
    using namespace eng;
    const std::vector<Sprite> zero = make_demo_scene(0, 1280.0f, 720.0f);
    CHECK(zero.empty());
    const std::vector<Sprite> cena = make_demo_scene(10000, 1280.0f, 720.0f);
    CHECK(cena.size() == 10000);
    bool uv_ok = true;
    bool uv_distintas = true;
    float min_u = 1e9f, max_u = -1e9f;
    for (const Sprite& s : cena) {
        if (!(s.uv.u0 < s.uv.u1 && s.uv.v0 < s.uv.v1)) uv_ok = false;
        if (s.uv.u0 < min_u) min_u = s.uv.u0;
        if (s.uv.u0 > max_u) max_u = s.uv.u0;
    }
    if (max_u - min_u < 0.2f) uv_distintas = false;
    CHECK(uv_ok);
    CHECK(uv_distintas);
    // Determinística: gerar de novo dá a mesma posição.
    const std::vector<Sprite> de_novo = make_demo_scene(10000, 1280.0f, 720.0f);
    CHECK(de_novo.size() == cena.size());
    CHECK_NEAR(de_novo[777].rect.x, cena[777].rect.x, 1e-6f);
    CHECK_NEAR(de_novo[777].rect.y, cena[777].rect.y, 1e-6f);
}


// Colisão AABB: o teste que o M2 pedia.
void test_collision() {
    const eng::Aabb a{0.0f, 0.0f, 10.0f, 10.0f};
    const eng::Aabb longe{40.0f, 0.0f, 10.0f, 10.0f};
    const eng::Aabb encostada{20.0f, 0.0f, 10.0f, 10.0f};  // bordas se tocam
    const eng::Aabb dentro{5.0f, 5.0f, 10.0f, 10.0f};
    CHECK(eng::overlaps(a, dentro));
    CHECK(eng::overlaps(a, encostada));
    CHECK(!eng::overlaps(a, longe));
    CHECK(eng::overlap_x(dentro, a) > 0.0f);    // `dentro` à direita -> empurra para a direita
    CHECK(eng::overlap_x(a, dentro) < 0.0f);    // o mesmo par invertido muda de sinal
}

// Jogo: colisão do campo, pontuação e fim de partida (o rali TEM que acabar).
void test_pong() {
    {
        eng::PongWorld w;
        w.start_play();
        const float dt = 1.0f / 60.0f;
        bool dentro_do_campo = true;
        for (int i = 0; i < 4000; ++i) {
            w.tick(dt, w.auto_axis());
            if (std::fabs(w.ball_pos().y) > w.half_h + 1.0f) dentro_do_campo = false;
        }
        CHECK(dentro_do_campo);                     // a bola não escapa pelo teto/chão
        CHECK(w.score_player() + w.score_ai() > 0); // alguém pontuou
        CHECK(w.bounces() > 5);                     // houve rali, não bola perdida de cara
    }
    {
        eng::PongWorld w;
        w.target_score = 1;                          // partida de 1 ponto
        w.start_play();
        const float dt = 1.0f / 60.0f;
        int i = 0;
        for (; i < 6000 && w.phase() != eng::PongPhase::Over; ++i) w.tick(dt, w.auto_axis());
        CHECK(w.phase() == eng::PongPhase::Over);
        CHECK(w.winner() != 0);
        CHECK(i < 3000);                             // fecha rápido, não trava em 0x0
    }
    {
        eng::PongWorld w;                            // regressão: partida completa termina
        w.start_play();
        const float dt = 1.0f / 60.0f;
        int i = 0;
        for (; i < 15000 && w.phase() != eng::PongPhase::Over; ++i) w.tick(dt, w.auto_axis());
        CHECK(w.phase() == eng::PongPhase::Over);
        CHECK(w.winner() != 0);
        CHECK(i < 12000);                            // antes: 20.000 ticks (rali eterno)
    }
}
// ---- M3a: cena, JSON e estado do editor ----------------------------------------

void test_scene_basico() {
    using namespace eng;
    Scene s;
    const EntityId a = s.create("a");
    const EntityId b = s.create("b", Transform2D{Vec2(10.0f, 20.0f), Vec2(4.0f, 6.0f), 0.0f});
    CHECK(a == 1 && b == 2);
    CHECK(s.count() == 2);
    CHECK(s.alive(a) && s.alive(b));
    CHECK(s.name(b) == "b");
    CHECK(s.sprite(b) == nullptr);
    CHECK(s.add_sprite(b) != nullptr);
    CHECK(s.has_sprite(b));
    CHECK(s.sprite(b)->tile == 0);
    s.set_parent(b, a);
    CHECK(s.parent(b) == a);
    // apagar o pai solta o filho (não deixa referência pendurada)
    CHECK(s.destroy(a));
    CHECK(!s.alive(a));
    CHECK(s.parent(b) == kNoEntity);
    CHECK(s.count() == 1);
    CHECK(!s.destroy(a));  // já estava morto
}

void test_scene_json_roundtrip() {
    using namespace eng;
    const Scene s1 = make_default_scene();
    const std::string t1 = scene_to_json(s1);
    Scene s2;
    std::string err;
    CHECK(scene_from_json(s2, t1, &err));
    const std::string t2 = scene_to_json(s2);
    CHECK(t1 == t2);  // byte-idêntico: é o critério do ADR-003
    CHECK(s2.count() == s1.count());
    // referência de pai sobrevive ao round-trip
    bool achou_bola = false;
    for (std::size_t i = 0; i < s2.capacity(); ++i) {
        const EntityId id = s2.id_at(i);
        if (!s2.alive(id) || s2.name(id) != "bola") continue;
        achou_bola = true;
        CHECK(s2.parent(id) != kNoEntity);
        CHECK(s2.name(s2.parent(id)) == "teto");
        CHECK(s2.sprite(id) != nullptr);
    }
    CHECK(achou_bola);
}

void test_scene_json_tolerancia() {
    using namespace eng;
    // cena mínima: sem versão, sem transform, sem sprite -> defaults, não erro
    Scene s;
    std::string err;
    CHECK(scene_from_json(s, R"({"entities":[{"id":1,"name":"so"}]})", &err));
    CHECK(s.count() == 1);
    const Transform2D* t = s.transform(1);
    CHECK(t != nullptr);
    CHECK_NEAR(t->size.x, 32.0f, 1e-4f);
    CHECK(s.sprite(1) == nullptr);

    // campo desconhecido é ignorado com aviso, não quebra o carregamento
    CHECK(scene_from_json(s, R"({"version":1,"zzz":7,"entities":[{"id":1,"bogus":true}]})", &err));
    CHECK(s.count() == 1);

    // pai resolvido no segundo passo: o filho aparece ANTES do pai no arquivo
    CHECK(scene_from_json(
        s, R"({"version":1,"entities":[{"id":1,"name":"filho","parent":2},{"id":2,"name":"pai"}]})",
        &err));
    CHECK(s.count() == 2);
    CHECK(s.parent(1) == 2);
    CHECK(s.parent(2) == kNoEntity);

    // pai inexistente: avisa e deixa como raiz
    CHECK(scene_from_json(s, R"({"version":1,"entities":[{"id":1,"name":"x","parent":99}]})", &err));
    CHECK(s.parent(1) == kNoEntity);

    // JSON quebrado é erro (e não mexe na cena)
    CHECK(!scene_from_json(s, "{ isso nao e json", &err));
    CHECK(!err.empty());
}

void test_editor_estado() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/editor-cena-teste.json";

    ed.new_scene();
    const std::size_t base = ed.scene().count();
    CHECK(base > 0);

    // nome único mesmo criando várias com o mesmo rótulo
    const EntityId a = ed.create_entity("caixa");
    const EntityId b = ed.create_entity("caixa");
    CHECK(a != b);
    CHECK(ed.scene().name(a) != ed.scene().name(b));
    CHECK(ed.scene().count() == base + 2);
    CHECK(ed.selected() == b);

    // salvar e recarregar do disco: mesma contagem e mesmo texto
    const std::string antes = scene_to_json(ed.scene());
    CHECK(ed.save(nullptr));
    CHECK(ed.load_or_default(ed.scene_path));
    CHECK(ed.scene().count() == base + 2);
    CHECK(scene_to_json(ed.scene()) == antes);

    // apagar a selecionada
    ed.select(a);
    CHECK(ed.delete_selected());
    CHECK(ed.scene().count() == base + 1);
    CHECK(ed.selected() == kNoEntity);
    CHECK(!ed.delete_selected());  // nada selecionado

    // play-in-editor: começa, roda ticks e para
    CHECK(!ed.playing());
    ed.start_play();
    CHECK(ed.playing());
    for (int i = 0; i < 120; ++i) ed.tick(1.0f / 60.0f);
    CHECK(ed.pong().ticks() == 120);
    CHECK(ed.pong().phase() == PongPhase::Playing);
    ed.stop_play();
    CHECK(!ed.playing());
}


// O lado de saída do rebote: a classe de erro que já apareceu duas vezes neste código
// (a bola sendo jogada para o lado do paddle errado). O Revisor pediu este teste.
void test_pong_bounce_side() {
    eng::PongWorld w;
    w.start_play();
    const float dt = 1.0f / 60.0f;
    int rebotes_vistos = 0;
    int errados = 0;
    int bounces_antes = 0;
    for (int i = 0; i < 6000 && w.phase() == eng::PongPhase::Playing; ++i) {
        w.tick(dt, w.auto_axis());
        if (w.bounces() > bounces_antes) {
            ++rebotes_vistos;
            bounces_antes = w.bounces();
            const float x = w.ball_pos().x;
            const float vx = w.ball_vel().x;
            // Depois do rebote a bola está fora da linha do paddle e voltando para o centro.
            if (x * vx >= 0.0f || std::fabs(x) < w.paddle_x) ++errados;
        }
    }
    CHECK(rebotes_vistos > 10);
    CHECK(errados == 0);
}
// ---- M3b: rotação no batch e pilha de undo ------------------------------------

void test_sprite_rotacao() {
    using namespace eng;
    // Sprite de 80x20 no centro, girado 90 graus: a caixa vira 20x80.
    SpriteBatch b;
    b.begin();
    Sprite s;
    s.rect = Rect{0.0f, 0.0f, 80.0f, 20.0f};
    s.uv = UvRect{0.0f, 0.0f, 1.0f, 1.0f};
    s.rot = 90.0f;
    b.submit(s);
    b.end();
    CHECK(b.vertices().size() == 4);
    // canto (-40,-10) gira para (10,-40)
    CHECK_NEAR(b.vertices()[0].x, 10.0f, 1e-3f);
    CHECK_NEAR(b.vertices()[0].y, -40.0f, 1e-3f);
    // canto (40,-10) gira para (10,40)
    CHECK_NEAR(b.vertices()[1].x, 10.0f, 1e-3f);
    CHECK_NEAR(b.vertices()[1].y, 40.0f, 1e-3f);
    // a UV não gira junto (o que gira é a posição)
    CHECK_NEAR(b.vertices()[0].u, 0.0f, 1e-6f);
    CHECK_NEAR(b.vertices()[0].v, 1.0f, 1e-6f);

    // rotação 0 continua exata (caminho rápido)
    SpriteBatch z;
    z.begin();
    Sprite p;
    p.rect = Rect{0.0f, 0.0f, 80.0f, 20.0f};
    z.submit(p);
    z.end();
    CHECK_NEAR(z.vertices()[0].x, -40.0f, 1e-6f);
    CHECK_NEAR(z.vertices()[0].y, -10.0f, 1e-6f);

    // 180 graus troca o sinal dos dois eixos
    SpriteBatch h;
    h.begin();
    Sprite q;
    q.rect = Rect{0.0f, 0.0f, 80.0f, 20.0f};
    q.rot = 180.0f;
    h.submit(q);
    h.end();
    CHECK_NEAR(h.vertices()[0].x, 40.0f, 1e-3f);
    CHECK_NEAR(h.vertices()[0].y, 10.0f, 1e-3f);
}

void test_undo() {
    using namespace eng;
    // Cena de trabalho: 2 entidades.
    Scene cena = make_default_scene();
    const std::string estado0 = scene_to_json(cena);

    UndoStack pilha(8);
    pilha.reset(estado0);

    // 1) criar: desfazer volta ao JSON anterior byte-idêntico
    const EntityId nova = cena.create("nova");
    const std::string estado1 = scene_to_json(cena);
    CHECK(pilha.commit(estado1));
    std::string out;
    EntityId sel = kNoEntity;
    CHECK(pilha.undo(out, sel));
    CHECK(out == estado0);
    CHECK(pilha.redo(out, sel));
    CHECK(out == estado1);

    // 2) apagar
    cena.destroy(nova);
    const std::string estado2 = scene_to_json(cena);
    CHECK(estado2 == estado0);  // criou e apagou = volta ao começo
    CHECK(pilha.commit(estado2));
    CHECK(pilha.undo(out, sel));
    CHECK(out == estado1);

    // 3) mudar campo (mover uma entidade)
    pilha.clear();
    pilha.reset(estado0);
    cena = make_default_scene();
    Scene outra = cena;
    if (Transform2D* t = outra.transform(1)) {
        t->pos = Vec2(77.0f, -33.0f);
        t->rot = 45.0f;
    }
    const std::string movida = scene_to_json(outra);
    CHECK(movida != estado0);
    CHECK(pilha.commit(movida));
    CHECK(pilha.undo(out, sel));
    CHECK(out == estado0);

    // 4) três estados, dois undos, dois redos
    pilha.clear();
    pilha.reset(estado0);
    Scene passo1 = make_default_scene();
    passo1.create("p1");
    const std::string e1 = scene_to_json(passo1);
    Scene passo2 = make_default_scene();
    passo2.create("p1");
    passo2.create("p2");
    const std::string e2 = scene_to_json(passo2);
    CHECK(pilha.commit(e1));
    CHECK(pilha.commit(e2));
    CHECK(pilha.undo(out, sel));
    CHECK(out == e1);
    CHECK(pilha.undo(out, sel));
    CHECK(out == estado0);
    CHECK(!pilha.undo(out, sel));  // não há mais o que desfazer
    CHECK(pilha.redo(out, sel));
    CHECK(out == e1);
    CHECK(pilha.redo(out, sel));
    CHECK(out == e2);

    // 5) editar depois de desfazer joga o redo fora
    CHECK(pilha.undo(out, sel));  // volta para e1, redo = [e2]
    CHECK(pilha.redo_count() == 1);
    CHECK(pilha.commit(movida));
    CHECK(pilha.redo_count() == 0);
    CHECK(!pilha.redo(out, sel));

    // 6) commit com JSON igual não empilha
    const std::size_t antes = pilha.undo_count();
    CHECK(!pilha.commit(movida));
    CHECK(pilha.undo_count() == antes);

    // 7) limite da pilha: commit além do limite descarta o mais antigo
    UndoStack pequena(3);
    pequena.reset("e0");
    for (int i = 1; i <= 5; ++i) pequena.commit("e" + std::to_string(i));
    CHECK(pequena.undo_count() == 3);
    CHECK(pequena.undo(out, sel));
    CHECK(out == "e4");
    CHECK(pequena.undo(out, sel));
    CHECK(out == "e3");
    CHECK(pequena.undo(out, sel));
    CHECK(out == "e2");
    CHECK(!pequena.undo(out, sel));  // e0 e e1 já caíram fora
}

// ---- correções da revisão 2 (21/11) ------------------------------------------

void test_scene_json_limites() {
    using namespace eng;
    Scene s;
    std::string err;

    // 1) id acima do teto: recusa com mensagem, sem tentar alocar 547 MB
    const std::string hostil = R"({"version":1,"entities":[{"id":5100000,"name":"x"}]})";
    CHECK(!scene_from_json(s, hostil, &err));
    CHECK(err.find("5100000") != std::string::npos);
    CHECK(err.find("teto") != std::string::npos);
    CHECK(s.count() == 0);  // a cena ficou vazia, não meio carregada

    // o limite exato continua valendo
    CHECK(scene_from_json(s, R"({"version":1,"entities":[{"id":1000000,"name":"beira"}]})", &err));
    CHECK(s.count() == 1);

    // 2) id repetido: nada some em silêncio; a segunda vira o próximo id livre
    CHECK(scene_from_json(
        s, R"({"version":1,"entities":[{"id":1,"name":"a"},{"id":2,"name":"b"},{"id":3,"name":"c"},{"id":3,"name":"d"}]})",
        &err));
    CHECK(s.count() == 4);
    CHECK(s.name(3) == "c");       // quem ficou com o id do arquivo
    CHECK(s.name(4) == "d");       // a repetida foi renumerada
    CHECK(s.alive(4));

    // 3) referência ao id repetido continua apontando o primeiro (determinístico)
    CHECK(scene_from_json(
        s, R"({"version":1,"entities":[{"id":1,"name":"pai"},{"id":1,"name":"outro"},{"id":5,"name":"filho","parent":1}]})",
        &err));
    CHECK(s.count() == 3);
    CHECK(s.name(2) == "outro");
    CHECK(s.parent(5) == 1);
    CHECK(s.name(s.parent(5)) == "pai");
}

void test_probe_classificador() {
    using namespace eng;
    // fundo do jogo (0.05,0.06,0.09) -> 13,15,23: NÃO é sprite
    const std::uint8_t fundo[3] = {13, 15, 23};
    CHECK(!pixel_difere(fundo, kGameClearColor));
    // barra preta é diferente do clear do jogo (é caixa, não sprite)
    const std::uint8_t barra[3] = {0, 0, 0};
    CHECK(pixel_difere(barra, kGameClearColor));
    CHECK(!pixel_difere(barra, kBarColor));
    // sprite branco e sprite escuro de estrela (0.25 -> 64) contam
    const std::uint8_t branco[3] = {255, 255, 255};
    CHECK(pixel_difere(branco, kGameClearColor));
    const std::uint8_t estrela[3] = {64, 64, 74};
    CHECK(pixel_difere(estrela, kGameClearColor));
    // ruído de 4 níveis não conta (limiar 8)
    const std::uint8_t ruido[3] = {17, 19, 27};
    CHECK(!pixel_difere(ruido, kGameClearColor));
    // cena vazia = sem sprite: a sonda não pode "passar" com caixa só
    ProbeResult vazio;
    CHECK(!vazio.tem_sprite());
    vazio.leu = true;
    vazio.caixa = 500;
    CHECK(!vazio.tem_sprite());  // caixa sem sprite reprova
    vazio.sprites = 10;
    CHECK(vazio.tem_sprite());
}

void test_editor_dirty() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/editor-dirty.json";
    ed.new_scene();
    CHECK(ed.dirty());  // cena nova ainda não está no disco
    CHECK(ed.save(nullptr));
    CHECK(!ed.dirty());
    // edição de campo (o que o inspetor faz) marca "nao salvo"
    ed.mark_dirty();
    CHECK(ed.dirty());
    CHECK(ed.save(nullptr));
    CHECK(!ed.dirty());
    // e um commit de undo também marca
    ed.commit_undo();
    CHECK(ed.dirty());
}

// ---- M3b/2: gizmo de translação e hot reload --------------------------------

void test_gizmo_translate() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/gizmo.json";
    ed.new_scene();
    const std::string antes = scene_to_json(ed.scene());

    // pick: no centro do campo está a bola (layer 1); muito longe não pega nada
    const EntityId bola = ed.pick(0.0f, 0.0f);
    CHECK(bola != kNoEntity);
    CHECK(ed.scene().has_sprite(bola));
    CHECK(ed.pick(-5000.0f, 5000.0f) == kNoEntity);
    // o chão é largo e fino em y=-340: pega em x=300, não pega em x=300,y=0
    CHECK(ed.pick(300.0f, -340.0f) != kNoEntity);
    CHECK(ed.pick(300.0f, 0.0f) == kNoEntity || ed.scene().name(ed.pick(300.0f, 0.0f)) != "chao");

    // grid snap
    CHECK_NEAR(snap_to(13.0f, 10.0f), 10.0f, 1e-4f);
    CHECK_NEAR(snap_to(16.0f, 10.0f), 20.0f, 1e-4f);
    CHECK_NEAR(snap_to(-14.0f, 10.0f), -10.0f, 1e-4f);
    CHECK_NEAR(snap_to(5.0f, 0.0f), 5.0f, 1e-4f);  // sem grid = sem mudança

    // arrasto com snap: de (0,0) para (37,-23) com passo 10 -> (40,-20)
    ed.begin_drag(bola, 0.0f, 0.0f);
    CHECK(ed.dragging());
    CHECK(ed.selected() == bola);
    ed.update_drag(37.0f, -23.0f, 10.0f);
    const Transform2D* t = ed.scene().transform(bola);
    CHECK(t != nullptr);
    CHECK_NEAR(t->pos.x, 40.0f, 1e-4f);
    CHECK_NEAR(t->pos.y, -20.0f, 1e-4f);
    ed.end_drag();
    CHECK(!ed.dragging());
    CHECK(ed.dirty());
    CHECK(scene_to_json(ed.scene()) != antes);

    // Ctrl+Z devolve a posição: um arrasto = um passo de undo
    CHECK(ed.undo());
    const Transform2D* volta = ed.scene().transform(bola);
    CHECK_NEAR(volta->pos.x, 0.0f, 1e-4f);
    CHECK_NEAR(volta->pos.y, 0.0f, 1e-4f);
    CHECK(scene_to_json(ed.scene()) == antes);
}

void test_hot_reload() {
    using namespace eng;
    const std::string caminho = "/tmp/opencode/reload.json";
    Scene inicial;
    inicial.create("a");
    CHECK(scene_save(inicial, caminho, nullptr));

    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    CHECK(ed.load_or_default(caminho));
    CHECK(ed.scene().count() == 1);
    CHECK(!ed.poll_reload());  // ninguém mexeu no arquivo

    // outro processo grava 3 entidades
    Scene fora;
    fora.create("a");
    fora.create("b");
    fora.create("c");
    CHECK(scene_save(fora, caminho, nullptr));
    CHECK(ed.poll_reload());
    CHECK(ed.scene().count() == 3);

    // desligado, não recarrega
    ed.set_reload_enabled(false);
    Scene outra;
    outra.create("so");
    CHECK(scene_save(outra, caminho, nullptr));
    CHECK(!ed.poll_reload());
    CHECK(ed.scene().count() == 3);
}

void test_painel_para_mundo() {
    using namespace eng;
    // Painel de 716x403 colocado em (281,188) numa janela 1280x720 (o caso medido).
    Camera2D cam(1280.0f, 720.0f);
    cam.set_position(Vec2(0.0f, 0.0f));
    Vec2 w;
    // centro da caixa -> centro do mundo
    const float cx = 281.0f + 716.0f * 0.5f;
    const float cy_points = 720.0f - (188.0f + 403.0f * 0.5f);  // y do ImGui (para baixo)
    CHECK(painel_para_mundo(281, 188, 716, 403, 1280, 720, 720, 1.0f, cx, cy_points, cam, w));
    CHECK_NEAR(w.x, 0.0f, 1.0f);
    CHECK_NEAR(w.y, 0.0f, 1.0f);

    // canto superior esquerdo da caixa -> canto do mundo (y para cima)
    CHECK(painel_para_mundo(281, 188, 716, 403, 1280, 720, 720, 1.0f, 281.0f,
                            720.0f - (188.0f + 403.0f), cam, w));
    CHECK_NEAR(w.x, -640.0f, 4.0f);
    CHECK_NEAR(w.y, 360.0f, 4.0f);

    // fora da caixa (barra do letterbox) não mapeia
    CHECK(!painel_para_mundo(281, 188, 716, 403, 1280, 720, 720, 1.0f, 10.0f, 10.0f, cam, w));

    // câmera deslocada: o centro da caixa é a posição da câmera
    cam.set_position(Vec2(100.0f, -50.0f));
    CHECK(painel_para_mundo(281, 188, 716, 403, 1280, 720, 720, 1.0f, cx, cy_points, cam, w));
    CHECK_NEAR(w.x, 100.0f, 1.0f);
    CHECK_NEAR(w.y, -50.0f, 1.0f);

    // escala (alto DPI): caixa e janela em pixels dobrados, mouse em points (metade)
    Camera2D c2(1280.0f, 720.0f);
    CHECK(painel_para_mundo(562, 376, 1432, 806, 1280, 720, 1440, 2.0f, cx, cy_points, c2, w));
    CHECK_NEAR(w.x, 0.0f, 2.0f);
}

// ---- M3b restante: gizmo rotate/scale, reciclagem, multi-seleção, stop do play --

void test_gizmo_rotacao_escala() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/gizmo2.json";
    ed.new_scene();
    const EntityId bola = ed.pick(0.0f, 0.0f);
    CHECK(bola != kNoEntity);
    const std::string antes = scene_to_json(ed.scene());

    // ROTAÇÃO: arrasto do centro para cima = 90 graus, com snap de 15
    ed.set_gizmo_mode(GizmoMode::Rotate);
    ed.begin_drag(bola, 50.0f, 0.0f);   // começa no eixo x (ângulo 0)
    ed.update_drag(0.0f, 50.0f, 10.0f); // vai para cima (90 graus)
    ed.end_drag();
    const Transform2D* t = ed.scene().transform(bola);
    CHECK(t != nullptr);
    CHECK_NEAR(t->rot, 90.0f, 0.01f);
    const float pos_x_depois = t->pos.x;  // rotação não move
    CHECK_NEAR(pos_x_depois, 0.0f, 1e-4f);

    // ESCALA: dobra a distância -> dobra o tamanho (snap de 1 unidade)
    ed.set_gizmo_mode(GizmoMode::Scale);
    const Vec2 tam_antes = t->size;
    ed.begin_drag(bola, 50.0f, 0.0f);
    ed.update_drag(100.0f, 0.0f, 10.0f);
    ed.end_drag();
    const Transform2D* e2 = ed.scene().transform(bola);
    CHECK_NEAR(e2->size.x, tam_antes.x * 2.0f, 1.5f);
    CHECK_NEAR(e2->size.y, tam_antes.y * 2.0f, 1.5f);

    // cada arrasto é um passo de undo: dois Ctrl+Z voltam ao começo
    CHECK(ed.undo());  // desfaz a escala
    CHECK(ed.undo());  // desfaz a rotação
    CHECK(scene_to_json(ed.scene()) == antes);
}

void test_reciclagem_de_id() {
    using namespace eng;
    Scene s;
    const EntityId a = s.create("a");
    const EntityId b = s.create("b");
    CHECK(a == 1 && b == 2);
    CHECK(s.destroy(a));
    CHECK(s.free_ids() == 1);
    const EntityId c = s.create("c");
    CHECK(c == a);            // reusou o id apagado
    CHECK(s.free_ids() == 0);
    CHECK(s.count() == 2);    // não cresceu
    CHECK(s.name(c) == "c");  // dado novo, sem herdar o antigo
    CHECK(!s.has_sprite(c));
    CHECK(s.alive(b));
    // id reciclado não colide: c e b são distintos e vivos
    CHECK(c != b);
    // create_with_id tira o id da lista de livres
    CHECK(s.destroy(b));
    CHECK(s.free_ids() == 1);
    const EntityId d = s.create_with_id(b, "d");
    CHECK(d == b);
    CHECK(s.free_ids() == 0);
    CHECK(s.count() == 2);
}

void test_multi_selecao() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/multi.json";
    ed.new_scene();
    const std::size_t base = ed.scene().count();
    const EntityId um = ed.scene().id_at(0);
    const EntityId dois = ed.scene().id_at(1);

    ed.select(um);
    ed.toggle_select(dois);
    CHECK(ed.selecao().size() == 2);
    CHECK(ed.is_selected(um));
    CHECK(ed.is_selected(dois));
    CHECK(ed.selected() == dois);   // a última somada é a primária
    ed.toggle_select(dois);         // shift de novo retira
    CHECK(ed.selecao().size() == 1);
    CHECK(!ed.is_selected(dois));

    // apagar apaga TODAS as selecionadas
    ed.toggle_select(dois);
    CHECK(ed.selecao().size() == 2);
    CHECK(ed.delete_selecionadas() == 2);
    CHECK(ed.scene().count() == base - 2);
    CHECK(ed.selecao().empty());
    CHECK(ed.selected() == kNoEntity);
    // e o undo traz as duas de volta
    CHECK(ed.undo());
    CHECK(ed.scene().count() == base);
}

void test_stop_play_restaura() {
    using namespace eng;
    Editor ed;
    ed.set_atlas(make_demo_atlas(4, 4, 32));
    ed.scene_path = "/tmp/opencode/playrestore.json";
    ed.new_scene();
    const std::string antes = scene_to_json(ed.scene());
    const EntityId bola = ed.pick(0.0f, 0.0f);
    CHECK(bola != kNoEntity);

    ed.start_play();
    CHECK(ed.playing());
    for (int i = 0; i < 60; ++i) ed.tick(1.0f / 60.0f);
    // simula o que um jogo faria: escrever na cena durante o play
    if (Transform2D* t = ed.scene().transform(bola)) t->pos = Vec2(123.0f, -77.0f);
    CHECK(scene_to_json(ed.scene()) != antes);

    ed.stop_play();
    CHECK(!ed.playing());
    CHECK(scene_to_json(ed.scene()) == antes);  // cena de volta ao estado pré-play
}

void test_asset_watcher() {
    using namespace eng;
    const std::string caminho = "/tmp/opencode/asset.txt";
    std::FILE* f = std::fopen(caminho.c_str(), "w");
    CHECK(f != nullptr);
    if (f) {
        std::fputs("v1", f);
        std::fclose(f);
    }
    FileWatcher w;
    w.set_path(caminho);
    CHECK(w.path() == caminho);
    CHECK(!w.mudou());  // primeiro poll depois do set_path: nada mudou
    f = std::fopen(caminho.c_str(), "w");
    if (f) {
        std::fputs("v2 maior", f);
        std::fclose(f);
    }
    CHECK(w.mudou());
    CHECK(!w.mudou());  // só dispara uma vez por mudança
}

// ---- M4 parte 1: câmera 3D e dados de mesh ----------------------------------

void test_camera3d() {
    using namespace eng;
    Camera3D cam;
    cam.set_perspective(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    cam.orbit(Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 0.0f);  // olhando de +z

    // olho a `distance` do alvo, no eixo z quando yaw=pitch=0
    const Vec3 olho = cam.eye();
    CHECK_NEAR(glm::length(olho - cam.target()), 5.0f, 1e-4f);
    CHECK_NEAR(olho.x, 0.0f, 1e-4f);
    CHECK_NEAR(olho.y, 0.0f, 1e-4f);
    CHECK_NEAR(olho.z, 5.0f, 1e-4f);

    // na view, o alvo cai em (0,0,-distance)
    const Vec4 alvo_na_view = cam.view() * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(alvo_na_view.z, -5.0f, 1e-4f);

    // projeção: um ponto no meio do frustum cai no centro do clip space
    const Vec4 centro = cam.view_proj() * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    CHECK(centro.w > 0.0f);
    CHECK_NEAR(centro.x / centro.w, 0.0f, 1e-4f);
    CHECK_NEAR(centro.y / centro.w, 0.0f, 1e-4f);

    // o mesmo ponto de mundo aparece mais perto do centro com fov menor
    Camera3D estreita;
    estreita.set_perspective(30.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    estreita.orbit(Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 0.0f);
    const Vec4 a = cam.view_proj() * Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    const Vec4 b = estreita.view_proj() * Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    CHECK(std::fabs(b.x / b.w) > std::fabs(a.x / a.w));

    // mat3 da projeção embute o aspecto (x e y não são iguais com aspecto != 1)
    const Mat4 p = cam.proj();
    CHECK_NEAR(p[1][1] / p[0][0], cam.aspect(), 1e-3f);

    // pitch é limitado a +-89 graus (não vira de cabeça para baixo)
    cam.orbit(Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 200.0f);
    CHECK_NEAR(cam.pitch(), 89.0f, 1e-4f);
    cam.orbit(Vec3(0.0f, 0.0f, 0.0f), -3.0f, 0.0f, 0.0f);  // distância negativa é corrigida
    CHECK(cam.distance() > 0.0f);
}

void test_mesh_dados() {
    using namespace eng;
    const MeshData cubo = make_cube_mesh(0.5f);
    CHECK(cubo.valido());
    CHECK(cubo.vertex_count() == 24);  // 6 faces x 4 cantos (normal por face)
    CHECK(cubo.indices.size() == 36);  // 12 triângulos
    bool normais_unitarias = true;
    bool dentro = true;
    for (std::size_t i = 0; i < cubo.vertex_count(); ++i) {
        const float* v = &cubo.vertices[i * kMeshFloatsPerVertex];
        const float len = std::sqrt(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]);
        if (std::fabs(len - 1.0f) > 1e-4f) normais_unitarias = false;
        if (std::fabs(v[0]) > 0.5001f || std::fabs(v[1]) > 0.5001f ||
            std::fabs(v[2]) > 0.5001f) {
            dentro = false;
        }
    }
    CHECK(normais_unitarias);
    CHECK(dentro);
    for (const std::uint32_t idx : cubo.indices) {
        if (idx >= cubo.vertex_count()) dentro = false;
    }
    CHECK(dentro);

    // cubo com normal suave: 8 vértices compartilhados, normal = direção do centro
    const MeshData suave = make_smooth_cube_mesh(0.5f);
    CHECK(suave.valido());
    CHECK(suave.vertex_count() == 8);
    CHECK(suave.indices.size() == 36);
    bool suave_ok = true;
    for (std::size_t i = 0; i < suave.vertex_count(); ++i) {
        const float* v = &suave.vertices[i * kMeshFloatsPerVertex];
        const Vec3 p(v[0], v[1], v[2]);
        const Vec3 esperada = glm::normalize(p);
        const float len = std::sqrt(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]);
        if (std::fabs(len - 1.0f) > 1e-4f) suave_ok = false;
        if (glm::length(Vec3(v[3], v[4], v[5]) - esperada) > 1e-4f) suave_ok = false;
    }
    CHECK(suave_ok);

    const MeshData plano = make_plane_mesh(4.0f, 0.0f);
    CHECK(plano.valido());
    CHECK(plano.vertex_count() == 4);
    CHECK(plano.indices.size() == 6);
    CHECK_NEAR(plano.vertices[4], 1.0f, 1e-6f);  // normal +y do chão
    CHECK_NEAR(plano.vertices[1 + kMeshFloatsPerVertex * 3], 0.0f, 1e-6f);

    // mesh vazio é recusado (o backend devolve 0)
    const MeshData vazio;
    CHECK(!vazio.valido());
}

// ---- M4 parte 2: carregador glTF ---------------------------------------------

void test_gltf() {
    using namespace eng;
    bool escreveu = false;

    // 1) .gltf com data URI e .glb com chunk BIN dão o mesmo mesh
    const GltfResult g = load_gltf_mesh("assets/models/cubo.gltf");
    CHECK(g.ok);
    CHECK(g.mesh.valido());
    CHECK(g.mesh.vertex_count() == 24);
    CHECK(g.mesh.indices.size() == 36);
    CHECK(g.nome == "cubo");
    CHECK(g.erro.empty());

    const GltfResult b = load_gltf_mesh("assets/models/cubo.glb");
    CHECK(b.ok);
    CHECK(b.mesh.vertex_count() == 24);
    CHECK(b.mesh.indices.size() == 36);
    if (g.ok && b.ok) {
        CHECK_NEAR(b.mesh.vertices[0], g.mesh.vertices[0], 1e-6f);
        CHECK_NEAR(b.mesh.vertices[3], g.mesh.vertices[3], 1e-6f);  // first normal x
        CHECK(b.mesh.indices[0] == g.mesh.indices[0]);
    }
    // primeiros 3 vértices são uma face com normal (0,0,1)
    CHECK_NEAR(g.mesh.vertices[5], 1.0f, 1e-6f);  // nz do vértice 0

    // 2) arquivo que não existe
    const GltfResult nada = load_gltf_mesh("/tmp/opencode/nao-existe.gltf");
    CHECK(!nada.ok);
    CHECK(nada.erro.find("abrir") != std::string::npos);

    // 3) buffer externo que não existe é erro claro (existir é suportado, ver abaixo)
    const std::string p_externo = "/tmp/opencode/gltf-externo.gltf";
    if (std::FILE* f = std::fopen(p_externo.c_str(), "w")) {
        std::fputs(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"dados.bin","byteLength":36}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":0},"indices":0,"mode":4}]}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],
"bufferViews":[{"buffer":0,"byteLength":36}]})", f);
        std::fclose(f);
        escreveu = true;
    }
    CHECK(escreveu);
    const GltfResult externo = load_gltf_mesh(p_externo);
    CHECK(!externo.ok);
    CHECK(externo.erro.find("buffer externo nao encontrado") != std::string::npos);

    // 4) sem NORMAL: gera normal suave e avisa (não recusa mais)
    // tira o NORMAL do cubo.gltf real (renomeando a chave) para exercitar a geração
    const std::string p_sem_nor = "/tmp/opencode/gltf-sem-normal.gltf";
    {
        std::FILE* in = std::fopen("assets/models/cubo.gltf", "rb");
        std::string texto;
        if (in) {
            char buf[4096];
            std::size_t n = 0;
            while ((n = std::fread(buf, 1, sizeof buf, in)) > 0) texto.append(buf, n);
            std::fclose(in);
        }
        const std::size_t pos_n = texto.find("\"NORMAL\"");
        if (pos_n != std::string::npos) texto.replace(pos_n, 8, "\"NORMALS_OFF\"");
        if (std::FILE* f = std::fopen(p_sem_nor.c_str(), "w")) {
            std::fputs(texto.c_str(), f);
            std::fclose(f);
        }
    }
    const GltfResult sem_nor = load_gltf_mesh(p_sem_nor);
    CHECK(sem_nor.ok);
    CHECK(sem_nor.avisos.find("normal suave gerada") != std::string::npos);
    if (sem_nor.ok) {
        bool unitarias = true;
        for (std::size_t i = 0; i < sem_nor.mesh.vertex_count(); ++i) {
            const float* v = &sem_nor.mesh.vertices[i * kMeshFloatsPerVertex];
            const float len = std::sqrt(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]);
            if (std::fabs(len - 1.0f) > 1e-3f) unitarias = false;
        }
        CHECK(unitarias);
    }

    // 5) versão e modo de primitiva errados
    const std::string p_v1 = "/tmp/opencode/gltf-v1.gltf";
    if (std::FILE* f = std::fopen(p_v1.c_str(), "w")) {
        std::fputs(R"({"asset":{"version":"1.0"},"meshes":[]})", f);
        std::fclose(f);
    }
    const GltfResult v1 = load_gltf_mesh(p_v1);
    CHECK(!v1.ok);
    CHECK(v1.erro.find("versao") != std::string::npos);

    const std::string p_modo = "/tmp/opencode/gltf-modo.gltf";
    if (std::FILE* f = std::fopen(p_modo.c_str(), "w")) {
        std::fputs(R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":12,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAA"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":0},"indices":0,"mode":5}]}],"accessors":[{"bufferView":0,"componentType":5126,"count":1,"type":"VEC3"}],"bufferViews":[{"buffer":0,"byteLength":12}]})", f);
        std::fclose(f);
    }
    const GltfResult modo = load_gltf_mesh(p_modo);
    CHECK(!modo.ok);
    CHECK(modo.erro.find("TRIANGLES") != std::string::npos);

    // 6) data URI: base64 válido decodifica, inválido não
    bool ok = false;
    const std::vector<std::uint8_t> d = decode_data_uri(
        "data:application/octet-stream;base64,AAECAw==", &ok);
    CHECK(ok);
    CHECK(d.size() == 4);
    CHECK(d[0] == 0 && d[1] == 1 && d[2] == 2 && d[3] == 3);
    (void)decode_data_uri("data:application/octet-stream;base64,@@@@", &ok);
    CHECK(!ok);
    CHECK(decode_data_uri("nao-e-data-uri", &ok).empty());
}

// ---- M4 parte 4: glTF com vários meshes, .bin externo, câmera e luz -------------

void test_gltf_cena_completa() {
    using namespace eng;
    const GltfCena c = load_gltf("assets/models/dois-meshes.gltf");
    CHECK(c.ok);
    CHECK(c.erro.empty());
    CHECK(c.meshes.size() == 3);
    CHECK(c.primitivas_total == 4);
    CHECK(c.meshes[2].primitivas.size() == 2);  // duas primitivas no MESMO mesh
    CHECK(c.vertices_total() == 96);            // 4 primitivas x 24 vertices
    CHECK(c.nos.size() == 3);
    CHECK_NEAR(c.nos[0].translacao.x, -1.3f, 1e-4f);
    CHECK_NEAR(c.nos[1].translacao.x, 1.3f, 1e-4f);
    CHECK(c.nos[0].mesh == 0);
    CHECK(c.nos[2].mesh == 2);

    // material por primitiva: cor que o arquivo diz
    CHECK_NEAR(c.meshes[0].primitivas[0].cor.r, 0.92f, 1e-4f);
    CHECK_NEAR(c.meshes[0].primitivas[0].cor.g, 0.12f, 1e-4f);
    CHECK_NEAR(c.meshes[1].primitivas[0].cor.b, 0.95f, 1e-4f);
    CHECK(c.meshes[0].primitivas[0].material == "vermelho");

    // câmera do arquivo (yfov 0,7854 rad = 45 graus)
    CHECK(c.camera.presente);
    CHECK_NEAR(c.camera.yfov_deg, 45.0f, 0.2f);
    CHECK_NEAR(c.camera.znear, 0.2f, 1e-4f);
    CHECK_NEAR(c.camera.zfar, 300.0f, 1e-3f);
    CHECK_NEAR(c.camera.aspecto, 0.0f, 1e-6f);  // não veio no arquivo

    // luz direcional do arquivo
    CHECK(c.luz.presente);
    CHECK_NEAR(c.luz.cor.r, 1.0f, 1e-4f);
    CHECK_NEAR(c.luz.cor.g, 0.92f, 1e-4f);
    CHECK_NEAR(c.luz.intensidade, 1.4f, 1e-4f);
    CHECK_NEAR(glm::length(c.luz.direcao), 1.0f, 1e-3f);
    CHECK_NEAR(c.luz.direcao.y, -0.92f, 0.02f);

    // .bin EXTERNO dá o mesmo resultado do buffer embutido
    const GltfCena ext = load_gltf("assets/models/externo.gltf");
    const GltfCena emb = load_gltf("assets/models/embutido.gltf");
    CHECK(ext.ok);
    CHECK(emb.ok);
    CHECK(ext.erro.empty());
    CHECK(ext.vertices_total() == 24);
    CHECK(ext.vertices_total() == emb.vertices_total());
    CHECK(ext.meshes[0].primitivas[0].mesh.indices.size() ==
          emb.meshes[0].primitivas[0].mesh.indices.size());
    bool identico = true;
    const auto& ve = ext.meshes[0].primitivas[0].mesh.vertices;
    const auto& vb = emb.meshes[0].primitivas[0].mesh.vertices;
    if (ve.size() != vb.size()) identico = false;
    for (std::size_t i = 0; i < ve.size() && i < vb.size(); ++i) {
        if (std::fabs(ve[i] - vb[i]) > 1e-6f) identico = false;
    }
    CHECK(identico);  // diferença zero entre .bin e base64

    // .bin que não existe: erro claro
    const std::string p_quebrado = "/tmp/opencode/gltf-bin-faltando.gltf";
    if (std::FILE* f = std::fopen(p_quebrado.c_str(), "w")) {
        std::fputs(R"({"asset":{"version":"2.0"},"buffers":[{"uri":"nao-existe.bin","byteLength":36}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":0,"mode":4}]}]})", f);
        std::fclose(f);
    }
    const GltfCena quebrado = load_gltf(p_quebrado);
    CHECK(!quebrado.ok);
    CHECK(quebrado.erro.find("buffer externo nao encontrado") != std::string::npos);

    // arquivo sem câmera e sem luz: mantém o padrão e registra no aviso
    const GltfCena simples = load_gltf("assets/models/cubo.gltf");
    CHECK(simples.ok);
    CHECK(!simples.camera.presente);
    CHECK(!simples.luz.presente);
    CHECK(simples.avisos.find("sem camera") != std::string::npos);
    CHECK(simples.avisos.find("sem luz") != std::string::npos);
}

// ---- M5 parte 1: hierarquia de nós e textura por material ---------------------

void test_gltf_hierarquia() {
    using namespace eng;
    const GltfCena c = load_gltf("assets/models/hierarquia.gltf");
    CHECK(c.ok);
    CHECK(c.meshes.size() == 1);
    CHECK(c.nos.size() == 1);        // só o filho tem mesh
    CHECK(c.nos_sem_mesh >= 1);      // o pai não tem mesh e não vira parte
    if (c.nos.empty()) return;
    const GltfCena::No& no = c.nos[0];
    CHECK(no.nome == "filho");

    // Conta à mão: pai = R_y(30°) * escala(2); filho = T(1,0,0).
    // Origem do filho no mundo = R_y(30°) * (2,0,0) = (1.7320, 0, -1.0)
    CHECK_NEAR(no.mundo[3][0], 1.7320508f, 1e-4f);
    CHECK_NEAR(no.mundo[3][1], 0.0f, 1e-4f);
    CHECK_NEAR(no.mundo[3][2], -1.0f, 1e-4f);

    // Canto do cubo (0.5,0.5,0.5) no espaço do filho:
    // mundo * canto = R_y(30°) * (escala 2 * (1.5,0.5,0.5)) = (3.0980, 1.0, -0.6339)
    const Vec4 canto = no.mundo * Vec4(0.5f, 0.5f, 0.5f, 1.0f);
    CHECK_NEAR(canto.x, 3.0980762f, 1e-3f);
    CHECK_NEAR(canto.y, 1.0f, 1e-4f);
    CHECK_NEAR(canto.z, -0.6339746f, 1e-3f);

    // A escala do pai entra: a aresta do cubo dobra de tamanho no mundo.
    const Vec4 a = no.mundo * Vec4(-0.5f, 0.0f, 0.0f, 1.0f);
    const Vec4 b = no.mundo * Vec4(0.5f, 0.0f, 0.0f, 1.0f);
    CHECK_NEAR(glm::length(Vec3(b - a)), 2.0f, 1e-3f);
}

void test_gltf_textura() {
    using namespace eng;
    const GltfCena c = load_gltf("assets/models/texturizado.gltf");
    CHECK(c.ok);
    CHECK(c.meshes.size() == 1);
    CHECK(c.meshes[0].primitivas.size() == 1);
    const GltfPrimitiva& p = c.meshes[0].primitivas[0];
    CHECK(p.imagem.size() > 50);  // bytes do PNG vieram do arquivo ao lado
    CHECK(p.imagem_uri == "xadrez" ||
          p.imagem_uri.find("textura-2x2") != std::string::npos);
    CHECK(p.mesh.tem_uv());
    CHECK(p.mesh.uvs.size() == p.mesh.vertex_count() * 2);
    // UV do primeiro canto da primeira face é (0,1) no arquivo
    CHECK_NEAR(p.mesh.uvs[0], 0.0f, 1e-6f);
    CHECK_NEAR(p.mesh.uvs[1], 1.0f, 1e-6f);

    // decodifica a imagem: 2x2 com quatro cores distintas
    Image img;
    CHECK(decode_image(p.imagem.data(), p.imagem.size(), img));
    CHECK(img.width == 2);
    CHECK(img.height == 2);
    if (img.width == 2 && img.height == 2) {
        const auto px = [&](int x, int y) {
            const std::size_t o = (static_cast<std::size_t>(y) * 2 + x) * 4;
            return std::array<int, 3>{img.rgba[o], img.rgba[o + 1], img.rgba[o + 2]};
        };
        const auto a = px(0, 0), b = px(1, 0), cc = px(0, 1), d = px(1, 1);
        CHECK(a[0] > 200 && a[1] < 60);    // vermelho
        CHECK(b[1] > 150 && b[0] < 60);    // verde
        CHECK(cc[2] > 180 && cc[0] < 80);  // azul
        CHECK(d[0] > 200 && d[1] > 180);   // amarelo
        CHECK((a[0] != b[0]) && (cc[2] != d[2]));
    }

    // imagem que não existe: erro com mensagem (nunca desenhar errado calado)
    const std::string p_quebrada = "/tmp/opencode/gltf-textura-faltando.gltf";
    std::FILE* f = std::fopen("assets/models/texturizado.gltf", "rb");
    std::string texto;
    if (f) {
        char buf[4096];
        std::size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) texto.append(buf, n);
        std::fclose(f);
    }
    const std::size_t pos = texto.find("textura-2x2.png");
    if (pos != std::string::npos) texto.replace(pos, 15, "nao-existe.png0");
    if (std::FILE* out = std::fopen(p_quebrada.c_str(), "w")) {
        std::fputs(texto.c_str(), out);
        std::fclose(out);
    }
    const GltfCena quebrada = load_gltf(p_quebrada);
    CHECK(!quebrada.ok);
    CHECK(quebrada.erro.find("imagem da textura nao carregou") != std::string::npos);
}

// ---- M6 parte 1: demo 3D (movimento, colisão, coleta) -------------------------

void test_demo_mundo() {
    using namespace eng;
    DemoWorld w;
    w.reset(6);
    CHECK(w.total() == 6);
    CHECK(w.restantes() == 6);
    CHECK(w.coletados() == 0);
    CHECK(!w.terminou());
    CHECK(w.caixas().size() == 5);

    // sem comando não anda
    const Vec3 inicio = w.jogador();
    w.tick(1.0f / 60.0f, 0.0f, 0.0f);
    CHECK_NEAR(w.jogador().x, inicio.x, 1e-5f);
    CHECK_NEAR(w.jogador().z, inicio.z, 1e-5f);

    // comando move (e a diagonal não acelera: normaliza)
    w.tick(1.0f / 60.0f, 1.0f, 0.0f);
    CHECK(w.jogador().x > inicio.x);
    DemoWorld d1;
    DemoWorld d2;
    d1.tick(0.1f, 1.0f, 0.0f);         // reto: anda vel*dt = 0,6
    d2.tick(0.1f, 1.0f, 1.0f);         // diagonal: mesma distância total (normaliza)
    CHECK_NEAR(d1.jogador().x, d1.jogador_vel * 0.1f, 1e-4f);
    const float dist_diag = std::sqrt(d2.jogador().x * d2.jogador().x +
                                      d2.jogador().z * d2.jogador().z);
    CHECK_NEAR(dist_diag, d1.jogador_vel * 0.1f, 1e-3f);
    CHECK_NEAR(d2.jogador().x, d2.jogador().z, 1e-4f);  // diagonal simétrica

    // colisão: empurra direto contra a primeira caixa (centro 3,3 meio 1.2) e não entra
    DemoWorld c;
    c.reset(6);
    for (int i = 0; i < 600; ++i) c.tick(1.0f / 60.0f, 0.7071f, 0.7071f);  // na diagonal
    const DemoCaixa& caixa = c.caixas()[0];
    const float dx = std::fabs(c.jogador().x - caixa.centro.x);
    const float dz = std::fabs(c.jogador().z - caixa.centro.z);
    // fora da caixa em pelo menos um eixo (senão atravessou)
    CHECK(dx >= caixa.meio.x + c.jogador_raio - 1e-3f || dz >= caixa.meio.z + c.jogador_raio - 1e-3f);

    // limite do nível: empurra para a direita e para o fundo; não sai
    DemoWorld l;
    l.reset(1);
    for (int i = 0; i < 3000; ++i) l.tick(1.0f / 60.0f, 1.0f, -1.0f);
    CHECK(l.jogador().x <= l.area - l.jogador_raio + 1e-3f);
    CHECK(l.jogador().z >= -(l.area - l.jogador_raio) - 1e-3f);

    // coleta: o bot pega todos e cada um sai da cena
    DemoWorld b;
    b.reset(6);
    long long passos = 0;
    while (!b.terminou() && passos < 20000) {
        float ex = 0.0f, ez = 0.0f;
        b.auto_eixos(ex, ez);
        b.tick(1.0f / 60.0f, ex, ez);
        ++passos;
    }
    CHECK(b.terminou());
    CHECK(b.coletados() == 6);
    CHECK(b.restantes() == 0);
    int marcados = 0;
    for (const DemoItem& it : b.itens()) {
        if (it.coletado) ++marcados;
    }
    CHECK(marcados == 6);  // todos sumiram da cena
    std::printf("  demo: bot coletou %d/%d em %lld ticks (%.1f s)\n", b.coletados(), b.total(),
                passos, static_cast<double>(passos) / 60.0);
    CHECK(passos < 20000);
}

// ---- M6 parte 2: fonte de bitmap do HUD ---------------------------------------

void test_fonte() {
    using namespace eng;
    const Fonte f = make_fonte();
    CHECK(f.atlas.width == kFonteColunas * kFonteCelulaW);
    CHECK(f.atlas.height > 0);
    CHECK(f.chars.size() >= 40);
    CHECK(f.chars.size() == f.uvs.size());
    // tem glifo para o que o HUD escreve
    CHECK(f.indice_de('0') >= 0);
    CHECK(f.indice_de('6') >= 0);
    CHECK(f.indice_de('/') >= 0);
    CHECK(f.indice_de(':') >= 0);
    CHECK(f.indice_de('.') >= 0);
    CHECK(f.indice_de('A') >= 0);
    CHECK(f.indice_de('Z') >= 0);
    CHECK(f.indice_de(' ') >= 0);
    CHECK(f.indice_de('a') == f.indice_de('A'));  // minúscula usa a maiúscula
    CHECK(f.indice_de('~') == -1);                // o que não existe não inventa glifo
    // o atlas tem pixel aceso (o glifo foi mesmo desenhado na textura)
    long long acesos = 0;
    for (std::size_t i = 3; i < f.atlas.rgba.size(); i += 4) {
        if (f.atlas.rgba[i] > 128) ++acesos;
    }
    CHECK(acesos > 100);
    // UV dentro de [0,1] e largura proporcional ao tamanho do texto
    const UvRect uv = f.uvs[static_cast<std::size_t>(f.indice_de('A'))];
    CHECK(uv.u0 >= 0.0f && uv.u1 <= 1.0f && uv.v0 >= 0.0f && uv.v1 <= 1.0f);
    CHECK(f.largura("COLETADOS 0/6", 26.0f) > f.largura("COLETADOS 6", 26.0f));
}

// ---- M5/1: encoder GIF (quantização e arquivo) -------------------------------

void test_gif() {
    using namespace eng;
    // 3-3-2: 8 níveis de R e G, 4 de B
    CHECK(quantizar_332(255, 255, 255) == 255);
    CHECK(quantizar_332(0, 0, 0) == 0);
    CHECK(quantizar_332(255, 0, 0) == ((7 << 5)));
    CHECK(quantizar_332(0, 255, 0) == ((7 << 2)));
    CHECK(quantizar_332(0, 0, 255) == 3);
    // a tabela reconstrói a cor do índice (com erro de quantização conhecido)
    std::uint8_t r = 0, g = 0, b = 0;
    cor_da_entrada_332(quantizar_332(255, 255, 255), r, g, b);
    CHECK(r == 255 && g == 255 && b == 255);
    cor_da_entrada_332(0, r, g, b);
    CHECK(r == 0 && g == 0 && b == 0);

    // arquivo de verdade: 2 quadros 8x6, cabeçalho GIF89a e trailer 0x3B
    const std::string caminho = "/tmp/opencode/teste-gif.gif";
    GifWriter w;
    CHECK(w.abrir(caminho, 8, 6, 10));
    std::vector<std::uint8_t> quadro(8 * 6 * 4);
    for (int i = 0; i < 8 * 6; ++i) {
        quadro[i * 4 + 0] = 200;
        quadro[i * 4 + 1] = 30;
        quadro[i * 4 + 2] = 30;
        quadro[i * 4 + 3] = 255;
    }
    CHECK(w.quadro(quadro.data()));
    for (int i = 0; i < 8 * 6; ++i) {  // segundo quadro: outra cor
        quadro[i * 4 + 0] = 30;
        quadro[i * 4 + 1] = 30;
        quadro[i * 4 + 2] = 200;
    }
    CHECK(w.quadro(quadro.data()));
    CHECK(w.quadros() == 2);
    CHECK(w.fechar());

    std::FILE* f = std::fopen(caminho.c_str(), "rb");
    CHECK(f != nullptr);
    if (f) {
        std::uint8_t cabecalho[6] = {};
        const std::size_t lidos = std::fread(cabecalho, 1, 6, f);
        CHECK(lidos == 6);
        CHECK(std::memcmp(cabecalho, "GIF89a", 6) == 0);
        std::fseek(f, -1, SEEK_END);
        int ultimo = std::fgetc(f);
        CHECK(ultimo == 0x3B);  // trailer
        std::fseek(f, 0, SEEK_END);
        const long tamanho = std::ftell(f);
        CHECK(tamanho > 800);   // 768 da tabela de cores + descritores + dados
        std::fclose(f);
        std::printf("  gif: 2 quadros 8x6, arquivo de %ld bytes\n", tamanho);
    }
}

// ---- M5/2: skin e animação (conta à mão) --------------------------------------

void test_skin_animacao() {
    using namespace eng;
    ModeloAnimado m;
    CHECK(m.carregar("assets/models/boneco-skin.gltf"));
    if (!m.ok()) return;
    CHECK(m.skins() == 1);
    CHECK(m.animacoes() == 1);
    CHECK(m.nome_animacao() == "levanta");
    CHECK_NEAR(m.duracao(), 2.0f, 1e-4f);

    const GltfCena cena = load_gltf("assets/models/boneco-skin.gltf");
    CHECK(cena.ok);
    CHECK(cena.skins.size() == 1);
    CHECK(cena.skins[0].juntas.size() == 2);
    CHECK(cena.skins[0].juntas[0] == 1);
    CHECK(cena.skins[0].juntas[1] == 2);
    CHECK(cena.animacoes.size() == 1);
    CHECK(cena.animacoes[0].canais.size() == 1);
    CHECK(cena.animacoes[0].canais[0].caminho == GltfCaminho::Rotacao);
    const GltfPrimitiva& prim = cena.meshes[0].primitivas[0];
    CHECK(prim.tem_skin());
    CHECK(prim.joints.size() == prim.mesh.vertex_count() * 4);

    // Nó da malha = 3 (o que tem mesh 0 e skin 0)
    int no_malha = -1, skin = -1;
    for (const auto& nd : m.nos_com_mesh()) {
        no_malha = nd.no;
        skin = nd.skin;
        break;
    }
    CHECK(no_malha == 3);
    CHECK(skin == 0);

    // skin(j1) = T(1,0,0) * Rz(theta) * T(-1,0,0)
    const auto vert = [&](float t, int i) {
        m.avaliar(t);
        const MeshData d = m.deformar(prim, skin, no_malha);
        return Vec3(d.vertices[static_cast<std::size_t>(i) * 6 + 0],
                    d.vertices[static_cast<std::size_t>(i) * 6 + 1],
                    d.vertices[static_cast<std::size_t>(i) * 6 + 2]);
    };

    // t = 0: repouso
    Vec3 v4 = vert(0.0f, 4);  // (2, -0,25, 0) na junta 1
    CHECK_NEAR(v4.x, 2.0f, 1e-4f);
    CHECK_NEAR(v4.y, -0.25f, 1e-4f);
    Vec3 v2 = vert(0.0f, 2);  // (1,5, -0,25, 0) meio a meio
    CHECK_NEAR(v2.x, 1.5f, 1e-4f);
    Vec3 v0 = vert(0.0f, 0);  // (0, -0,25, 0) só na junta 0
    CHECK_NEAR(v0.x, 0.0f, 1e-4f);

    // t = 1 s: 90 graus -> Rz(90)*(x-1, y) + (1,0)
    v4 = vert(1.0f, 4);  // Rz(90)*(1,-0,25) = (0,25, 1) -> (1,25, 1)
    CHECK_NEAR(v4.x, 1.25f, 1e-3f);
    CHECK_NEAR(v4.y, 1.0f, 1e-3f);
    v2 = vert(1.0f, 2);  // 0,5*(1,5,-0,25) + 0,5*(1,25, 0,5) = (1,375, 0,125)
    CHECK_NEAR(v2.x, 1.375f, 1e-3f);
    CHECK_NEAR(v2.y, 0.125f, 1e-3f);
    v0 = vert(1.0f, 0);  // junta 0 não se move
    CHECK_NEAR(v0.x, 0.0f, 1e-4f);

    // quase t = 2 s: 180 graus -> Rz(180)*(x-1,y) + (1,0). Uso 1,9999 porque o loop
    // fecha exatamente em t = duração (t=2 cai de volta no início).
    v4 = vert(1.9999f, 4);  // Rz(180)*(1,-0,25) = (-1, 0,25) -> (0, 0,25)
    CHECK_NEAR(v4.x, 0.0f, 2e-3f);
    CHECK_NEAR(v4.y, 0.25f, 2e-3f);
    v2 = vert(1.9999f, 2);  // 0,5*(1,5,-0,25) + 0,5*(0,5,0,25) = (1,0, 0)
    CHECK_NEAR(v2.x, 1.0f, 2e-3f);
    CHECK_NEAR(v2.y, 0.0f, 2e-3f);

    // o loop é explícito: t = 2 s volta para t = 0
    const Vec3 no_fim = vert(2.0f, 4);
    const Vec3 no_inicio = vert(0.0f, 4);
    CHECK_NEAR(glm::length(no_fim - no_inicio), 0.0f, 1e-3f);

    // A prova que importa: sem skin o valor seria o do repouso — o teste tem que notar.
    m.avaliar(1.0f);
    const MeshData com_skin = m.deformar(prim, skin, no_malha);
    const MeshData sem_skin = m.deformar(prim, -1, no_malha);  // skin inválido = cópia
    const Vec3 a(com_skin.vertices[4 * 6 + 0], com_skin.vertices[4 * 6 + 1],
                 com_skin.vertices[4 * 6 + 2]);
    const Vec3 b(sem_skin.vertices[4 * 6 + 0], sem_skin.vertices[4 * 6 + 1],
                 sem_skin.vertices[4 * 6 + 2]);
    CHECK(glm::length(a - b) > 0.5f);  // ignorar o skin daria erro de 1,25 unidade
    std::printf("  skin: t=1 veio (%.4f, %.4f) e sem skin seria (%.4f, %.4f)\n", a.x, a.y, b.x,
                b.y);

    // Orientacao (M5/6b): a normal geometrica de cada triangulo tem que concordar com a
    // normal declarada. O gerador antigo tinha o index buffer invertido (normal em -z com a
    // declarada em +z) e o back-face culling comia quase toda a fita.
    {
        const GltfCena geo = load_gltf("assets/models/boneco-skin.gltf");
        CHECK(geo.meshes.size() == 1);
        const auto& gprim = geo.meshes[0].primitivas[0];
        const auto& vs = gprim.mesh.vertices;
        const auto& is = gprim.mesh.indices;
        CHECK(is.size() >= 6);
        int inversos = 0;
        float menor = 1.0f;
        for (std::size_t t = 0; t + 2 < is.size(); t += 3) {
            const auto p0 = Vec3(vs[is[t] * 6 + 0], vs[is[t] * 6 + 1], vs[is[t] * 6 + 2]);
            const auto p1 = Vec3(vs[is[t + 1] * 6 + 0], vs[is[t + 1] * 6 + 1], vs[is[t + 1] * 6 + 2]);
            const auto p2 = Vec3(vs[is[t + 2] * 6 + 0], vs[is[t + 2] * 6 + 1], vs[is[t + 2] * 6 + 2]);
            const Vec3 geo_n = glm::normalize(glm::cross(p1 - p0, p2 - p0));
            const Vec3 decl_n =
                glm::normalize(Vec3(vs[is[t] * 6 + 3], vs[is[t] * 6 + 4], vs[is[t] * 6 + 5]));
            const float d = glm::dot(geo_n, decl_n);
            menor = d < menor ? d : menor;
            if (d <= 0.0f) ++inversos;
        }
        std::printf("  winding: %d de %zu triangulos invertidos | menor dot = %.3f\n", inversos,
                    is.size() / 3, menor);
        CHECK(inversos == 0);   // falhava com o IDX antigo (dot = -0,75)
        CHECK(menor > 0.2f);
    }

    // loop: t = 2,5 s equivale a 0,5 s
    const Vec3 v_meio = vert(0.5f, 4);
    const Vec3 v_loop = vert(2.5f, 4);
    CHECK_NEAR(glm::length(v_meio - v_loop), 0.0f, 1e-3f);
}

}  // namespace

int main() {
    // Rascunho dos testes: o diretório é criado aqui, não herdado da máquina do autor
    // (antes o /tmp/opencode só existia nela e 35 testes falhavam num clone limpo).
    std::error_code ec_fs;
    std::filesystem::create_directories("/tmp/opencode", ec_fs);
    if (ec_fs) std::fprintf(stderr, "aviso: nao consegui criar /tmp/opencode: %s\n", ec_fs.message().c_str());
    test_loop_60hz();
    test_loop_cap();
    test_arena();
    test_profiler();
    test_math();
    test_input();
    test_collision();
    test_pong();
    test_pong_bounce_side();
    test_camera2d();
    test_atlas();
    test_sprite_batch();
    test_null_renderer();
    test_demo_scene();
    test_scene_basico();
    test_scene_json_roundtrip();
    test_scene_json_tolerancia();
    test_editor_estado();
    test_sprite_rotacao();
    test_undo();
    test_scene_json_limites();
    test_probe_classificador();
    test_editor_dirty();
    test_gizmo_translate();
    test_hot_reload();
    test_painel_para_mundo();
    test_gizmo_rotacao_escala();
    test_reciclagem_de_id();
    test_multi_selecao();
    test_stop_play_restaura();
    test_asset_watcher();
    test_camera3d();
    test_mesh_dados();
    test_gltf();
    test_gltf_cena_completa();
    test_gltf_hierarquia();
    test_gltf_textura();
    test_demo_mundo();
    test_fonte();
    test_gif();
    test_skin_animacao();
    std::printf("%d passaram, %d falharam\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
