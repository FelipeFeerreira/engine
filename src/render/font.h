#pragma once
// Fonte de bitmap 5x7 embutida no código (sem arquivo, sem download) e desenhada com a
// passada 2D que já existe: cada caractere é um quad com a UV do glifo no atlas.
//
// O atlas é gerado na memória a partir dos padrões de bits: 8 colunas de células de 6x8
// (5x7 + 1 px de respiro), fundo transparente, glifo branco (a cor vem do sprite).
#include <cstdint>
#include <string>
#include <vector>

#include "render/IRenderer.h"
#include "render/camera2d.h"
#include "render/image.h"

namespace eng {

constexpr int kFonteLargura = 5;
constexpr int kFonteAltura = 7;
constexpr int kFonteCelulaW = 6;
constexpr int kFonteCelulaH = 8;
constexpr int kFonteColunas = 8;

struct Fonte {
    Image atlas;                 // textura com todos os glifos
    std::vector<char> chars;     // índice do glifo -> caractere
    std::vector<UvRect> uvs;     // índice do glifo -> UV

    int indice_de(char c) const;
    // Largura de uma linha em pixels, para centralizar texto.
    float largura(const char* texto, float tamanho_px) const;
};

// Gera o atlas e a tabela de UV. Determinístico (mesma fonte em toda execução).
Fonte make_fonte();

// Desenha uma linha de texto com sprites (y para baixo, como a tela).
// Devolve quantos quads emitidos. `texture` é o id do atlas já subido no renderer.
int draw_texto(IRenderer& r, const Fonte& fonte, const char* texto, Vec2 inicio,
               float tamanho_px, Color cor, TextureId texture);

}  // namespace eng
