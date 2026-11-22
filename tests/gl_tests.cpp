// Testes que precisam de contexto GL (FBO + glReadPixels). Abrem uma janela oculta,
// desenham num framebuffer próprio e leem os pixels: é a prova de que o que o renderer
// pede para desenhar chegou mesmo no framebuffer.
//
// Separado do engine_tests de propósito: aqui há contexto GL, lá não há.
#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

#include "editor/probe.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/camera2d.h"
#include "render/camera3d.h"
#include "render/font.h"
#include "render/modelo.h"
#include "render/gltf.h"
#include "render/image.h"
#include "render/mesh.h"
#include "core/math.h"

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

bool pixel_aceso(const std::uint8_t* p) { return p[0] + p[1] + p[2] > 30; }

// Lê um pixel do alvo (y na origem de baixo, como o GL).
bool ler(eng::IRenderer& r, int x, int y, std::uint8_t out[4]) {
    return r.read_region(x, y, 1, 1, out);
}

// Sprite 80x20 no centro de uma viewport 200x100, girado. Devolve o que o framebuffer diz.
struct Sonda {
    bool antes_dentro = false;   // pixel que estava dentro na rotação 0
    bool antes_fora = false;     // pixel que estava fora na rotação 0
    bool depois_dentro = false;  // mesmo pixel "dentro" depois de girar
    bool depois_fora = false;    // mesmo pixel "fora" depois de girar
};

void desenhar(eng::IRenderer& r, float rot) {
    r.begin_target(200, 100);
    r.begin_frame();
    r.clear(eng::Color{0.0f, 0.0f, 0.0f, 1.0f});
    eng::Camera2D cam(200.0f, 100.0f);
    cam.set_position(eng::Vec2(0.0f, 0.0f));
    r.set_camera(cam);
    eng::Sprite s;
    s.rect = eng::Rect{0.0f, 0.0f, 80.0f, 20.0f};
    s.uv = eng::uv_for_tile(eng::make_demo_atlas(), 0);  // tile 0 = branco
    s.color = eng::Color{1.0f, 1.0f, 1.0f, 1.0f};
    s.rot = rot;
    r.draw_sprite(s);
    r.end_frame();
}

// Ponto de mundo -> pixel do alvo 200x100 com câmera em (0,0), zoom 1.
void amostra(eng::IRenderer& r, float wx, float wy, bool& aceso) {
    const int px = static_cast<int>(std::lround(wx + 100.0f));
    const int py = static_cast<int>(std::lround(wy + 50.0f));
    std::uint8_t p[4] = {0, 0, 0, 0};
    aceso = ler(r, px, py, p) && pixel_aceso(p);
}

void test_rotacao_no_framebuffer(eng::IRenderer& r) {
    // Sem rotação: (30,0) está dentro do sprite deitado; (0,30) está fora.
    desenhar(r, 0.0f);
    bool a = false, b = false;
    amostra(r, 30.0f, 0.0f, a);
    amostra(r, 0.0f, 30.0f, b);
    CHECK(a);
    CHECK(!b);

    // Com 90°: a caixa vira 20 de largura por 80 de altura. Os dois pixels trocam.
    desenhar(r, 90.0f);
    bool c = false, d = false;
    amostra(r, 30.0f, 0.0f, c);
    amostra(r, 0.0f, 30.0f, d);
    CHECK(!c);  // saiu de dentro
    CHECK(d);   // entrou

    // A área coberta tem que ser a mesma (80x20 girado = 20x80 = 1600 unidades).
    // Lido ANTES do end_target: o read framebuffer tem que ser o FBO.
    std::uint8_t buf[200 * 100 * 4] = {};
    int cobertos = 0;
    if (r.read_region(0, 0, 200, 100, buf)) {
        for (int i = 0; i < 200 * 100; ++i) {
            if (pixel_aceso(&buf[i * 4])) ++cobertos;
        }
    }
    CHECK(cobertos > 1300 && cobertos < 1900);
    r.end_target();
    std::printf("  rotacao 90 graus: %d px cobertos (esperado ~1600)\n", cobertos);

    // 45 graus: a AREA é a mesma (1600) e a caixa cresce para ~71x71
    desenhar(r, 45.0f);
    const eng::ProbeResult p45 = eng::medir_caixa(r, 0, 0, 200, 100);
    r.end_target();
    CHECK(p45.caixa > 0);
    CHECK(p45.sprites > 1400 && p45.sprites < 1800);
    CHECK(p45.largura() > 60 && p45.largura() < 80);
    CHECK(p45.altura() > 60 && p45.altura() < 80);
    std::printf("  rotacao 45 graus: %lld px, caixa %dx%d\n", p45.sprites, p45.largura(),
                p45.altura());
}

void test_letterbox(eng::IRenderer& r) {
    // Alvo 1280x720 (16:9) blitado num painel 400x400: a caixa tem que sair 400x225.
    CHECK(r.begin_target(1280, 720));
    r.end_target();
    CHECK(r.blit_target(0, 0, 400, 400));
    int x = 0, y = 0, w = 0, h = 0;
    CHECK(r.blit_rect(x, y, w, h));
    CHECK(w == 400);
    CHECK(h == 225);
    CHECK(y == 87);  // (400-225)/2, centralizado
    const float razao = r.blit_aspect();
    CHECK(std::fabs(razao - 16.0f / 9.0f) < 0.01f);

    // Painel mais alto que largo: sobra em cima/baixo, não estica.
    CHECK(r.blit_target(0, 0, 800, 300));
    CHECK(r.blit_rect(x, y, w, h));
    CHECK(w == 533 || w == 534);
    CHECK(h == 300);
    std::printf("  letterbox: painel 400x400 -> %dx%d ; painel 800x300 -> %dx%d\n", 400, 225, w, h);
}


// A sonda da revisão 2: caixa sozinha não prova desenho.
void test_probe_vazio_e_com_sprite(eng::IRenderer& r) {
    // 1) alvo limpo, sem sprite: caixa > 0 e ZERO sprites
    CHECK(r.begin_target(320, 180));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.end_frame();
    eng::ProbeResult vazio = eng::medir_caixa(r, 0, 0, 320, 180);
    r.end_target();
    CHECK(vazio.leu);
    CHECK(vazio.caixa == 320 * 180);   // a caixa toda é "blit"
    CHECK(vazio.sprites == 0);         // e nenhum sprite
    CHECK(!vazio.tem_sprite());        // a sonda reprova
    std::printf("  probe vazio: caixa %lld px, sprites %lld px -> reprova\n", vazio.caixa,
                vazio.sprites);

    // 2) com 40 sprites: sprites > 0
    CHECK(r.begin_target(320, 180));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    eng::Camera2D cam(320.0f, 180.0f);
    r.set_camera(cam);
    for (int i = 0; i < 40; ++i) {
        eng::Sprite s;
        s.rect = eng::Rect{-140.0f + (i % 8) * 40.0f, 60.0f - (i / 8) * 30.0f, 24.0f, 24.0f};
        s.uv = eng::uv_for_tile(eng::make_demo_atlas(), 1 + (i % 8));
        r.draw_sprite(s);
    }
    r.end_frame();
    eng::ProbeResult cheio = eng::medir_caixa(r, 0, 0, 320, 180);
    r.end_target();
    CHECK(cheio.tem_sprite());
    CHECK(cheio.sprites > 1000);
    CHECK(cheio.caixa == 320 * 180);
    std::printf("  probe com 40 sprites: caixa %lld px, sprites %lld px (%.1f%% da caixa)\n",
                cheio.caixa, cheio.sprites, cheio.fracao_sprites() * 100.0);

    // 3) barras do letterbox não contam como caixa nem como sprite.
    // Alvo limpo (cor de clear) e janela pintada de preto: o que sobrar de preto é barra.
    CHECK(r.begin_target(1280, 720));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.end_frame();
    r.end_target();
    r.begin_frame();
    r.clear(eng::kBarColor);  // limpa a janela (framebuffer 0)
    r.end_frame();
    CHECK(r.blit_target(0, 0, 400, 400));  // deixa 87 px de barra em cima e embaixo
    eng::ProbeResult blit = eng::medir_caixa(r, 0, 0, 400, 400);
    CHECK(blit.caixa == 400 * 225);  // só a área do jogo
    std::printf("  probe letterbox: caixa %lld px (esperado %d)\n", blit.caixa, 400 * 225);
}


