#pragma once
// Atlas simples gerado em memória (sem carregar arquivo, sem stb_image ainda).
// 4x4 tiles de 32x32 = 16 tiles em uma textura de 128x128. Puro: o teste cobre a
// conta de UV sem GPU.
#include <cstdint>
#include <vector>

#include "render/render_types.h"

namespace eng {

struct AtlasImage {
    int width = 0;
    int height = 0;
    int tiles_x = 0;
    int tiles_y = 0;
    int tile_size = 0;
    std::vector<std::uint8_t> rgba;  // width*height*4

    int tile_count() const { return tiles_x * tiles_y; }
};

// Gera o atlas de demonstração: cada tile tem uma cor base, um xadrez de 8 px e uma
// borda escura, para dar para ver orientação e emenda de UV a olho.
AtlasImage make_demo_atlas(int tiles_x = 4, int tiles_y = 4, int tile_size = 32);

// UV de um tile, com meio texel de recuo para não puxar o tile vizinho na filtragem.
UvRect uv_for_tile(const AtlasImage& atlas, int tile_index);

// Carrega o atlas de um PNG (assets/atlas.png) via load_image. O PNG precisa ter
// largura/altura divisíveis por tiles_x/tiles_y. Devolve false se faltar o arquivo;
// quem chama decide usar o procedural como reserva.
bool load_atlas_png(const char* path, AtlasImage& out, int tiles_x = 4, int tiles_y = 4);

}  // namespace eng
