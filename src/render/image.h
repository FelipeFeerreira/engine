#pragma once
// Carregamento de imagem. stb_image é header-only, vendorizado em third_party/stb
// (domínio público, v2.34) — nada de biblioteca de sistema.
//
// O loader não conhece GL: devolve RGBA8 na memória e quem tem contexto sobe para a
// GPU com IRenderer::create_texture. É o que deixa o carregamento testável sem GPU.
#include <cstdint>
#include <string>
#include <vector>

namespace eng {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;  // width*height*4

    bool empty() const { return width <= 0 || height <= 0 || rgba.empty(); }
};

// Carrega PNG/JPG do disco e devolve RGBA8. Devolve false (e loga) se não abrir,
// se a imagem vier vazia ou se passar do teto de 8192 px por lado.
bool load_image(const std::string& path, Image& out);

// Mesma coisa a partir dos bytes do arquivo (data URI do glTF, por exemplo).
bool decode_image(const std::uint8_t* dados, std::size_t n, Image& out);

}  // namespace eng