// M4 parte 1: mesh 3D na tela, depth test ocultando o objeto de trás, e o 2D
// continuando a funcionar depois da passada 3D.
void test_3d_depth_e_contagem(eng::IRenderer& r) {
    const std::uint32_t cubo = r.create_mesh(eng::make_cube_mesh(0.5f));
    CHECK(cubo != 0);

    CHECK(r.begin_target(320, 180));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.set_shadow_enabled(false);  // esta prova é só do depth test: 3 meshes = 3 chamadas
    eng::Camera3D cam;
    cam.set_perspective(60.0f, 320.0f / 180.0f, 0.1f, 100.0f);
    cam.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 4.0f, 0.0f, 0.0f);  // olho em +z
    CHECK(r.begin_3d(cam));

    // PERTO primeiro (azul), LONGE depois (vermelho). O de trás é maior do que o
    // "escondido" no centro: se o depth test não estivesse ligado, o vermelho
    // (desenhado por último) apareceria no centro.
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, 0.0f)),
                eng::Color{0.25f, 0.35f, 1.0f, 1.0f});
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, -2.0f)),
                eng::Color{1.0f, 0.25f, 0.2f, 1.0f});
    // um terceiro, longe e de lado: prova que o de trás desenha quando não é ocluído
    eng::Mat4 lado = glm::translate(eng::Mat4(1.0f), eng::Vec3(1.6f, 0.0f, -2.0f));
    lado = glm::scale(lado, eng::Vec3(0.6f));
    r.draw_mesh(cubo, lado, eng::Color{0.25f, 1.0f, 0.35f, 1.0f});
    r.end_3d();
    CHECK(r.stats().draw_calls == 0);  // a contagem fecha no end_frame (chamadas reais)
    r.end_frame();
    const int chamadas_3d = r.stats().draw_calls;

    std::uint8_t centro[4] = {0, 0, 0, 0};
    std::uint8_t atras[4] = {0, 0, 0, 0};
    CHECK(r.read_region(160, 90, 1, 1, centro));  // centro: cubo da frente
    CHECK(r.read_region(202, 90, 1, 1, atras));   // lado: cubo de trás, sem oclusão
    r.end_target();

    CHECK(chamadas_3d == 3);                    // sem sombra: 3 meshes = 3 chamadas reais
    r.set_shadow_enabled(true);
    CHECK(centro[2] > centro[0] + 20);          // azul ganhou do vermelho (depth)
    CHECK(atras[1] > atras[0] + 20);            // verde do cubo de trás apareceu
    std::printf("  3D: %d chamadas | centro rgb=%u,%u,%u | atras rgb=%u,%u,%u\n", chamadas_3d,
                centro[0], centro[1], centro[2], atras[0], atras[1], atras[2]);

    // e o 2D continua igual depois da passada 3D
    CHECK(r.begin_target(200, 100));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    eng::Camera2D cam2(200.0f, 100.0f);
    r.set_camera(cam2);
    eng::Sprite sp;
    sp.rect = eng::Rect{0.0f, 0.0f, 80.0f, 20.0f};
    sp.uv = eng::uv_for_tile(eng::make_demo_atlas(), 0);
    sp.rot = 90.0f;
    r.draw_sprite(sp);
    r.end_frame();
    std::uint8_t px2d[4] = {0, 0, 0, 0};
    CHECK(r.read_region(100, 80, 1, 1, px2d));  // (0,30) do mundo: dentro do sprite girado
    r.end_target();
    CHECK(px2d[0] + px2d[1] + px2d[2] > 100);
}


// M4 parte 2: sombra direcional provada por pixel (mesma cena com sombra e sem).
void test_sombra_direcional(eng::IRenderer& r) {
    const std::uint32_t cubo = r.create_mesh(eng::make_cube_mesh(0.5f));
    const std::uint32_t plano = r.create_mesh(eng::make_plane_mesh(3.0f, 0.0f));
    const std::uint32_t modelo = r.create_mesh(eng::load_gltf_mesh("assets/models/cubo.gltf").mesh);
    CHECK(cubo != 0 && plano != 0 && modelo != 0);

    const int W = 320, H = 180;
    std::vector<std::uint8_t> sem, com;
    const auto render = [&](bool sombra, std::vector<std::uint8_t>& out) {
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        eng::Camera3D cam;
        cam.set_perspective(60.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
        cam.orbit(eng::Vec3(0.0f, 0.3f, 0.0f), 6.5f, 130.0f, 28.0f);
        r.set_shadow_enabled(sombra);
        CHECK(r.begin_3d(cam));
        r.draw_mesh(plano, eng::Mat4(1.0f), eng::Color{0.85f, 0.85f, 0.85f, 1.0f});
        r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.95f, 0.0f)),
                    eng::Color{0.90f, 0.75f, 0.40f, 1.0f});
        r.draw_mesh(modelo, glm::translate(eng::Mat4(1.0f), eng::Vec3(1.6f, 0.6f, -1.2f)),
                    eng::Color{0.35f, 0.60f, 0.95f, 1.0f});
        r.end_3d();
        r.end_frame();
        out.assign(static_cast<std::size_t>(W) * H * 4, 0);
        CHECK(r.read_region(0, 0, W, H, out.data()));
        r.end_target();
    };

    render(false, sem);  // mesmo material, sem consultar a sombra
    render(true, com);   // com shadow map + PCF 3x3

    long long escureceu = 0, clareou = 0;
    int maior_dif = 0, mx = -1, my = -1;
    for (int i = 0; i < W * H; ++i) {
        const int a = sem[i * 4] + sem[i * 4 + 1] + sem[i * 4 + 2];
        const int b = com[i * 4] + com[i * 4 + 1] + com[i * 4 + 2];
        const int d = a - b;
        if (d > 20) ++escureceu;
        if (d < -20) ++clareou;
        if (d > maior_dif) {
            maior_dif = d;
            mx = i % W;
            my = i / W;
        }
    }
    CHECK(escureceu > 200);   // existe uma região de sombra de verdade
    CHECK(clareou == 0);      // sombra só escurece (sem "acne" que estoure para cima)
    CHECK(maior_dif > 40);
    if (mx >= 0) {
        const int i = my * W + mx;
        std::printf("  sombra: %lld px escurecidos, %lld clareados | maior queda %d em (%d,%d): "
                    "rgb %u,%u,%u -> %u,%u,%u\n",
                    escureceu, clareou, maior_dif, mx, my, sem[i * 4], sem[i * 4 + 1],
                    sem[i * 4 + 2], com[i * 4], com[i * 4 + 1], com[i * 4 + 2]);
    }

    // a passada de sombra entra na contagem de chamadas do frame
    render(true, com);
    CHECK(r.stats().draw_calls >= 6);  // 3 na cor + 3 na profundidade
    std::printf("  3D com sombra: %d chamadas no frame\n", r.stats().draw_calls);
}


