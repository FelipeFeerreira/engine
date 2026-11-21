#include "render/demo_scene.h"

#include <cmath>

#include "render/atlas.h"

namespace eng {

std::vector<Sprite> make_demo_scene(int n, float view_area_w, float view_area_h) {
    std::vector<Sprite> out;
    if (n <= 0) return out;
    out.reserve(static_cast<std::size_t>(n));

    const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))));
    const AtlasImage atlas = make_demo_atlas();
    const float cell_w = view_area_w / static_cast<float>(cols);
    const float cell_h = cell_w;
    const int rows = (n + cols - 1) / cols;
    const float total_h = rows * cell_h;
    const float x0 = -view_area_w * 0.5f + cell_w * 0.5f;
    const float y0 = total_h * 0.5f - cell_h * 0.5f;

    for (int i = 0; i < n; ++i) {
        const int cx = i % cols;
        const int cy = i / cols;
        Sprite s;
        s.rect = Rect{x0 + cx * cell_w, y0 - cy * cell_h, cell_w * 0.92f, cell_h * 0.92f};
        s.uv = uv_for_tile(atlas, i % 16);
        const float t = (cols > 1) ? static_cast<float>(cx) / static_cast<float>(cols - 1) : 0.0f;
        s.color = Color{0.55f + 0.45f * t, 0.75f, 1.0f - 0.35f * t, 1.0f};
        s.layer = 0;
        s.texture = kTextureDefault;
        out.push_back(s);
    }
    return out;
}

}  // namespace eng
