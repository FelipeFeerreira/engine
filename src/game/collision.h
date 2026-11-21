#pragma once
// Caixa alinhada aos eixos (AABB) para colisão 2D. Centro + meia-extensão, porque o
// sprite desta engine já é centro + tamanho: não precisa converter nada na hora do teste.
namespace eng {

struct Aabb {
    float cx = 0.0f;
    float cy = 0.0f;
    float hw = 0.0f;
    float hh = 0.0f;
};

inline bool overlaps(const Aabb& a, const Aabb& b) {
    return a.cx - a.hw <= b.cx + b.hw && b.cx - b.hw <= a.cx + a.hw &&
           a.cy - a.hh <= b.cy + b.hh && b.cy - b.hh <= a.cy + a.hh;
}

// Penetração em X (quanto empurrar para separar). Positivo = empurra a caixa `a` para a
// direita, negativo = para a esquerda.
inline float overlap_x(const Aabb& a, const Aabb& b) {
    const float d = a.cx - b.cx;
    const float soma = a.hw + b.hw;
    if (d >= 0.0f) return soma - d;
    return -(soma + d);
}

}  // namespace eng