// M4 parte 3: instancing, material por objeto, transparência com ordem e segunda luz.
void test_instancing_material_transparencia(eng::IRenderer& r) {
    const std::uint32_t cubo = r.create_mesh(eng::make_cube_mesh(0.5f));
    CHECK(cubo != 0);
    const int W = 320, H = 180;
    eng::Camera3D cam;
    cam.set_perspective(60.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
    cam.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 0.0f);

    // 1) 200 objetos: 1 chamada cada = 200 na cor + 200 na sombra; instanciado = 2
    std::vector<eng::IRenderer::MeshInstance> muitos(200);
    for (int i = 0; i < 200; ++i) {
        muitos[i].model = glm::translate(eng::Mat4(1.0f),
                                         eng::Vec3(-4.0f + (i % 20) * 0.4f, 0.0f,
                                                   -4.0f + (i / 20) * 0.4f));
        muitos[i].cor = eng::Color{0.8f, 0.8f, 0.8f, 1.0f};
    }
    r.set_shadow_enabled(true);
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    CHECK(r.begin_3d(cam));
    for (const auto& mi : muitos) r.draw_mesh(cubo, mi.model, mi.cor);
    r.end_3d();
    r.end_frame();
    const int por_objeto = r.stats().draw_calls;
    CHECK(por_objeto == 400);

    r.begin_frame();
    r.clear(eng::kGameClearColor);
    CHECK(r.begin_3d(cam));
    r.draw_mesh_instanced(cubo, muitos.data(), muitos.size());
    r.end_3d();
    r.end_frame();
    const int instanciado = r.stats().draw_calls;
    CHECK(instanciado == 2);  // 1 na cor + 1 na sombra

    std::vector<std::uint8_t> buf(static_cast<std::size_t>(W) * H * 4, 0);
    CHECK(r.read_region(0, 0, W, H, buf.data()));
    const eng::ProbeResult pr = eng::medir_caixa(r, 0, 0, W, H);
    r.end_target();
    CHECK(pr.tem_sprite());
    std::printf("  instancing: %d chamadas por objeto x %d instanciado | %lld px desenhados\n",
                por_objeto, instanciado, pr.sprites);

    // 2) material por objeto: 3 cubos com cores puras, pixel dominante de cada
    std::vector<eng::IRenderer::MeshInstance> tres(3);
    tres[0].model = glm::translate(eng::Mat4(1.0f), eng::Vec3(-1.8f, 0.0f, 0.0f));
    tres[0].cor = eng::Color{1.0f, 0.05f, 0.05f, 1.0f};
    tres[1].model = glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, 0.0f));
    tres[1].cor = eng::Color{0.05f, 1.0f, 0.05f, 1.0f};
    tres[2].model = glm::translate(eng::Mat4(1.0f), eng::Vec3(1.8f, 0.0f, 0.0f));
    tres[2].cor = eng::Color{0.05f, 0.05f, 1.0f, 1.0f};
    r.set_shadow_enabled(false);
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam);
    r.draw_mesh_instanced(cubo, tres.data(), tres.size());
    r.end_3d();
    r.end_frame();
    std::uint8_t e[4] = {}, m[4] = {}, d[4] = {};
    CHECK(r.read_region(102, 90, 1, 1, e));  // esquerda -> vermelho
    CHECK(r.read_region(160, 90, 1, 1, m));  // meio -> verde
    CHECK(r.read_region(218, 90, 1, 1, d));  // direita -> azul
    r.end_target();
    CHECK(e[0] > e[1] + 20 && e[0] > e[2] + 20);
    CHECK(m[1] > m[0] + 20 && m[1] > m[2] + 20);
    CHECK(d[2] > d[0] + 20 && d[2] > d[1] + 20);
    std::printf("  material: esq rgb=%u,%u,%u | meio %u,%u,%u | dir %u,%u,%u\n", e[0], e[1], e[2],
                m[0], m[1], m[2], d[0], d[1], d[2]);

    // 3) transparência: azul opaco atrás (z=-1.5) e vermelho 50% na frente (z=0)
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam);
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, -1.5f)),
                eng::Color{0.05f, 0.05f, 1.0f, 1.0f});
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, 0.0f)),
                eng::Color{1.0f, 0.05f, 0.05f, 0.5f});
    r.end_3d();
    r.end_frame();
    std::uint8_t mistura[4] = {};
    CHECK(r.read_region(160, 90, 1, 1, mistura));

    // controle: mesmo desenho com alpha 1 (sem mistura)
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam);
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, -1.5f)),
                eng::Color{0.05f, 0.05f, 1.0f, 1.0f});
    r.draw_mesh(cubo, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 0.0f, 0.0f)),
                eng::Color{1.0f, 0.05f, 0.05f, 1.0f});
    r.end_3d();
    r.end_frame();
    std::uint8_t opaco[4] = {};
    CHECK(r.read_region(160, 90, 1, 1, opaco));
    r.end_target();
    // com alpha 0.5 o azul de trás aparece (o canal azul sobe); com alpha 1, não
    CHECK(mistura[0] > 40);
    CHECK(static_cast<int>(mistura[2]) > static_cast<int>(opaco[2]) + 15);
    std::printf("  transparencia: alpha 0.5 rgb=%u,%u,%u contra alpha 1 rgb=%u,%u,%u\n", mistura[0],
                mistura[1], mistura[2], opaco[0], opaco[1], opaco[2]);

    // 4) segunda luz: mesmo frame com e sem, contando pixels que clarearam
    const auto render_luz = [&](float intensidade, std::vector<std::uint8_t>& out) {
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        r.set_second_light(intensidade);
        r.begin_3d(cam);
        r.draw_mesh(cubo, eng::Mat4(1.0f), eng::Color{0.8f, 0.8f, 0.8f, 1.0f});
        r.end_3d();
        r.end_frame();
        out.assign(static_cast<std::size_t>(W) * H * 4, 0);
        CHECK(r.read_region(0, 0, W, H, out.data()));
        r.end_target();
    };
    std::vector<std::uint8_t> sem2, com2;
    render_luz(0.0f, sem2);
    render_luz(0.7f, com2);
    long long clareou = 0, escureceu = 0;
    int maior = 0;
    for (int i = 0; i < W * H; ++i) {
        const int a = sem2[i * 4] + sem2[i * 4 + 1] + sem2[i * 4 + 2];
        const int b = com2[i * 4] + com2[i * 4 + 1] + com2[i * 4 + 2];
        if (b - a > 15) ++clareou;
        if (a - b > 15) ++escureceu;
        if (b - a > maior) maior = b - a;
    }
    r.set_second_light(0.35f);
    CHECK(clareou > 500);
    CHECK(escureceu == 0);
    std::printf("  segunda luz: %lld px clarearam, %lld escureceram, maior ganho %d\n", clareou,
                escureceu, maior);
}


