#pragma once
// Dados de mesh gerados em memória (sem arquivo, sem glTF ainda — glTF é o resto do M4).
// Layout do vértice: posição (3 floats) + normal (3 floats), 24 bytes.
// Puro: o teste verifica contagem, normais unitárias e índices sem precisar de GPU.
#include <cstdint>
#include <vector>

#include "core/math.h"

namespace eng {

constexpr int kMeshFloatsPerVertex = 6;
constexpr int kMeshStrideBytes = kMeshFloatsPerVertex * 4;

struct MeshData {
    std::vector<float> vertices;          // x,y,z, nx,ny,nz
    std::vector<float> uvs;               // u,v por vértice (vazio = sem textura)
    std::vector<float> tangents;           // x,y,z,sinal por vértice (vazio = sem tangente)
    std::vector<std::uint32_t> indices;

    std::size_t vertex_count() const { return vertices.size() / kMeshFloatsPerVertex; }
    bool tem_uv() const { return !uvs.empty() && uvs.size() == vertex_count() * 2; }
    bool tem_tangente() const {
        return !tangents.empty() && tangents.size() == vertex_count() * 4;
    }
    bool valido() const {
        if (vertices.empty() || indices.empty()) return false;
        if (vertices.size() % kMeshFloatsPerVertex != 0) return false;
        if (indices.size() % 3 != 0) return false;
        for (const std::uint32_t i : indices) {
            if (i >= vertex_count()) return false;
        }
        return true;
    }
};

// Cubo com uma normal por face (24 vértices, 36 índices): dá para ver o sombreamento
// diferente em cada lado e provar oclusão dentro do próprio objeto.
MeshData make_cube_mesh(float half = 0.5f);

// Cubo com normal SUAVE: 8 vértices compartilhados e normal = posição normalizada.
// Serve para comparar com o cubo de aresta dura (24 vértices, 1 normal por face).
MeshData make_smooth_cube_mesh(float half = 0.5f);

// Quad no plano xy virado para +z (para os testes de PBR: normal conhecida e UV 0..1).
MeshData make_quad_mesh(float half = 1.0f);

// Calcula a tangente por vértice a partir de posição + UV (usada quando o glTF não traz
// TANGENT). Preenche `tangents` como vec4 (xyz + sinal da bitangente).
void calcular_tangentes(MeshData& mesh);

// Plano no chão (xz), normal +y.
MeshData make_plane_mesh(float half = 4.0f, float y = 0.0f);

}  // namespace eng
