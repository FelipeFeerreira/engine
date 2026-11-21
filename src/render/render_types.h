#pragma once
// Tipos do render 2D. Nenhum tipo de OpenGL entra aqui: é o contrato que o jogo vê
// (ADR-001: se GL vazar para o jogo, o backend Vulkan depois custa reescrever a engine).
//
// Convenção de coordenadas do mundo 2D: x para a direita, **y para cima**, origem no
// centro da câmera. `rect` é o **centro** do sprite e seu tamanho em unidades de mundo.
#include <cstddef>
#include <cstdint>

namespace eng {

struct Rect {
    float x = 0.0f;  // centro
    float y = 0.0f;
    float w = 1.0f;
    float h = 1.0f;
};

struct UvRect {
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
};

struct Color {
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

// 0 = atlas padrão do renderer (hoje o único). Textura diferente = quebra de batch.
using TextureId = std::uint32_t;
constexpr TextureId kTextureDefault = 0;

struct Sprite {
    Rect rect;
    UvRect uv;
    Color color;
    int layer = 0;                 // menor desenha antes
    TextureId texture = kTextureDefault;
    float rot = 0.0f;              // graus, anti-horário, em volta do centro do rect
};

// Números do último frame. draw_calls é contado no ponto da chamada de desenho
// (glDrawElements no backend GL), não estimado.
struct DrawStats {
    int draw_calls = 0;
    int texture_switches = 0;
    std::size_t sprites = 0;
    std::size_t vertices = 0;
    std::size_t indices = 0;
};

}  // namespace eng