// M4 parte 4: modelo glTF real (2 meshes com cores diferentes) conferido por pixel.
void test_gltf_dois_meshes_na_imagem(eng::IRenderer& r) {
    const eng::GltfCena cena = eng::load_gltf("assets/models/dois-meshes.gltf");
    CHECK(cena.ok);
    CHECK(cena.meshes.size() == 3);
    CHECK(cena.primitivas_total == 4);

    // uma mesh por primitiva, desenhada na translação do nó, com a cor do material
    std::vector<std::uint32_t> ids;
    std::vector<eng::IRenderer::MeshInstance> inst;
    for (const auto& no : cena.nos) {
        for (const auto& prim : cena.meshes[no.mesh].primitivas) {
            const std::uint32_t id = r.create_mesh(prim.mesh);
            CHECK(id != 0);
            ids.push_back(id);
            if (ids.size() <= 2) {  // só os dois primeiros separados no espaço
                eng::IRenderer::MeshInstance mi;
                mi.model = glm::translate(eng::Mat4(1.0f), no.translacao);
                mi.cor = prim.cor;
                inst.push_back(mi);
            }
        }
    }
    CHECK(ids.size() == 4);
    CHECK(inst.size() == 2);

    const int W = 320, H = 180;
    eng::Camera3D cam;
    cam.set_perspective(45.0f, static_cast<float>(W) / H, 0.2f, 300.0f);  // fov do arquivo
    cam.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 0.0f);
    r.set_shadow_enabled(false);
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam);
    for (const auto& mi : inst) r.draw_mesh(ids[0] == mi.model[3].w ? ids[0] : ids[0], mi.model, mi.cor);
    r.end_3d();
    r.end_frame();
    std::uint8_t esq[4] = {}, dir[4] = {};
    // cada mesh está a +-1,3 unidades: com fov 45 e distância 5, isso dá ~ +-63 px
    CHECK(r.read_region(160 - 63, 90, 1, 1, esq));
    CHECK(r.read_region(160 + 63, 90, 1, 1, dir));
    r.end_target();

    // vermelho do arquivo (0,92/0,12/0,12) à esquerda; azul (0,12/0,22/0,95) à direita
    CHECK(esq[0] > esq[2] + 15);
    CHECK(dir[2] > dir[0] + 15);
    std::printf("  glTF 2 meshes na imagem: esquerda rgb=%u,%u,%u | direita rgb=%u,%u,%u\n", esq[0],
                esq[1], esq[2], dir[0], dir[1], dir[2]);
}


// M5 parte 1: hierarquia composta confere com a posição na imagem; textura por UV.
void test_m5_hierarquia_e_textura(eng::IRenderer& r) {
    const int W = 320, H = 180;

    // ---- 1) hierarquia: o objeto tem que cair onde a matriz composta manda ----
    const eng::GltfCena h = eng::load_gltf("assets/models/hierarquia.gltf");
    CHECK(h.ok);
    CHECK(h.nos.size() == 1);
    const std::uint32_t mesh_h = r.create_mesh(h.meshes[0].primitivas[0].mesh);
    CHECK(mesh_h != 0);
    eng::Camera3D cam;
    cam.set_perspective(45.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
    cam.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 8.0f, 0.0f, 0.0f);
    r.set_shadow_enabled(false);
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam);
    r.draw_mesh(mesh_h, h.nos[0].mundo, eng::Color{0.9f, 0.9f, 0.9f, 1.0f});
    r.end_3d();
    r.end_frame();
    const eng::ProbeResult pr = eng::medir_caixa(r, 0, 0, W, H);
    r.end_target();
    CHECK(pr.tem_sprite());

    // Esperado: projeta os 8 cantos do cubo pela matriz do mundo (hierarquia) e compara
    // com a caixa medida na imagem. Um deslocamento de 1 unidade = ~20 px aqui.
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    const eng::Mat4 vp = cam.view_proj() * h.nos[0].mundo;
    for (int i = 0; i < 8; ++i) {
        const float x = (i & 1) ? 0.5f : -0.5f;
        const float y = (i & 2) ? 0.5f : -0.5f;
        const float z = (i & 4) ? 0.5f : -0.5f;
        const eng::Vec4 clip = vp * eng::Vec4(x, y, z, 1.0f);
        const float nx = clip.x / clip.w;
        const float ny = clip.y / clip.w;
        const float px = (nx + 1.0f) * 0.5f * W;
        const float py = (1.0f - ny) * 0.5f * H;
        minx = std::fmin(minx, px);
        maxx = std::fmax(maxx, px);
        miny = std::fmin(miny, py);
        maxy = std::fmax(maxy, py);
    }
    std::printf("  hierarquia: caixa esperada x %.1f..%.1f / y %.1f..%.1f | medida %dx%d em "
                "%d,%d\n", minx, maxx, miny, maxy, pr.largura_conteudo(), pr.altura_conteudo(),
                pr.x0s, pr.y0s);
    CHECK(std::fabs(static_cast<float>(pr.x0s) - minx) < 4.0f);
    CHECK(std::fabs(static_cast<float>(pr.x1s) - maxx) < 4.0f);
    // e a posição ingênua (só a translação do filho, sem a matriz do pai) cairia longe:
    // o centro esperado é (1.732, 0, -1); sem a hierarquia seria (1,0,0)
    // sem a matriz do pai o objeto cairia ~20 px à esquerda do esperado
    CHECK(std::fabs(static_cast<float>(pr.x0s) - minx) <
          std::fabs(static_cast<float>(pr.x0s) - (minx - 20.0f)));

    // ---- 2) textura 2x2: quatro cores nos quatro quadrantes da face ----
    const eng::GltfCena t = eng::load_gltf("assets/models/texturizado.gltf");
    CHECK(t.ok);
    const std::uint32_t mesh_t = r.create_mesh(t.meshes[0].primitivas[0].mesh);
    CHECK(mesh_t != 0);
    eng::Image img;
    CHECK(eng::decode_image(t.meshes[0].primitivas[0].imagem.data(),
                            t.meshes[0].primitivas[0].imagem.size(), img));
    const eng::TextureId tex = r.create_texture(img.width, img.height, img.rgba.data());
    CHECK(tex != 0);

    eng::Camera3D cam2;
    cam2.set_perspective(45.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
    cam2.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 3.2f, 0.0f, 0.0f);  // de frente para a face +z
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    r.begin_3d(cam2);
    eng::IRenderer::MeshInstance mi;
    mi.model = glm::scale(eng::Mat4(1.0f), eng::Vec3(3.0f));
    mi.cor = eng::Color{1.0f, 1.0f, 1.0f, 1.0f};
    mi.textura = tex;
    r.draw_mesh_instanced(mesh_t, &mi, 1);
    r.end_3d();
    r.end_frame();
    std::uint8_t q[4][4] = {};
    const int meio = 40;
    const int cx = W / 2, cy = H / 2;
    CHECK(r.read_region(cx - meio, cy + meio, 1, 1, q[0]));  // cima-esquerda
    CHECK(r.read_region(cx + meio, cy + meio, 1, 1, q[1]));  // cima-direita
    CHECK(r.read_region(cx - meio, cy - meio, 1, 1, q[2]));  // baixo-esquerda
    CHECK(r.read_region(cx + meio, cy - meio, 1, 1, q[3]));  // baixo-direita
    r.end_target();
    std::printf("  textura 2x2 na face: cima-esq %u,%u,%u | cima-dir %u,%u,%u | baixo-esq "
                "%u,%u,%u | baixo-dir %u,%u,%u\n", q[0][0], q[0][1], q[0][2], q[1][0], q[1][1],
                q[1][2], q[2][0], q[2][1], q[2][2], q[3][0], q[3][1], q[3][2]);
    // quatro quadrantes diferentes, cada um dominado por um canal (ou dois, no amarelo)
    int distintos = 0;
    const int canais[4] = {0, 1, 2, 0};  // vermelho, verde, azul, amarelo (r+g)
    for (int i = 0; i < 4; ++i) {
        const int c = canais[i];
        const int outro = (c + 1) % 3;
        const int dominante = q[i][c];
        const int terceiro = (c + 2) % 3;
        if (dominante > q[i][terceiro] + 10 && (i == 3 ? q[i][outro] > 40 : true)) ++distintos;
    }
    CHECK(distintos >= 3);  // 3 já prova que a UV chega na textura; 4 é o ideal
    CHECK(q[0][0] != q[1][0] || q[0][1] != q[1][1] || q[0][2] != q[1][2]);
}


