#include "render/atlas.h"

#include "render/image.h"

namespace eng {
namespace {

struct Rgb {
    std::uint8_t r, g, b;
};

// 16 cores distintas, saturadas o suficiente para não confundir com o clear.
constexpr Rgb kTileColors[16] = {
    {230, 80, 70},   {80, 200, 120}, {90, 140, 240}, {240, 200, 70},
    {200, 100, 220}, {90, 220, 220}, {240, 140, 60}, {170, 170, 180},
    {250, 120, 170}, {120, 240, 170}, {120, 170, 250}, {250, 230, 130},
    {180, 130, 240}, {130, 240, 240}, {250, 180, 130}, {210, 210, 220},
};

}  // namespace

AtlasImage make_demo_atlas(int tiles_x, int tiles_y, int tile_size) {
    AtlasImage a;
    a.tiles_x = tiles_x > 0 ? tiles_x : 1;
    a.tiles_y = tiles_y > 0 ? tiles_y : 1;
    a.tile_size = tile_size >= 4 ? tile_size : 4;
    a.width = a.tiles_x * a.tile_size;
    a.height = a.tiles_y * a.tile_size;
    a.rgba.assign(static_cast<std::size_t>(a.width) * a.height * 4, 0);

    const int n_tiles = a.tile_count();
    for (int ty = 0; ty < a.tiles_y; ++ty) {
        for (int tx = 0; tx < a.tiles_x; ++tx) {
            const int tile = ty * a.tiles_x + tx;
            // Tile 0 é branco sólido de propósito: é o que o HUD usa para desenhar
            // texto (quad branco tingido), e vale igual no PNG e no procedural.
            const Rgb base = tile == 0 ? Rgb{255, 255, 255} : kTileColors[tile % 16];
            const int step = a.tile_size >= 8 ? 8 : 2;
            for (int py = 0; py < a.tile_size; ++py) {
                for (int px = 0; px < a.tile_size; ++px) {
                    const int x = tx * a.tile_size + px;
                    const int y = ty * a.tile_size + py;
                    const std::size_t o = (static_cast<std::size_t>(y) * a.width + x) * 4;
                    const bool croso = ((px / step) + (py / step)) % 2 == 0;
                    const bool borda = tile != 0 && (px == 0 || py == 0 ||
                                                     px == a.tile_size - 1 ||
                                                     py == a.tile_size - 1);
                    const float k = tile == 0 ? 1.0f : (borda ? 0.45f : (croso ? 1.0f : 0.78f));
                    a.rgba[o + 0] = static_cast<std::uint8_t>(base.r * k);
                    a.rgba[o + 1] = static_cast<std::uint8_t>(base.g * k);
                    a.rgba[o + 2] = static_cast<std::uint8_t>(base.b * k);
                    a.rgba[o + 3] = 255;
                }
            }
        }
    }
    return a;
}

UvRect uv_for_tile(const AtlasImage& atlas, int tile_index) {
    if (atlas.tile_count() <= 0 || atlas.tile_size <= 0) return UvRect{};
    const int n = atlas.tile_count();
    int t = tile_index % n;
    if (t < 0) t += n;
    const int tx = t % atlas.tiles_x;
    const int ty = t / atlas.tiles_x;

    const float inset = 0.5f;  // meio texel
    const float x0 = static_cast<float>(tx * atlas.tile_size) + inset;
    const float y0 = static_cast<float>(ty * atlas.tile_size) + inset;
    const float x1 = static_cast<float>((tx + 1) * atlas.tile_size) - inset;
    const float y1 = static_cast<float>((ty + 1) * atlas.tile_size) - inset;
    const float w = static_cast<float>(atlas.width);
    const float h = static_cast<float>(atlas.height);
    return UvRect{x0 / w, y0 / h, x1 / w, y1 / h};
}

bool load_atlas_png(const char* path, AtlasImage& out, int tiles_x, int tiles_y) {
    Image img;
    if (!load_image(path, img)) return false;
    if (tiles_x <= 0 || tiles_y <= 0) return false;
    if (img.width % tiles_x != 0 || img.height % tiles_y != 0) {
        return false;
    }
    const int tw = img.width / tiles_x;
    const int th = img.height / tiles_y;
    if (tw != th) return false;  // tiles quadrados: o UV assume isso
    out.width = img.width;
    out.height = img.height;
    out.tiles_x = tiles_x;
    out.tiles_y = tiles_y;
    out.tile_size = tw;
    out.rgba = std::move(img.rgba);
    return true;
}

}  // namespace eng
