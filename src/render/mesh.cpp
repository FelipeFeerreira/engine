#include "render/mesh.h"

#include <cmath>

namespace eng {

MeshData make_cube_mesh(float half) {
    const float h = half > 0.0f ? half : 0.5f;
    MeshData m;
    m.vertices.reserve(24 * kMeshFloatsPerVertex);
    m.indices.reserve(36);

    // Seis faces; cada face tem 4 vértices com a mesma normal (aresta dura, sem suavizar).
    struct Face {
        float nx, ny, nz;
        float corners[4][3];  // em ordem anti-horária vista de fora
    };
    const Face faces[6] = {
        {0, 0, 1, {{-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}}},      // frente
        {0, 0, -1, {{h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h}}}, // trás
        {1, 0, 0, {{h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h}}},      // direita
        {-1, 0, 0, {{-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h}}}, // esquerda
        {0, 1, 0, {{-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h}}},      // topo
        {0, -1, 0, {{-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h}}}, // base
    };

    for (const Face& f : faces) {
        const std::uint32_t base = static_cast<std::uint32_t>(m.vertex_count());
        for (const auto& c : f.corners) {
            m.vertices.push_back(c[0]);
            m.vertices.push_back(c[1]);
            m.vertices.push_back(c[2]);
            m.vertices.push_back(f.nx);
            m.vertices.push_back(f.ny);
            m.vertices.push_back(f.nz);
        }
        // Dois triângulos por face, mantendo o sentido anti-horário.
        m.indices.push_back(base + 0);
        m.indices.push_back(base + 1);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 2);
        m.indices.push_back(base + 3);
        m.indices.push_back(base + 0);
    }
    return m;
}

MeshData make_smooth_cube_mesh(float half) {
    const float h = half > 0.0f ? half : 0.5f;
    MeshData m;
    // 8 cantos; a normal de cada canto é a direção do centro (normalizada).
    int i = 0;
    for (int z = -1; z <= 1; z += 2) {
        for (int y = -1; y <= 1; y += 2) {
            for (int x = -1; x <= 1; x += 2) {
                const Vec3 p(static_cast<float>(x) * h, static_cast<float>(y) * h,
                             static_cast<float>(z) * h);
                const Vec3 n = glm::normalize(p);
                m.vertices.push_back(p.x);
                m.vertices.push_back(p.y);
                m.vertices.push_back(p.z);
                m.vertices.push_back(n.x);
                m.vertices.push_back(n.y);
                m.vertices.push_back(n.z);
                ++i;
            }
        }
    }
    (void)i;
    // 12 triângulos ligando os cantos (ordem fixa, sem precisar de winding perfeito
    // porque o backface culling está desligado).
    const std::uint32_t f[36] = {0, 1, 3, 3, 1, 2, 4, 5, 7, 7, 5, 6, 0, 1, 5, 5, 1, 4,
                                 2, 3, 7, 7, 3, 6, 0, 2, 6, 6, 2, 4, 1, 3, 7, 7, 3, 5};
    m.indices.assign(f, f + 36);
    return m;
}

MeshData make_plane_mesh(float half, float y) {
    const float h = half > 0.0f ? half : 4.0f;
    MeshData m;
    const float v[4][3] = {{-h, y, -h}, {h, y, -h}, {h, y, h}, {-h, y, h}};
    for (const auto& p : v) {
        m.vertices.push_back(p[0]);
        m.vertices.push_back(p[1]);
        m.vertices.push_back(p[2]);
        m.vertices.push_back(0.0f);
        m.vertices.push_back(1.0f);
        m.vertices.push_back(0.0f);
    }
    // Vista de cima (de +y), anti-horário.
    m.indices = {0, 3, 2, 2, 1, 0};
    return m;
}

}  // namespace eng
