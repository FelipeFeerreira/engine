#pragma once
// Desenho do Pong com IRenderer: campo, paddles, bola, estrelas de fundo e placar.
// Nada aqui decide regra de jogo; só transforma o estado em sprites.
#include <vector>

#include "game/pong.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/camera2d.h"

namespace eng {

// Tiles do atlas que o jogo usa. Índices casam com tools/gen_atlas.py e com o atlas
// procedural: 0 = branco sólido (texto), 1 = paddle, 2 = bola, 3..15 = cores.
struct PongAssets {
    TextureId texture = kTextureDefault;
    UvRect branco{};
    UvRect paddle{};
    UvRect bola{};
    // Preenche os UV a partir de um AtlasImage já carregado (PNG ou procedural).
    void from_atlas(const AtlasImage& atlas);
};

// Número de sprites de fundo (estrelas). Determinístico: mesma cena em todo frame.
int pong_star_count();

void draw_pong(IRenderer& r, const PongWorld& world, const PongAssets& assets);

}  // namespace eng
