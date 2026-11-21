#pragma once
// Carregador glTF 2.0 MÍNIMO: um arquivo, um mesh indexado (posição + normal), sem
// material/textura/animacão/skin/morph.
//
// Subconjunto aceito (o resto é RECUSADO com mensagem, não ignorado em silêncio):
//   - .gltf (JSON) com `buffers[].uri` em data URI base64, ou .glb (container binário)
//   - meshes[0].primitives[0], mode ausente ou 4 (TRIANGLES)
//   - POSITION e NORMAL como VEC3 float (5126); índices ubyte/ushort/uint
//   - accessor com byteOffset e byteStride (honrado); sparse NÃO
//   - primitivas extras do mesmo mesh são ignoradas com aviso contado
//
// Recusado: buffer externo (.bin), .glb com mais de um chunk BIN, primitiva sem NORMAL,
// accessor sparse, mode != TRIANGLES, POSITION que não seja float VEC3.
//
// Puro (nlohmann + memória), sem GL: o teste carrega arquivo e confere contagem sem GPU.
#include <string>
#include <vector>

#include "render/mesh.h"

namespace eng {

struct GltfResult {
    bool ok = false;
    std::string erro;          // preenchido quando ok == false
    std::string nome;          // nome do mesh no arquivo, se houver
    MeshData mesh;
    int primitivas_ignoradas = 0;
    std::string avisos;        // ex.: "material/textura ignorados"
};

GltfResult load_gltf_mesh(const std::string& path);

// Decodifica um data URI base64 (`data:...;base64,XXXX`). Vazio se não for data URI.
std::vector<std::uint8_t> decode_data_uri(const std::string& uri, bool* ok = nullptr);

}  // namespace eng
