#include "render/image.h"

#include "core/log.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb/stb_image.h"

namespace eng {

bool load_image(const std::string& path, Image& out) {
    int w = 0, h = 0, canais = 0;
    // Força 4 canais: o resto da engine só lida com RGBA8.
    stbi_uc* px = stbi_load(path.c_str(), &w, &h, &canais, 4);
    if (!px) {
        ENG_ERROR("image", "nao abri %s: %s", path.c_str(), stbi_failure_reason());
        return false;
    }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) {
        ENG_ERROR("image", "%s com tamanho invalido: %dx%d", path.c_str(), w, h);
        stbi_image_free(px);
        return false;
    }
    out.width = w;
    out.height = h;
    out.rgba.assign(px, px + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(px);
    ENG_INFO("image", "%s: %dx%d, %d canais no arquivo", path.c_str(), w, h, canais);
    return true;
}

bool decode_image(const std::uint8_t* dados, std::size_t n, Image& out) {
    if (!dados || n == 0) return false;
    int w = 0, h = 0, canais = 0;
    stbi_uc* px = stbi_load_from_memory(dados, static_cast<int>(n), &w, &h, &canais, 4);
    if (!px) {
        ENG_ERROR("image", "nao decodifiquei a imagem da memoria: %s", stbi_failure_reason());
        return false;
    }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) {
        ENG_ERROR("image", "imagem com tamanho invalido: %dx%d", w, h);
        stbi_image_free(px);
        return false;
    }
    out.width = w;
    out.height = h;
    out.rgba.assign(px, px + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(px);
    return true;
}

}  // namespace eng
