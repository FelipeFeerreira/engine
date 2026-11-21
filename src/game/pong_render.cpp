#include "game/pong_render.h"

#include <cmath>
#include <cstdint>

#include "game/seven_segment.h"

namespace eng {
namespace {

// Fundo: 200 pontos fixos gerados por LCG com semente fixa (nada de <random>, nada de
// horário: o mesmo frame em qualquer máquina).
constexpr int kStars = 200;

struct Lcg {
    std::uint32_t s = 0x9E3779B9u;
    std::uint32_t next() {
        s = s * 1664525u + 1013904223u;
        return s;
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
};

void draw_stars(IRenderer& r, const PongAssets& a, float half_w, float half_h) {
    Lcg rng;
    for (int i = 0; i < kStars; ++i) {
        const float x = (rng.unit() * 2.0f - 1.0f) * half_w * 1.15f;
        const float y = (rng.unit() * 2.0f - 1.0f) * half_h * 1.20f;
        const float s = 2.0f + rng.unit() * 4.0f;
        const float brilho = 0.25f + rng.unit() * 0.35f;
        Sprite star;
        star.rect = Rect{x, y, s, s};
        star.uv = a.branco;
        star.color = Color{brilho, brilho, brilho * 1.15f, 1.0f};
        star.layer = 0;  // tudo no mesmo layer: a ordem é a de submissão
        star.texture = a.texture;
        r.draw_sprite(star);
    }
}

void draw_rect(IRenderer& r, const PongAssets& a, Rect rect, Color c, int layer) {
    Sprite s;
    s.rect = rect;
    s.uv = a.branco;
    s.color = c;
    s.layer = layer;
    s.texture = a.texture;
    r.draw_sprite(s);
}

}  // namespace

void PongAssets::from_atlas(const AtlasImage& atlas) {
    branco = uv_for_tile(atlas, 0);
    paddle = uv_for_tile(atlas, 1);
    bola = uv_for_tile(atlas, 2);
}

int pong_star_count() { return kStars; }

// Tudo em layer 0 e uma textura só: a ordem de desenho é a ordem de submissão e o
// frame inteiro sai em 1 chamada. Layer extra = chamada extra (1 por layer/textura).
void draw_pong(IRenderer& r, const PongWorld& w, const PongAssets& a) {
    draw_stars(r, a, w.half_w, w.half_h);

    // Linha central pontilhada (12 quads) e bordas de cima/baixo.
    for (int i = -6; i <= 6; ++i) {
        draw_rect(r, a, Rect{0.0f, static_cast<float>(i) * 50.0f, 6.0f, 26.0f},
                  Color{0.20f, 0.24f, 0.30f, 1.0f}, 0);
    }
    draw_rect(r, a, Rect{0.0f, w.half_h + 6.0f, w.half_w * 2.0f, 6.0f},
              Color{0.16f, 0.20f, 0.26f, 1.0f}, 0);
    draw_rect(r, a, Rect{0.0f, -w.half_h - 6.0f, w.half_w * 2.0f, 6.0f},
              Color{0.16f, 0.20f, 0.26f, 1.0f}, 0);

    // Paddles (um sprite cada: o tile já tem o formato).
    {
        Sprite p;
        p.rect = Rect{-w.paddle_x, w.player_y(), w.paddle_hw * 2.0f, w.paddle_hh * 2.0f};
        p.uv = a.paddle;
        p.color = Color{1.0f, 1.0f, 1.0f, 1.0f};
        p.layer = 0;
        p.texture = a.texture;
        r.draw_sprite(p);

        Sprite cpu = p;
        cpu.rect = Rect{w.paddle_x, w.ai_y(), w.paddle_hw * 2.0f, w.paddle_hh * 2.0f};
        cpu.color = Color{0.85f, 0.70f, 0.65f, 1.0f};
        r.draw_sprite(cpu);
    }

    // Bola (escondida durante o saque e no fim de partida).
    if (w.phase() == PongPhase::Playing && w.serve_timer() <= 0.0f) {
        Sprite b;
        b.rect = Rect{w.ball_pos().x, w.ball_pos().y, w.ball_hw * 2.0f, w.ball_hh * 2.0f};
        b.uv = a.bola;
        b.color = Color{1.0f, 1.0f, 1.0f, 1.0f};
        b.layer = 0;
        b.texture = a.texture;
        r.draw_sprite(b);
    }

    // Placar: dois números grandes no alto + separador. Só dígitos de 7 segmentos.
    const float h_num = 76.0f;
    const float y_placar = w.half_h - 70.0f;
    const Color branco{0.95f, 0.97f, 1.0f, 1.0f};
    draw_number(r, w.score_player(), Vec2(-170.0f, y_placar), h_num, branco, a.texture, a.branco);
    draw_number(r, w.score_ai(), Vec2(170.0f, y_placar), h_num, branco, a.texture, a.branco);
    draw_rect(r, a, Rect{0.0f, y_placar + 12.0f, 22.0f, 8.0f}, branco, 0);
    draw_rect(r, a, Rect{0.0f, y_placar - 12.0f, 22.0f, 8.0f}, branco, 0);

    // Alvo da partida (ex.: "5") pequeno, embaixo do separador.
    draw_number(r, w.target_score, Vec2(0.0f, y_placar - 78.0f), 30.0f,
                Color{0.55f, 0.60f, 0.70f, 1.0f}, a.texture, a.branco);

    // Estado visível: faixa no topo no título, faixa dourada no fim de partida.
    if (w.phase() == PongPhase::Title) {
        draw_rect(r, a, Rect{0.0f, w.half_h + 26.0f, w.half_w * 1.5f, 10.0f},
                  Color{0.35f, 0.55f, 0.85f, 1.0f}, 0);
    } else if (w.phase() == PongPhase::Over) {
        const Color ouro{0.95f, 0.78f, 0.25f, 1.0f};
        draw_rect(r, a, Rect{0.0f, w.half_h + 26.0f, w.half_w * 1.9f, 14.0f}, ouro, 0);
        draw_rect(r, a, Rect{0.0f, -w.half_h - 26.0f, w.half_w * 1.9f, 14.0f}, ouro, 0);
    }
}

}  // namespace eng
