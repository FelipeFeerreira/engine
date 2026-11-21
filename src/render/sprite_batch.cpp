#include "render/sprite_batch.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace eng {

SpriteBatch::SpriteBatch(std::size_t max_sprites_per_batch)
    : max_per_batch_(max_sprites_per_batch > 0 ? max_sprites_per_batch : 1) {}

void SpriteBatch::begin() {
    queue_.clear();
    vertices_.clear();
    indices_.clear();
    ranges_.clear();
    stats_ = DrawStats{};
}

void SpriteBatch::submit(const Sprite& s) {
    queue_.push_back(s);
}

void SpriteBatch::fill_quad_indices(std::uint32_t* out, std::size_t quads) {
    for (std::size_t i = 0; i < quads; ++i) {
        const std::uint32_t base = static_cast<std::uint32_t>(i * 4);
        out[i * 6 + 0] = base + 0;
        out[i * 6 + 1] = base + 1;
        out[i * 6 + 2] = base + 2;
        out[i * 6 + 3] = base + 2;
        out[i * 6 + 4] = base + 3;
        out[i * 6 + 5] = base + 0;
    }
}

void SpriteBatch::end() {
    // Ordena por (layer, textura) e mantém estável dentro da chave: o jogador não
    // perde a ordem de submissão entre dois sprites do mesmo layer e textura.
    std::stable_sort(queue_.begin(), queue_.end(), [](const Sprite& a, const Sprite& b) {
        if (a.layer != b.layer) return a.layer < b.layer;
        return a.texture < b.texture;
    });

    vertices_.reserve(queue_.size() * kQuadVertices);
    indices_.reserve(queue_.size() * kQuadIndices);

    std::size_t na_faixa = 0;
    bool tem_faixa = false;
    TextureId textura_da_faixa = kTextureDefault;
    TextureId ultima_textura = kTextureDefault;
    int layer_da_faixa = 0;

    const auto abrir_faixa = [&](const Sprite& s) {
        if (tem_faixa && s.texture != ultima_textura) {
            // troca de textura é chamada de desenho extra: é o número que o batch evita
            ++stats_.texture_switches;
        }
        ultima_textura = s.texture;
        tem_faixa = true;
        textura_da_faixa = s.texture;
        layer_da_faixa = s.layer;
        na_faixa = 0;
        Range r;
        r.index_offset = indices_.size();
        r.vertex_offset = vertices_.size();
        r.texture = s.texture;
        r.layer = s.layer;
        ranges_.push_back(r);
        ++stats_.draw_calls;
    };

    for (const Sprite& s : queue_) {
        if (!tem_faixa || s.texture != textura_da_faixa || s.layer != layer_da_faixa ||
            na_faixa >= max_per_batch_) {
            abrir_faixa(s);
        }
        ++na_faixa;

        const float hw = s.rect.w * 0.5f;
        const float hh = s.rect.h * 0.5f;
        const float x0 = s.rect.x - hw, x1 = s.rect.x + hw;
        const float y0 = s.rect.y - hh, y1 = s.rect.y + hh;

        const std::uint32_t base = static_cast<std::uint32_t>(vertices_.size());
        // y para cima no mundo: o vértice de cima (y1) leva o v0 da textura.
        // Rotação é feita nos 4 cantos (CPU): o shader continua sem matriz por sprite.
        if (s.rot == 0.0f) {
            vertices_.push_back(SpriteVertex{x0, y0, s.uv.u0, s.uv.v1, s.color.r, s.color.g, s.color.b, s.color.a});
            vertices_.push_back(SpriteVertex{x1, y0, s.uv.u1, s.uv.v1, s.color.r, s.color.g, s.color.b, s.color.a});
            vertices_.push_back(SpriteVertex{x1, y1, s.uv.u1, s.uv.v0, s.color.r, s.color.g, s.color.b, s.color.a});
            vertices_.push_back(SpriteVertex{x0, y1, s.uv.u0, s.uv.v0, s.color.r, s.color.g, s.color.b, s.color.a});
        } else {
            const float rad = s.rot * 0.01745329252f;
            const float c = std::cos(rad), sn = std::sin(rad);
            const auto por = [&](float dx, float dy, float u, float v) {
                // gira em volta do centro: (dx,dy) é o canto relativo ao centro
                const float rx = dx * c - dy * sn;
                const float ry = dx * sn + dy * c;
                vertices_.push_back(SpriteVertex{s.rect.x + rx, s.rect.y + ry, u, v, s.color.r,
                                                 s.color.g, s.color.b, s.color.a});
            };
            por(-hw, -hh, s.uv.u0, s.uv.v1);
            por(hw, -hh, s.uv.u1, s.uv.v1);
            por(hw, hh, s.uv.u1, s.uv.v0);
            por(-hw, hh, s.uv.u0, s.uv.v0);
        }

        indices_.push_back(base + 0);
        indices_.push_back(base + 1);
        indices_.push_back(base + 2);
        indices_.push_back(base + 2);
        indices_.push_back(base + 3);
        indices_.push_back(base + 0);

        ranges_.back().index_count += kQuadIndices;
        ++stats_.sprites;
    }

    stats_.vertices = vertices_.size();
    stats_.indices = indices_.size();
}

}  // namespace eng
