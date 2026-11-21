#pragma once
// Sprite batch: junta N sprites em poucas chamadas de desenho.
//
// Regra de quebra de batch (é a mesma para o backend GL e para o null):
//   1. muda a textura  -> nova faixa (nova chamada de desenho);
//   2. a faixa encheu (max_sprites_per_batch) -> nova faixa.
// Os sprites são ordenados por (layer, textura), com ordem estável dentro da mesma
// chave (quem entrou antes desenha antes).
//
// Nada de GL neste arquivo: é o que permite testar batch, ordenação e UV sem GPU.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "render/render_types.h"

namespace eng {

// 8 floats = 32 bytes por vértice: pos(2) + uv(2) + cor(4).
struct SpriteVertex {
    float x = 0.0f, y = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};
constexpr std::size_t kSpriteVertexFloats = 8;
constexpr std::size_t kQuadVertices = 4;
constexpr std::size_t kQuadIndices = 6;

class SpriteBatch {
public:
    // Uma faixa (draw call) por até 16384 sprites: 65536 vértices e 98304 índices,
    // que cabem em índice de 32 bits. 10 mil sprites = 1 chamada.
    explicit SpriteBatch(std::size_t max_sprites_per_batch = 16384);

    void begin();
    void submit(const Sprite& s);
    void end();  // fecha a última faixa e monta vértices/índices

    // Uma faixa = uma chamada de desenho. O backend percorre isto.
    struct Range {
        std::size_t index_offset = 0;  // em índices, não em bytes
        std::size_t index_count = 0;
        std::size_t vertex_offset = 0;
        TextureId texture = kTextureDefault;
        int layer = 0;
    };

    const std::vector<SpriteVertex>& vertices() const { return vertices_; }
    const std::vector<std::uint32_t>& indices() const { return indices_; }
    const std::vector<Range>& ranges() const { return ranges_; }
    const DrawStats& stats() const { return stats_; }
    std::size_t max_sprites_per_batch() const { return max_per_batch_; }

    // Padrão de índices do quad (0,1,2 2,3,0) para a capacidade inteira: o backend
    // sobe isso uma vez no init e nunca mais toca no index buffer.
    static void fill_quad_indices(std::uint32_t* out, std::size_t quads);

private:
    std::size_t max_per_batch_;
    std::vector<Sprite> queue_;
    std::vector<SpriteVertex> vertices_;
    std::vector<std::uint32_t> indices_;
    std::vector<Range> ranges_;
    DrawStats stats_;
};

}  // namespace eng