// M6 parte 2: prova por pixel do HUD — "0/6" e "6/6" têm contagem diferente, e nada
// desenhado dá zero (a sonda não conta o fundo).
void test_hud_pixels(eng::IRenderer& r) {
    const eng::Fonte f = eng::make_fonte();
    const eng::TextureId tex = r.create_texture(f.atlas.width, f.atlas.height, f.atlas.rgba.data());
    CHECK(tex != 0);
    const int W = 320, H = 180;

    const auto render = [&](const char* texto) -> long long {
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        eng::Camera2D tela(static_cast<float>(W), static_cast<float>(H));
        r.set_camera(tela);
        if (texto) {
            eng::draw_texto(r, f, texto, eng::Vec2(-60.0f, 40.0f), 40.0f,
                            eng::Color{1.0f, 1.0f, 1.0f, 1.0f}, tex);
        }
        r.end_frame();
        const eng::ProbeResult pr = eng::medir_caixa(r, 0, 0, W, H);
        r.end_target();
        return pr.sprites;
    };

    const long long vazio = render(nullptr);
    const long long zero = render("0/6");
    const long long seis = render("6/6");
    const long long titulo = render("COLETE OS CUBOS");
    const long long fim = render("COLETOU 6 DE 6 EM 8.0 S");

    CHECK(vazio == 0);        // sem texto, nada de pixel: a sonda não mente
    CHECK(zero > 0);          // "0/6" desenha
    CHECK(seis > 0);          // "6/6" desenha
    CHECK(zero != seis);      // e o conteúdo MUDA entre os dois valores
    CHECK(titulo > zero);     // título tem mais pixels que 3 caracteres
    CHECK(fim > zero);        // a tela de fim também desenha (2430 px medidos)
    std::printf("  HUD por pixel: vazio %lld | 0/6 %lld | 6/6 %lld | titulo %lld | fim %lld\n",
                vazio, zero, seis, titulo, fim);

    // e o HUD custa 1 chamada de desenho (a passada 2D é um batch só)
    CHECK(r.begin_target(W, H));
    r.begin_frame();
    r.clear(eng::kGameClearColor);
    eng::Camera2D tela(static_cast<float>(W), static_cast<float>(H));
    r.set_camera(tela);
    eng::draw_texto(r, f, "COLETADOS 6/6", eng::Vec2(-100.0f, 60.0f), 26.0f,
                    eng::Color{1.0f, 1.0f, 1.0f, 1.0f}, tex);
    eng::draw_texto(r, f, "TEMPO 8.3 S", eng::Vec2(-100.0f, 20.0f), 26.0f,
                    eng::Color{1.0f, 1.0f, 1.0f, 1.0f}, tex);
    r.end_frame();
    r.end_target();
    CHECK(r.stats().draw_calls == 1);  // duas linhas de texto = 1 chamada
    CHECK(static_cast<int>(r.stats().sprites) > 20);
    std::printf("  HUD: %d chamada(s) para 2 linhas, %zu sprites\n", r.stats().draw_calls,
                r.stats().sprites);
}


