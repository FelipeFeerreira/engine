#pragma once
// Carregador glTF 2.0 mínimo de verdade: vários meshes, várias primitivas, material por
// primitiva, buffers embutidos (data URI) OU externos (.bin), e câmera/luz quando o
// arquivo traz.
//
// Subconjunto ACEITO (o resto é recusado com mensagem, não ignorado em silêncio):
//   - .gltf (JSON) e .glb (container binário com 1 chunk JSON + 1 chunk BIN)
//   - buffers: data URI base64, .bin externo relativo ao .gltf, ou o BIN do GLB
//   - TODOS os meshes e TODAS as primitivas (mode ausente ou 4 = TRIANGLES)
//   - POSITION como VEC3 float; NORMAL opcional (se faltar, gera normal suave)
//   - índices ubyte/ushort/uint; accessor com byteOffset/byteStride
//   - material: `pbrMetallicRoughness.baseColorFactor` (cor; textura é ignorada)
//   - hierarquia de nós: `children` + translation/rotation(quaternion)/scale (ou
//     `matrix`), com a matriz do mundo composta pela cadeia até a raiz
//   - TEXCOORD_0 (VEC2 float) e material com `baseColorTexture` (imagem em data URI
//     ou arquivo ao lado do .gltf)
//   - `cameras[0].perspective` (yfov/aspect/znear/zfar) e
//     `extensions.KHR_lights_punctual.lights[0]` (direcional: cor, intensidade e
//     `direction`; sem `direction`, fica a direção padrão e isso vai no log)
// RECUSADO: accessor sparse, morph targets, mode != TRIANGLES, POSITION que não seja
// float VEC3, primitiva sem POSITION ou sem índices, glTF 1.x.
//
// Puro (nlohmann + memória), sem GL: o teste carrega arquivo e confere sem GPU.
#include <cstdint>
#include <string>
#include <vector>

#include "core/math.h"
#include "render/mesh.h"
#include "render/render_types.h"

namespace eng {

struct GltfPrimitiva {
    MeshData mesh;                        // pos+normal; `mesh.uvs` quando há TEXCOORD_0
    Color cor{1.0f, 1.0f, 1.0f, 1.0f};
    std::string material;
    // bytes do arquivo de textura do material (PNG/JPG). Vazio = material só com cor.
    std::vector<std::uint8_t> imagem;
    std::string imagem_uri;
};

struct GltfMesh {
    std::string nome;
    std::vector<GltfPrimitiva> primitivas;
};

struct GltfCameraInfo {
    bool presente = false;
    float yfov_deg = 0.0f;
    float aspecto = 0.0f;  // 0 = não veio no arquivo
    float znear = 0.0f;
    float zfar = 0.0f;
};

struct GltfLightInfo {
    bool presente = false;
    Vec3 direcao{-0.55f, -1.0f, -0.35f};
    Color cor{1.0f, 1.0f, 1.0f, 1.0f};
    float intensidade = 1.0f;
};

struct GltfCena {
    bool ok = false;
    std::string erro;
    std::string avisos;
    std::vector<GltfMesh> meshes;
    struct No {
        std::size_t mesh = 0;  // índice em `meshes`
        Mat4 mundo{1.0f};      // transformação COMPLETA (cadeia pai->filho aplicada)
        Vec3 translacao{0.0f, 0.0f, 0.0f};  // atalho: coluna 3 da matriz do mundo
        std::string nome;
    };
    std::vector<No> nos;  // nós que apontam para um mesh, na ordem do arquivo
    int nos_sem_mesh = 0;
    GltfCameraInfo camera;
    GltfLightInfo luz;
    int primitivas_total = 0;
    int primitivas_ignoradas = 0;

    std::size_t vertices_total() const;
};

// Compatibilidade: primeira primitiva do primeiro mesh (usado pelo bench e pelo editor
// antigo). Para o modelo completo, use load_gltf.
struct GltfResult {
    bool ok = false;
    std::string erro;
    std::string nome;
    MeshData mesh;
    int primitivas_ignoradas = 0;
    std::string avisos;
};

GltfCena load_gltf(const std::string& path);
GltfResult load_gltf_mesh(const std::string& path);

// Decodifica um data URI base64 (`data:...;base64,XXXX`). Vazio se não for data URI.
std::vector<std::uint8_t> decode_data_uri(const std::string& uri, bool* ok = nullptr);

}  // namespace eng
