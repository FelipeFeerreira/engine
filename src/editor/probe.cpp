#include "editor/probe.h"

#include <cstdlib>
#include <vector>

namespace eng {
namespace {
int canal(float v) {
    int c = static_cast<int>(v * 255.0f + 0.5f);
    return c < 0 ? 0 : (c > 255 ? 255 : c);
}
}  // namespace

bool pixel_difere(const std::uint8_t rgb[3], const Color& ref, int limiar) {
    const int dr = std::abs(static_cast<int>(rgb[0]) - canal(ref.r));
    const int dg = std::abs(static_cast<int>(rgb[1]) - canal(ref.g));
    const int db = std::abs(static_cast<int>(rgb[2]) - canal(ref.b));
    return dr > limiar || dg > limiar || db > limiar;
}

ProbeResult medir_caixa(IRenderer& r, int x, int y, int w, int h, const Color& cor_jogo,
                        const Color& cor_barra) {
    ProbeResult out;
    if (w <= 0 || h <= 0) return out;
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(w) * h * 4, 0);
    if (!r.read_region(x, y, w, h, buf.data())) return out;
    out.leu = true;

    for (int yy = 0; yy < h; ++yy) {
        for (int xx = 0; xx < w; ++xx) {
            const std::size_t o = (static_cast<std::size_t>(yy) * w + xx) * 4;
            const std::uint8_t* p = &buf[o];
            if (!pixel_difere(p, cor_barra)) continue;  // é barra do letterbox
            ++out.caixa;
            if (xx < out.x0 || out.caixa == 1) out.x0 = xx;
            if (xx > out.x1) out.x1 = xx;
            if (yy < out.y0 || out.caixa == 1) out.y0 = yy;
            if (yy > out.y1) out.y1 = yy;
            // Dentro da caixa: só conta como sprite quem saiu do clear do jogo.
            if (pixel_difere(p, cor_jogo)) {
                if (out.sprites == 0) {
                    out.x0s = xx;
                    out.y0s = yy;
                    out.x1s = xx;
                    out.y1s = yy;
                }
                if (xx < out.x0s) out.x0s = xx;
                if (xx > out.x1s) out.x1s = xx;
                if (yy < out.y0s) out.y0s = yy;
                if (yy > out.y1s) out.y1s = yy;
                ++out.sprites;
            }
        }
    }
    return out;
}

}  // namespace eng
