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

MeshData make_quad_mesh(float half) {
    const float h = half > 0.0f ? half : 1.0f;
    MeshData m;
    const float p[4][3] = {{-h, -h, 0.0f}, {h, -h, 0.0f}, {h, h, 0.0f}, {-h, h, 0.0f}};
    const float uv[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    for (int i = 0; i < 4; ++i) {
        m.vertices.push_back(p[i][0]);
        m.vertices.push_back(p[i][1]);
        m.vertices.push_back(p[i][2]);
        m.vertices.push_back(0.0f);
        m.vertices.push_back(0.0f);
        m.vertices.push_back(1.0f);
        m.uvs.push_back(uv[i][0]);
        m.uvs.push_back(uv[i][1]);
    }
    m.indices = {0, 1, 2, 2, 3, 0};
    calcular_tangentes(m);
    return m;
}

void calcular_tangentes(MeshData& mesh) {
    const std::size_t n = mesh.vertex_count();
    if (!mesh.tem_uv() || n == 0) {
        mesh.tangents.clear();
        return;
    }
    std::vector<Vec3> tan(n, Vec3(0.0f));
    std::vector<Vec3> bit(n, Vec3(0.0f));
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const std::uint32_t i0 = mesh.indices[t], i1 = mesh.indices[t + 1],
                            i2 = mesh.indices[t + 2];
        if (i0 >= n || i1 >= n || i2 >= n) continue;
        const Vec3 p0(mesh.vertices[i0 * 6], mesh.vertices[i0 * 6 + 1], mesh.vertices[i0 * 6 + 2]);
        const Vec3 p1(mesh.vertices[i1 * 6], mesh.vertices[i1 * 6 + 1], mesh.vertices[i1 * 6 + 2]);
        const Vec3 p2(mesh.vertices[i2 * 6], mesh.vertices[i2 * 6 + 1], mesh.vertices[i2 * 6 + 2]);
        const Vec2 u0(mesh.uvs[i0 * 2], mesh.uvs[i0 * 2 + 1]);
        const Vec2 u1(mesh.uvs[i1 * 2], mesh.uvs[i1 * 2 + 1]);
        const Vec2 u2(mesh.uvs[i2 * 2], mesh.uvs[i2 * 2 + 1]);
        const Vec3 e1 = p1 - p0;
        const Vec3 e2 = p2 - p0;
        const Vec2 d1 = u1 - u0;
        const Vec2 d2 = u2 - u0;
        const float det = d1.x * d2.y - d2.x * d1.y;
        if (std::fabs(det) < 1e-9f) continue;
        const float r = 1.0f / det;
        const Vec3 tu = (e1 * d2.y - e2 * d1.y) * r;
        const Vec3 tb = (e2 * d1.x - e1 * d2.x) * r;
        for (const std::uint32_t idx : {i0, i1, i2}) {
            tan[idx] += tu;
            bit[idx] += tb;
        }
    }
    mesh.tangents.assign(n * 4, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        const Vec3 nrm(mesh.vertices[i * 6 + 3], mesh.vertices[i * 6 + 4],
                       mesh.vertices[i * 6 + 5]);
        Vec3 t = tan[i];
        if (glm::length(t) < 1e-9f) {
            // fallback: qualquer direção perpendicular à normal
            t = std::fabs(nrm.y) < 0.9f ? glm::cross(nrm, Vec3(0.0f, 1.0f, 0.0f))
                                        : glm::cross(nrm, Vec3(1.0f, 0.0f, 0.0f));
        }
        t = glm::normalize(t - nrm * glm::dot(nrm, t));
        const float sinal = glm::dot(glm::cross(nrm, t), bit[i]) < 0.0f ? -1.0f : 1.0f;
        mesh.tangents[i * 4 + 0] = t.x;
        mesh.tangents[i * 4 + 1] = t.y;
        mesh.tangents[i * 4 + 2] = t.z;
        mesh.tangents[i * 4 + 3] = sinal;
    }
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
    // UV 0..1: o tiling vem do uv_escala do material.
    for (int i = 0; i < 4; ++i) {
        m.uvs.push_back(i == 1 || i == 2 ? 1.0f : 0.0f);
        m.uvs.push_back(i >= 2 ? 1.0f : 0.0f);
    }
    calcular_tangentes(m);
    // Vista de cima (de +y), anti-horário.
    m.indices = {0, 3, 2, 2, 1, 0};
    return m;
}

}  // namespace eng
