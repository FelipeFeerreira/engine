#include "game/seven_segment.h"

#include <array>
#include <cstdlib>

namespace eng {
namespace {

// Segmentos em unidades normalizadas: largura útil 1 (de -0.5 a 0.5), altura 2 (de -1
// a 1), espessura 0.2. Ordem igual à dos bits: a,b,c,d,e,f,g.
struct Seg {
    float cx, cy, hw, hh;
};
constexpr std::array<Seg, 7> kSegs = {{
    {0.00f, 0.90f, 0.50f, 0.10f},   // a topo
    {0.45f, 0.45f, 0.10f, 0.45f},   // b direita cima
    {0.45f, -0.45f, 0.10f, 0.45f},  // c direita baixo
    {0.00f, -0.90f, 0.50f, 0.10f},  // d base
    {-0.45f, -0.45f, 0.10f, 0.45f}, // e esquerda baixo
    {-0.45f, 0.45f, 0.10f, 0.45f},  // f esquerda cima
    {0.00f, 0.00f, 0.50f, 0.10f},   // g meio
}};

constexpr int kMasks[10] = {
    0b0111111,  // 0: a b c d e f
    0b0000110,  // 1: b c
    0b1011011,  // 2: a b d e g
    0b1001111,  // 3: a b c d g
    0b1100110,  // 4: b c f g
    0b1101101,  // 5: a c d f g
    0b1111101,  // 6: a c d e f g
    0b0000111,  // 7: a b c
    0b1111111,  // 8: tudo
    0b1101111,  // 9: a b c d f g
};

int digit_count(int value) { return value >= 10 ? 2 : 1; }

}  // namespace

int digit_segments(int digit) {
    if (digit < 0 || digit > 9) return 0;
    return kMasks[digit];
}

int draw_digit(IRenderer& r, int digit, Vec2 center, float height, Color c, TextureId tex,
               UvRect quadra_branca) {
    const int mask = digit_segments(digit);
    if (mask == 0 || height <= 0.0f) return 0;
    const float meia_altura = height * 0.5f;
    const float meia_largura = height * 0.25f;  // 1 de largura para 2 de altura
    int n = 0;
    for (int i = 0; i < 7; ++i) {
        if ((mask & (1 << i)) == 0) continue;
        const Seg& s = kSegs[i];
        Sprite sp;
        sp.rect = Rect{center.x + s.cx * meia_largura, center.y + s.cy * meia_altura,
                       s.hw * meia_largura * 2.0f, s.hh * meia_altura * 2.0f};
        sp.uv = quadra_branca;
        sp.color = c;
        sp.texture = tex;
        r.draw_sprite(sp);
        ++n;
    }
    return n;
}

int draw_number(IRenderer& r, int value, Vec2 center, float height, Color c, TextureId tex,
                UvRect quadra_branca, float spacing) {
    if (value < 0) value = 0;
    if (value > 9999) value = 9999;
    const int digs = value >= 1000 ? 4 : (value >= 100 ? 3 : digit_count(value));
    const float largura = height * 0.5f;
    const float passo = largura + spacing * height;
    const float total = digs * largura + (digs - 1) * spacing * height;
    float x = center.x - total * 0.5f + largura * 0.5f;

    int n = 0;
    int divisor = 1;
    for (int i = 1; i < digs; ++i) divisor *= 10;
    int resto = value;
    for (int i = 0; i < digs; ++i) {
        const int d = (resto / divisor) % 10;
        resto -= d * divisor;
        divisor = divisor > 1 ? divisor / 10 : 1;
        n += draw_digit(r, d, Vec2(x, center.y), height, c, tex, quadra_branca);
        x += passo;
    }
    return n;
}

}  // namespace eng
