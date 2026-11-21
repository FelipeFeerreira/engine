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

    r->shutdown();
    delete r;
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    std::printf("%d passaram, %d falharam\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
