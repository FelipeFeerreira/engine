#include "render/capture.h"

#include <cstring>
#include <vector>

#include "core/log.h"

#include "render/png.h"

namespace eng {

bool ler_rgba(IRenderer& r, int w, int h, std::vector<std::uint8_t>& topo) {
    if (w <= 0 || h <= 0) return false;
    std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4, 0);
    // Prefere a imagem apresentada (tone mapping + gama); cai no alvo linear se não houver.
    if (!r.ler_apresentado(0, 0, w, h, px.data()) && !r.read_region(0, 0, w, h, px.data())) {
        return false;
    }
    topo.resize(px.size());
    const std::size_t linha = static_cast<std::size_t>(w) * 4;
    for (int y = 0; y < h; ++y) {
        std::memcpy(&topo[static_cast<std::size_t>(y) * linha],
                    &px[static_cast<std::size_t>(h - 1 - y) * linha], linha);
    }
    return true;
}

bool capturar_png(IRenderer& r, int w, int h, const std::string& caminho) {
    if (w <= 0 || h <= 0) return false;
    std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4, 0);
    if (!r.read_region(0, 0, w, h, px.data())) {
        ENG_ERROR("capture", "read_region falhou em %dx%d", w, h);
        return false;
    }
    // GL tem a linha 0 embaixo; PNG tem a linha 0 no topo.
    std::vector<std::uint8_t> invertido(px.size());
    const std::size_t linha = static_cast<std::size_t>(w) * 4;
    for (int y = 0; y < h; ++y) {
        std::memcpy(&invertido[static_cast<std::size_t>(y) * linha],
                    &px[static_cast<std::size_t>(h - 1 - y) * linha], linha);
    }
    return write_png(caminho, w, h, invertido.data());
}

}  // namespace eng