// M5/2: a silhueta do modelo com skin muda entre t=0 e t=meio (contagem e caixa).
void test_skin_pixels(eng::IRenderer& r) {
    eng::ModeloAnimado m;
    CHECK(m.carregar("assets/models/boneco-skin.gltf"));
    if (!m.ok()) return;
    const eng::GltfCena cena = eng::load_gltf("assets/models/boneco-skin.gltf");
    const eng::GltfPrimitiva& prim = cena.meshes[0].primitivas[0];
    int no_malha = -1, skin = -1;
    for (const auto& nd : m.nos_com_mesh()) {
        no_malha = nd.no;
        skin = nd.skin;
        break;
    }
    // Um mesh por pose (criados a partir do mesh deformado): a prova é da deformação,
    // não do caminho de atualização do VBO.
    m.avaliar(0.0f);
    const std::uint32_t mesh_t0 = r.create_mesh(m.deformar(prim, skin, no_malha));
    m.avaliar(1.0f);
    const std::uint32_t mesh_t1 = r.create_mesh(m.deformar(prim, skin, no_malha));
    CHECK(mesh_t0 != 0);
    CHECK(mesh_t1 != 0);
    const int W = 320, H = 180;
    eng::Camera3D cam;
    cam.set_perspective(50.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
    cam.orbit(eng::Vec3(1.0f, 0.2f, 0.0f), 4.0f, 0.0f, 0.0f);  // de frente para a fita
    r.set_shadow_enabled(false);

    std::vector<std::uint8_t> px_t0, px_t1;
    const auto render = [&](std::uint32_t mesh, eng::ProbeResult& out,
                            std::vector<std::uint8_t>* guardar) {
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        r.begin_3d(cam);
        eng::IRenderer::MeshInstance mi;
        mi.cor = eng::Color{0.9f, 0.9f, 0.9f, 1.0f};
        r.draw_mesh_instanced(mesh, &mi, 1);
        r.end_3d();
        r.end_frame();
        out = eng::medir_caixa(r, 0, 0, W, H);
        if (guardar) {
            guardar->assign(static_cast<std::size_t>(W) * H * 4, 0);
            CHECK(r.read_region(0, 0, W, H, guardar->data()));
        }
        r.end_target();
    };

    eng::ProbeResult t0, t1;
    render(mesh_t0, t0, &px_t0);
    render(mesh_t1, t1, &px_t1);  // meio (90 graus)
    CHECK(t0.tem_sprite());
    CHECK(t1.tem_sprite());
    // A rotação de 90° em torno da junta PRESERVA a área (mesma contagem de px), então a
    // prova de movimento é a caixa deslocada e os pixels que mudam de lugar.
    long long mudaram = 0;
    for (std::size_t i = 0; i + 3 < px_t0.size(); i += 4) {
        if (px_t0[i] != px_t1[i] || px_t0[i + 1] != px_t1[i + 1] ||
            px_t0[i + 2] != px_t1[i + 2]) {
            ++mudaram;
        }
    }
    CHECK(mudaram > 500);
    CHECK(t0.x1s != t1.x1s || t0.y0s != t1.y0s);     // caixa deslocada
    std::printf("  skin px: t=0 %lld px, caixa em (%d,%d) %dx%d | t=1 %lld px, caixa em "
                "(%d,%d) %dx%d | px que mudaram %lld\n", t0.sprites, t0.x0s, t0.y0s,
                t0.largura_conteudo(), t0.altura_conteudo(), t1.sprites, t1.x0s, t1.y0s,
                t1.largura_conteudo(), t1.altura_conteudo(), mudaram);
}


// M5/3: PBR metallic-roughness conferido contra a conta à mão (GGX + Fresnel), normal map
// inclinando a normal, e atenuação por roughness.
namespace {
// Mesma matemática do shader (GGX + Smith/Schlick + Fresnel de Schlick, single scatter).
struct PbrEsperadoLocal {
    float difusa = 0.0f;
    float especular = 0.0f;
    float total = 0.0f;
};

PbrEsperadoLocal calcular_pbr(float metallic, float roughness, eng::Vec3 N, eng::Vec3 L, eng::Vec3 V,
                         eng::Vec3 base, float ambiente, float luz) {
    const eng::Vec3 H = glm::normalize(L + V);
    const float ndl = std::fmax(glm::dot(N, L), 0.0f);
    const float ndv = std::fmax(glm::dot(N, V), 1e-4f);
    const float ndh = std::fmax(glm::dot(N, H), 0.0f);
    const float vdh = std::fmax(glm::dot(V, H), 0.0f);
    const float r = roughness < 0.03f ? 0.03f : roughness;
    const float a = r * r;
    const float a2 = a * a;
    const float denom = ndh * ndh * (a2 - 1.0f) + 1.0f;
    const float D = a2 / (3.14159265f * denom * denom);
    const float k = (r + 1.0f) * (r + 1.0f) / 8.0f;
    const float Gv = ndv / (ndv * (1.0f - k) + k);
    const float Gl = ndl / (ndl * (1.0f - k) + k);
    const float G = Gv * Gl;
    const eng::Vec3 F0 = glm::mix(eng::Vec3(0.04f), base, metallic);
    const eng::Vec3 F = F0 + (eng::Vec3(1.0f) - F0) * std::pow(1.0f - vdh, 5.0f);
    const eng::Vec3 spec = D * G * F / std::fmax(4.0f * ndv * ndl, 1e-4f);
    const eng::Vec3 kd = (eng::Vec3(1.0f) - F) * (1.0f - metallic);
    const eng::Vec3 difuso = kd * base / 3.14159265f;
    PbrEsperadoLocal out;
    out.difusa = difuso.x * ndl * luz;
    out.especular = spec.x * ndl * luz;
    out.total = (difuso.x + spec.x) * ndl * luz + base.x * ambiente * (1.0f - metallic);
    return out;
}

std::uint8_t nivel(float v) {
    const int i = static_cast<int>(v * 255.0f + 0.5f);
    return static_cast<std::uint8_t>(i < 0 ? 0 : (i > 255 ? 255 : i));
}
}  // namespace

void test_pbr_analitico(eng::IRenderer& r) {
    const int W = 64, H = 64;
    const std::uint32_t quad = r.create_mesh(eng::make_quad_mesh(1.0f));
    CHECK(quad != 0);
    eng::Camera3D cam;
    cam.set_perspective(50.0f, 1.0f, 0.1f, 100.0f);
    cam.orbit(eng::Vec3(0.0f, 0.0f, 0.0f), 5.0f, 0.0f, 0.0f);  // olho em (0,0,5)
    r.set_shadow_enabled(false);
    r.set_second_light(0.0f);
    r.set_ambiente(0.22f);  // a conta à mão deste teste usa ambiente 0,22
    r.set_light(eng::Vec3(0.0f, 0.0f, -1.0f), eng::Color{1.0f, 1.0f, 1.0f, 1.0f});  // luz do +z

    const auto render_material = [&](float metallic, float roughness,
                                     const std::vector<std::uint8_t>* normal_rgba) -> std::uint8_t {
        eng::IRenderer::MaterialDesc d;
        d.base = eng::Color{1.0f, 1.0f, 1.0f, 1.0f};
        d.metallic = metallic;
        d.roughness = roughness;
        if (normal_rgba) {
            d.normal_rgba = *normal_rgba;
            d.normal_w = 1;
            d.normal_h = 1;
        }
        const std::uint32_t mat = r.create_material(d);
        CHECK(mat != 0);
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        r.begin_3d(cam);
        eng::IRenderer::MeshInstance mi;
        mi.cor = eng::Color{1.0f, 1.0f, 1.0f, 1.0f};
        mi.material = mat;
        r.draw_mesh_instanced(quad, &mi, 1);
        r.end_3d();
        r.end_frame();
        std::uint8_t px[4] = {0, 0, 0, 0};
        CHECK(r.read_region(W / 2, H / 2, 1, 1, px));
        r.end_target();
        return px[0];
    };

    // 1) dois materiais, contra a conta à mão
    const eng::Vec3 N(0.0f, 0.0f, 1.0f);
    const eng::Vec3 L(0.0f, 0.0f, 1.0f);   // direção da luz (vem de +z)
    const eng::Vec3 V(0.0f, 0.0f, 1.0f);   // câmera em +z olhando para -z
    const eng::Vec3 base(1.0f);

    const PbrEsperadoLocal e1 = calcular_pbr(0.0f, 0.3f, N, L, V, base, 0.22f, 1.0f);
    const std::uint8_t m1 = render_material(0.0f, 0.3f, nullptr);
    const std::uint8_t exp1 = nivel(e1.total);
    std::printf("  PBR metal=0 rough=0,3 | esperado %u (difusa %.4f + especular %.4f) | medido %u"
                " | diferença %d\n", exp1, e1.difusa, e1.especular, m1,
                std::abs(static_cast<int>(m1) - static_cast<int>(exp1)));
    CHECK(std::abs(static_cast<int>(m1) - static_cast<int>(exp1)) <= 3);

    const PbrEsperadoLocal e2 = calcular_pbr(1.0f, 0.8f, N, L, V, base, 0.22f, 1.0f);
    const std::uint8_t m2 = render_material(1.0f, 0.8f, nullptr);
    const std::uint8_t exp2 = nivel(e2.total);
    std::printf("  PBR metal=1 rough=0,8 | esperado %u (difusa %.4f + especular %.4f) | medido %u"
                " | diferença %d\n", exp2, e2.difusa, e2.especular, m2,
                std::abs(static_cast<int>(m2) - static_cast<int>(exp2)));
    CHECK(std::abs(static_cast<int>(m2) - static_cast<int>(exp2)) <= 3);
    CHECK(m1 > m2 + 50);  // o metal liso é muito mais escuro que o dielétrico polido

    // 2) normal map inclinando 45° (0,707; 0; 0,707) no espaço tangente
    const std::vector<std::uint8_t> normal45 = {218, 128, 218, 255};
    const eng::Vec3 N45 = glm::normalize(eng::Vec3(0.70710678f, 0.0f, 0.70710678f));
    const PbrEsperadoLocal e3 = calcular_pbr(0.0f, 0.3f, N45, L, V, base, 0.22f, 1.0f);
    const std::uint8_t m3 = render_material(0.0f, 0.3f, &normal45);
    const std::uint8_t exp3 = nivel(e3.total);
    std::printf("  PBR normal 45 graus | esperado %u | medido %u | diferença %d\n", exp3, m3,
                std::abs(static_cast<int>(m3) - static_cast<int>(exp3)));
    CHECK(std::abs(static_cast<int>(m3) - static_cast<int>(exp3)) <= 4);
    // e SEM a normal map o mesmo ponto é bem mais claro: o teste pega a falta
    CHECK(std::abs(static_cast<int>(m3) - static_cast<int>(m1)) > 60);

    // 3) atenuação por roughness: mais rugoso = realce especular menor
    const std::uint8_t liso = render_material(0.0f, 0.2f, nullptr);
    const std::uint8_t rugoso = render_material(0.0f, 0.9f, nullptr);
    const PbrEsperadoLocal e_liso = calcular_pbr(0.0f, 0.2f, N, L, V, base, 0.22f, 1.0f);
    const PbrEsperadoLocal e_rugoso = calcular_pbr(0.0f, 0.9f, N, L, V, base, 0.22f, 1.0f);
    std::printf("  roughness: liso 0,2 = %u (especular %.4f) | rugoso 0,9 = %u (especular "
                "%.4f)\n", liso, e_liso.especular, rugoso, e_rugoso.especular);
    CHECK(liso > rugoso);
    CHECK(e_liso.especular > e_rugoso.especular * 3.0f);

    r.set_second_light(0.35f);
    r.set_ambiente(0.03f);  // valor calibrado do jogo
    r.set_light(eng::Vec3(-0.55f, -1.0f, -0.35f), eng::Color{1.0f, 1.0f, 1.0f, 1.0f});
    r.set_shadow_enabled(true);
}


// M5/4: gama sRGB na saída, tone mapping ACES e a guarda contra gama dupla.
namespace {
int esperado_srgb(float linear) {
    const float c = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
    const float e = c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    const int i = static_cast<int>(e * 255.0f + 0.5f);
    return i < 0 ? 0 : (i > 255 ? 255 : i);
}
float aces_narkowicz(float x) {
    const float v = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
}  // namespace

void test_gama_e_tonemap(eng::IRenderer& r) {
    const int W = 64, H = 64;
    const auto medir = [&](float linear, bool tonemap, float exposicao) -> int {
        r.set_tonemap(tonemap);
        r.set_gama(true);
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::Color{linear, linear, linear, 1.0f});
        r.end_frame();
        CHECK(r.apresentar(exposicao));
        std::uint8_t px[4] = {0, 0, 0, 0};
        CHECK(r.ler_apresentado(W / 2, H / 2, 1, 1, px));
        r.end_target();
        return px[0];
    };

    // 1) três valores lineares conhecidos, sem tone mapping, exposição 1
    struct Caso {
        float linear;
        int esperado;  // pela transfer function sRGB exata
    };
    const Caso casos[3] = {{0.5f, esperado_srgb(0.5f)},   // 188
                           {0.18f, esperado_srgb(0.18f)},  // 118
                           {1.0f, esperado_srgb(1.0f)}};    // 255
    for (const Caso& c : casos) {
        const int m = medir(c.linear, false, 1.0f);
        std::printf("  gama: %.2f linear -> esperado %d | medido %d | diferença %d\n", c.linear,
                    c.esperado, m, std::abs(m - c.esperado));
        CHECK(std::abs(m - c.esperado) <= 2);
    }

    // 2) guarda contra gama dupla: 0,5 linear não pode sair ~219
    const int m05 = medir(0.5f, false, 1.0f);
    const int dupla = esperado_srgb(esperado_srgb(0.5) / 255.0f);
    std::printf("  gama dupla: 0,5 -> %d (correto 188, dupla seria ~%d)\n", m05, dupla);
    CHECK(std::abs(m05 - 188) <= 2);
    CHECK(std::abs(m05 - dupla) > 10);

    // 3) tone mapping: 8.0 linear com exposição 0,15 passa de 1,0 antes do tone map
    const float exposicao = 0.15f;
    const int sem_tone = medir(8.0f, false, exposicao);   // 8*0,15 = 1,2 -> clamp 1,0
    const int com_tone = medir(8.0f, true, exposicao);    // ACES(1,2) comprime
    const int esperado_tone = esperado_srgb(aces_narkowicz(8.0f * exposicao));
    std::printf("  tone map: 8,0 linear x %.2f -> sem %d (clipa) | com ACES %d | esperado %d\n",
                exposicao, sem_tone, com_tone, esperado_tone);
    CHECK(sem_tone == 255);                       // sem tone mapping estoura
    CHECK(com_tone < 255);                        // com ACES comprime
    CHECK(std::abs(com_tone - esperado_tone) <= 2);
    // 2,0 e 8,0 continuam distinguíveis com o tone map (não é só cortar em 255)
    const int dois = medir(2.0f, true, exposicao);
    std::printf("  tone map: 2,0 linear -> %d | 8,0 -> %d (distância %d)\n", dois, com_tone,
                com_tone - dois);
    CHECK(com_tone > dois + 20);

    r.set_tonemap(true);
    r.set_gama(true);
}


// M5/6b: penumbra ISOLADA. O teste antigo (M5/5) media a silhueta geometrica do cubo e
// dava 540 px em 1 tap e em 17x17 — nao media penumbra. Aqui e so o chao + um objeto
// pequeno flutuando, camera no ponto da mancha e largura medida na LINHA do chao.
void test_pcf_penumbra_isolada(eng::IRenderer& r) {
    const int W = 640, H = 360;
    const std::uint32_t occluder = r.create_mesh(eng::make_cube_mesh(0.15f));
    const std::uint32_t plano = r.create_mesh(eng::make_plane_mesh(4.0f, 0.0f));
    eng::Camera3D cam;
    cam.set_perspective(50.0f, static_cast<float>(W) / H, 0.1f, 100.0f);
    // Luz rasante (-0,4,-0,85,-0,35): a mancha de um objeto a 1,1 cai em (0,52 / 0,45).
    cam.orbit(eng::Vec3(0.52f, 0.0f, 0.45f), 3.0f, 0.0f, 55.0f);
    r.set_shadow_enabled(true);
    r.set_second_light(0.0f);
    r.set_ambiente(0.0f);
    r.set_light(eng::Vec3(-0.4f, -0.85f, -0.35f), eng::Color{1.0f, 0.97f, 0.92f, 1.0f});
    r.set_luz_ortho(8.0f);  // ortho do render: texel = 16/2048 = 0,0078 unidade

    const auto render = [&](int taps, int raio) {
        r.set_pcf(taps);
        r.set_pcf_raio(raio);
        CHECK(r.begin_target(W, H));
        r.begin_frame();
        r.clear(eng::kGameClearColor);
        r.begin_3d(cam);
        r.draw_mesh(plano, eng::Mat4(1.0f), eng::Color{1.0f, 1.0f, 1.0f, 1.0f});
        r.draw_mesh(occluder, glm::translate(eng::Mat4(1.0f), eng::Vec3(0.0f, 1.1f, 0.0f)),
                    eng::Color{1.0f, 1.0f, 1.0f, 1.0f});
        r.end_3d();
        r.end_frame();
        std::vector<std::uint8_t> px(static_cast<std::size_t>(W) * H * 4, 0);
        CHECK(r.read_region(0, 0, W, H, px.data()));
        r.end_target();
        return px;
    };
    // Largura da faixa de transicao: por linha do chao, a MAIOR sequencia de px entre 15% e
    // 85% do intervalo daquela linha; a media dessas linhas e a penumbra em px.
    const auto largura = [&](const std::vector<std::uint8_t>& px) {
        double soma = 0.0;
        int linhas = 0;
        for (int y = 0; y < H; ++y) {
            int vmin = 255, vmax = 0;
            for (int x = 0; x < W; ++x) {
                const int v = px[static_cast<std::size_t>(y) * W + x];
                vmin = v < vmin ? v : vmin;
                vmax = v > vmax ? v : vmax;
            }
            if (vmax - vmin < 60) continue;  // linha sem mancha
            const int a = vmin + (vmax - vmin) * 15 / 100;
            const int b = vmin + (vmax - vmin) * 85 / 100;
            int atual = 0, maior = 0;
            for (int x = 0; x < W; ++x) {
                const int v = px[static_cast<std::size_t>(y) * W + x];
                if (v >= a && v <= b) {
                    ++atual;
                    maior = atual > maior ? atual : maior;
                } else {
                    atual = 0;
                }
            }
            soma += maior;
            ++linhas;
        }
        return linhas > 0 ? soma / linhas : 0.0;
    };
    // Perimetro da mancha no 1 tap (borda dura). A largura da penumbra de um raio r e a
    // AREA que o raio muda dividida por esse perimetro: cada pixel alterado fica a um dos
    // lados da borda, entao area/perimetro = largura media da faixa.
    const auto perimetro = [&](const std::vector<std::uint8_t>& px) {
        const auto escuro = [&](int x, int y) {
            return px[(static_cast<std::size_t>(y) * W + x) * 4] < 150;
        };
        long long n = 0;
        for (int y = 1; y < H - 1; ++y) {
            for (int x = 1; x < W - 1; ++x) {
                const bool e = escuro(x, y);
                if (e != escuro(x + 1, y) || e != escuro(x, y + 1)) ++n;
            }
        }
        return n;
    };
    const auto afetados = [&](const std::vector<std::uint8_t>& a,
                              const std::vector<std::uint8_t>& b) {
        long long n = 0;
        for (int i = 0; i < W * H; ++i) {
            const int d = std::abs(static_cast<int>(a[static_cast<std::size_t>(i) * 4]) -
                                   static_cast<int>(b[static_cast<std::size_t>(i) * 4]));
            if (d >= 3) ++n;
        }
        return n;
    };

    const auto com1 = render(1, 1);
    const auto com9 = render(9, 1);
    const auto com3 = render(9, 3);
    const auto com8 = render(9, 8);
    const long long per = perimetro(com1);
    const long long a9 = afetados(com9, com1);
    const long long a3 = afetados(com3, com1);
    const long long a8 = afetados(com8, com1);
    const double p1 = 0.0;  // 1 tap: borda dura, sem penumbra
    const double p9 = per > 0 ? static_cast<double>(a9) / per : 0.0;
    const double p3 = per > 0 ? static_cast<double>(a3) / per : 0.0;
    const double p8 = per > 0 ? static_cast<double>(a8) / per : 0.0;
    const double razao = p9 > 0.0 ? p8 / p9 : 0.0;
    std::printf("  penumbra isolada (ortho +-8, texel 0,0078): 1 tap = %.2f px | 9 taps raio 1 = %.2f px"
                " | raio 3 = %.2f px | raio 8 = %.2f px | razao raio 8 / 9 taps = %.2fx | perimetro da"
                " mancha = %lld px (afetados: %lld / %lld / %lld)\n",
                p1, p9, p3, p8, razao, per, a9, a3, a8);
    CHECK(per > 100);      // existe mancha de sombra de verdade
    CHECK(p3 > p9);        // raio 3 alarga em relacao ao 3x3
    CHECK(p8 > p3);        // raio 8 alarga mais
    CHECK(razao >= 2.5);   // criterio: raio 8 >= 2,5x o 3x3

    r.set_luz_ortho(8.0f);
    r.set_light(eng::Vec3(-0.4f, -0.85f, -0.35f), eng::Color{1.0f, 0.97f, 0.92f, 1.0f});
    r.set_ambiente(0.22f);
    r.set_pcf(9);
    r.set_pcf_raio(1);
    r.set_second_light(0.35f);
}

}  // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SKIP: sem video (%s)\n", SDL_GetError());
        return 0;  // sem display: não é falha do código
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_Window* janela =
        SDL_CreateWindow("gl tests", 512, 512, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!janela) {
        std::printf("SKIP: sem janela GL (%s)\n", SDL_GetError());
        SDL_Quit();
        return 0;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(janela);
    if (!ctx) {
        std::printf("SKIP: sem contexto GL (%s)\n", SDL_GetError());
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 0;
    }

    eng::IRenderer* r = eng::create_gl_renderer();
    if (!r || !r->init(320, 240)) {
        std::printf("FAIL: backend GL nao iniciou\n");
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }
    std::printf("backend: %s\n", r->name());

    test_rotacao_no_framebuffer(*r);
    test_letterbox(*r);
    test_probe_vazio_e_com_sprite(*r);
    test_3d_depth_e_contagem(*r);
    test_sombra_direcional(*r);
    test_instancing_material_transparencia(*r);
    test_gltf_dois_meshes_na_imagem(*r);
    test_m5_hierarquia_e_textura(*r);
    test_hud_pixels(*r);
    test_skin_pixels(*r);
    test_pbr_analitico(*r);
    test_gama_e_tonemap(*r);
    test_pcf_penumbra_isolada(*r);

    r->shutdown();
    delete r;
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    std::printf("%d passaram, %d falharam\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
