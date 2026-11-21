#include "render/font.h"

#include <cstring>

namespace eng {
namespace {

// 5x7, uma string de 7 linhas separadas por '|'. '#' = pixel aceso.
struct Glifo {
    char c;
    const char* bits;
};

const Glifo kGlifos[] = {
    {' ', ".....|.....|.....|.....|.....|.....|....."},
    {'0', ".###.|#...#|#..##|#.#.#|##..#|#...#|.###."},
    {'1', "..#..|.##..|..#..|..#..|..#..|..#..|.###."},
    {'2', ".###.|#...#|....#|...#.|..#..|.#...|#####"},
    {'3', "#####|...#.|..#..|...#.|....#|#...#|.###."},
    {'4', "...#.|..##.|.#.#.|#..#.|#####|...#.|...#."},
    {'5', "#####|#....|####.|....#|....#|#...#|.###."},
    {'6', "..##.|.#...|#....|####.|#...#|#...#|.###."},
    {'7', "#####|....#|...#.|..#..|.#...|.#...|.#..."},
    {'8', ".###.|#...#|#...#|.###.|#...#|#...#|.###."},
    {'9', ".###.|#...#|#...#|.####|....#|...#.|.##.."},
    {'A', ".###.|#...#|#...#|#####|#...#|#...#|#...#"},
    {'B', "####.|#...#|#...#|####.|#...#|#...#|####."},
    {'C', ".###.|#...#|#....|#....|#....|#...#|.###."},
    {'D', "###..|#..#.|#...#|#...#|#...#|#..#.|###.."},
    {'E', "#####|#....|#....|####.|#....|#....|#####"},
    {'F', "#####|#....|#....|####.|#....|#....|#...."},
    {'G', ".###.|#...#|#....|#.###|#...#|#...#|.####"},
    {'H', "#...#|#...#|#...#|#####|#...#|#...#|#...#"},
    {'I', ".###.|..#..|..#..|..#..|..#..|..#..|.###."},
    {'J', "..###|...#.|...#.|...#.|...#.|#..#.|.##.."},
    {'K', "#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#"},
    {'L', "#....|#....|#....|#....|#....|#....|#####"},
    {'M', "#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#"},
    {'N', "#...#|##..#|#.#.#|#..##|#...#|#...#|#...#"},
    {'O', ".###.|#...#|#...#|#...#|#...#|#...#|.###."},
    {'P', "####.|#...#|#...#|####.|#....|#....|#...."},
    {'Q', ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#"},
    {'R', "####.|#...#|#...#|####.|#.#..|#..#.|#...#"},
    {'S', ".####|#....|#....|.###.|....#|....#|####."},
    {'T', "#####|..#..|..#..|..#..|..#..|..#..|..#.."},
    {'U', "#...#|#...#|#...#|#...#|#...#|#...#|.###."},
    {'V', "#...#|#...#|#...#|#...#|#...#|.#.#.|..#.."},
    {'W', "#...#|#...#|#...#|#.#.#|#.#.#|##.##|#...#"},
    {'X', "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#"},
    {'Y', "#...#|#...#|.#.#.|..#..|..#..|..#..|..#.."},
    {'Z', "#####|....#|...#.|..#..|.#...|#....|#####"},
    {'/', "....#|....#|...#.|..#..|.#...|#....|#...."},
    {':', ".....|..#..|..#..|.....|..#..|..#..|....."},
    {'.', ".....|.....|.....|.....|.....|.##..|.##.."},
    {',', ".....|.....|.....|.....|.##..|.##..|.#..."},
    {'-', ".....|.....|.....|#####|.....|.....|....."},
    {'!', "..#..|..#..|..#..|..#..|..#..|.....|..#.."},
    {'?', ".###.|#...#|....#|...#.|..#..|.....|..#.."},
    {'%', "##..#|##..#|...#.|..#..|.#...|#..##|#..##"},
    {'(', "...#.|..#..|.#...|.#...|.#...|..#..|...#."},
    {')', ".#...|..#..|...#.|...#.|...#.|..#..|.#..."},
    {'+', ".....|..#..|..#..|#####|..#..|..#..|....."},
};
constexpr int kNumGlifos = sizeof(kGlifos) / sizeof(kGlifos[0]);

char normaliza(char c) {
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - 'a' + 'A');
    return c;
}

}  // namespace

int Fonte::indice_de(char c) const {
    const char alvo = normaliza(c);
    for (std::size_t i = 0; i < chars.size(); ++i) {
        if (chars[i] == alvo) return static_cast<int>(i);
    }
    return -1;
}

float Fonte::largura(const char* texto, float tamanho_px) const {
    if (!texto) return 0.0f;
    const float avanco = tamanho_px * (static_cast<float>(kFonteLargura) /
                                       static_cast<float>(kFonteAltura));
    return static_cast<float>(std::strlen(texto)) * (avanco + tamanho_px * 0.35f);
}

Fonte make_fonte() {
    Fonte f;
    const int linhas = (kNumGlifos + kFonteColunas - 1) / kFonteColunas;
    f.atlas.width = kFonteColunas * kFonteCelulaW;
    f.atlas.height = linhas * kFonteCelulaH;
    f.atlas.rgba.assign(static_cast<std::size_t>(f.atlas.width) * f.atlas.height * 4, 0);

    for (int g = 0; g < kNumGlifos; ++g) {
        const int cx = (g % kFonteColunas) * kFonteCelulaW;
        const int cy = (g / kFonteColunas) * kFonteCelulaH;
        const char* bits = kGlifos[g].bits;
        int linha = 0;
        int col = 0;
        for (const char* p = bits; *p; ++p) {
            if (*p == '|') {
                ++linha;
                col = 0;
                continue;
            }
            if (*p == '#' && linha < kFonteAltura && col < kFonteLargura) {
                const int x = cx + col;
                const int y = cy + linha;
                const std::size_t o = (static_cast<std::size_t>(y) * f.atlas.width + x) * 4;
                f.atlas.rgba[o + 0] = 255;
                f.atlas.rgba[o + 1] = 255;
                f.atlas.rgba[o + 2] = 255;
                f.atlas.rgba[o + 3] = 255;
            }
            ++col;
        }
        f.chars.push_back(kGlifos[g].c);

        UvRect uv;
        uv.u0 = static_cast<float>(cx) / static_cast<float>(f.atlas.width);
        uv.v0 = static_cast<float>(cy) / static_cast<float>(f.atlas.height);
        uv.u1 = static_cast<float>(cx + kFonteLargura) / static_cast<float>(f.atlas.width);
        uv.v1 = static_cast<float>(cy + kFonteAltura) / static_cast<float>(f.atlas.height);
        f.uvs.push_back(uv);
    }
    return f;
}

int draw_texto(IRenderer& r, const Fonte& fonte, const char* texto, Vec2 inicio,
               float tamanho_px, Color cor, TextureId texture) {
    if (!texto || tamanho_px <= 0.0f) return 0;
    const float lw = tamanho_px * (static_cast<float>(kFonteLargura) /
                                   static_cast<float>(kFonteAltura));
    const float avanco = lw + tamanho_px * 0.35f;
    int n = 0;
    float x = inicio.x;
    for (const char* p = texto; *p; ++p) {
        const int idx = fonte.indice_de(*p);
        if (idx >= 0 && *p != ' ') {
            Sprite s;
            // Câmera 2D de tela usa y para cima: o texto desce a partir de `inicio`.
            s.rect = Rect{x + lw * 0.5f, inicio.y - tamanho_px * 0.5f, lw, tamanho_px};
            s.uv = fonte.uvs[static_cast<std::size_t>(idx)];
            s.color = cor;
            s.layer = 100;  // HUD sempre por cima
            s.texture = texture;
            r.draw_sprite(s);
            ++n;
        }
        x += avanco;
    }
    return n;
}

}  // namespace eng
