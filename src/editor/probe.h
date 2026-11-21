#pragma once
// Sonda de pixel do painel do jogo.
//
// Duas medidas diferentes, de propósito:
//   CAIXA  = área do blit (pixels que diferem da cor das barras do letterbox);
//   SPRITES = pixels que diferem do **clear do jogo** dentro da caixa.
//
// A primeira diz "o blit aconteceu"; a segunda diz "alguma coisa foi desenhada".
// Contar a caixa como prova de desenho era o defeito apontado na revisão: o retângulo
// existe mesmo com a cena vazia.
#include <cstdint>

#include "render/IRenderer.h"
#include "render/render_types.h"

namespace eng {

// Clear interno do jogo (dentro da caixa) e cor das barras (clear da janela).
inline const Color kGameClearColor{0.05f, 0.06f, 0.09f, 1.0f};
inline const Color kBarColor{0.0f, 0.0f, 0.0f, 1.0f};

// true se algum canal difere da referência em mais de `limiar` níveis de 0..255.
bool pixel_difere(const std::uint8_t rgb[3], const Color& referencia, int limiar = 8);

struct ProbeResult {
    long long caixa = 0;     // pixels do blit
    long long sprites = 0;   // pixels desenhados por cima do clear do jogo
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;      // caixa do blit
    int x0s = 0, y0s = 0, x1s = -1, y1s = -1;   // caixa do CONTEÚDO (sprites/meshes)
    bool leu = false;

    int largura() const { return x1 >= x0 ? x1 - x0 + 1 : 0; }
    int altura() const { return y1 >= y0 ? y1 - y0 + 1 : 0; }
    float razao() const {
        return altura() > 0 ? static_cast<float>(largura()) / static_cast<float>(altura()) : 0.0f;
    }
    int largura_conteudo() const { return x1s >= x0s ? x1s - x0s + 1 : 0; }
    int altura_conteudo() const { return y1s >= y0s ? y1s - y0s + 1 : 0; }
    double fracao_sprites() const {
        return caixa > 0 ? static_cast<double>(sprites) / static_cast<double>(caixa) : 0.0;
    }
    // A sonda só "passa" se houver sprite de verdade; caixa sozinha não prova nada.
    bool tem_sprite() const { return leu && sprites > 0; }
};

// Lê a região do framebuffer corrente e mede caixa e sprites.
ProbeResult medir_caixa(IRenderer& r, int x, int y, int w, int h,
                        const Color& cor_jogo = kGameClearColor,
                        const Color& cor_barra = kBarColor);

}  // namespace eng
