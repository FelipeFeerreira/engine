#include "render/gltf.h"

#include <cstring>
#include <fstream>
#include <sstream>

#include "core/log.h"
#include "json/json.hpp"

namespace eng {
namespace {

using oj = nlohmann::ordered_json;

constexpr std::uint32_t kGlbMagic = 0x46546C67;   // "glTF"
constexpr std::uint32_t kChunkJson = 0x4E4F534A;  // "JSON"
constexpr std::uint32_t kChunkBin = 0x004E4942;   // "BIN\0"

std::string falha(const std::string& msg) { return msg; }

int b64_valor(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

}  // namespace

std::vector<std::uint8_t> decode_data_uri(const std::string& uri, bool* ok) {
    std::vector<std::uint8_t> out;
    if (ok) *ok = false;
    if (uri.rfind("data:", 0) != 0) return out;
    const std::size_t pos = uri.find(";base64,");
    if (pos == std::string::npos) return out;
    const std::string dados = uri.substr(pos + 8);

    int buffer = 0;
    int bits = 0;
    for (const char c : dados) {
        if (c == '\n' || c == '\r' || c == ' ' || c == '=') continue;
        const int v = b64_valor(c);
        if (v < 0) return {};
        buffer = (buffer << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    if (ok) *ok = true;
    return out;
}

GltfResult load_gltf_mesh(const std::string& path) {
    GltfResult r;

    std::ifstream f(path, std::ios::binary);
    if (!f) {
        r.erro = falha("nao consegui abrir " + path);
        return r;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)),
                                    std::istreambuf_iterator<char>());
    if (bytes.size() < 12) {
        r.erro = falha("arquivo pequeno demais para glTF/GLB");
        return r;
    }

    std::string json_texto;
    std::vector<std::uint8_t> glb_bin;
    const bool glb = bytes.size() >= 4 &&
                     std::memcmp(bytes.data(), &kGlbMagic, 4) == 0;
    if (glb) {
        std::uint32_t versao = 0, tamanho = 0, offset = 0, tipo = 0;
        std::memcpy(&versao, bytes.data() + 4, 4);
        std::memcpy(&tamanho, bytes.data() + 8, 4);
        if (versao != 2) {
            r.erro = falha("GLB versao " + std::to_string(versao) + " (so aceito 2)");
            return r;
        }
        if (tamanho > bytes.size()) {
            r.erro = falha("GLB truncado: header diz " + std::to_string(tamanho) + " bytes, arquivo tem " +
                           std::to_string(bytes.size()));
            return r;
        }
        std::size_t p = 12;
        int n_bin = 0;
        while (p + 8 <= bytes.size()) {
            std::uint32_t tam_chunk = 0;
            std::memcpy(&tam_chunk, bytes.data() + p, 4);
            std::memcpy(&tipo, bytes.data() + p + 4, 4);
            const std::size_t inicio = p + 8;
            if (inicio + tam_chunk > bytes.size()) break;
            if (tipo == kChunkJson) {
                json_texto.assign(reinterpret_cast<const char*>(bytes.data() + inicio), tam_chunk);
            } else if (tipo == kChunkBin) {
                ++n_bin;
                if (n_bin == 1) {
                    glb_bin.assign(bytes.begin() + static_cast<long>(inicio),
                                   bytes.begin() + static_cast<long>(inicio + tam_chunk));
                }
            }
            p = inicio + tam_chunk;
            offset = static_cast<std::uint32_t>(p);
        }
        (void)offset;
        if (json_texto.empty()) {
            r.erro = falha("GLB sem chunk JSON");
            return r;
        }
        if (n_bin > 1) {
            r.erro = falha("GLB com " + std::to_string(n_bin) + " chunks BIN (so aceito 1)");
            return r;
        }
    } else {
        json_texto.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    oj doc;
    try {
        doc = oj::parse(json_texto);
    } catch (const std::exception& e) {
        r.erro = falha(std::string("JSON invalido: ") + e.what());
        return r;
    }

    if (!doc.contains("asset") || !doc["asset"].contains("version") ||
        !doc["asset"]["version"].is_string()) {
        r.erro = falha("glTF sem asset.version");
        return r;
    }
    const std::string versao_txt = doc["asset"]["version"].get<std::string>();
    if (versao_txt.rfind("2", 0) != 0) {
        r.erro = falha("glTF versao " + versao_txt + " (so aceito 2.x)");
        return r;
    }
    if (!doc.contains("meshes") || !doc["meshes"].is_array() || doc["meshes"].empty()) {
        r.erro = falha("glTF sem meshes");
        return r;
    }
    const oj& mesh0 = doc["meshes"][0];
    if (mesh0.contains("name") && mesh0["name"].is_string()) r.nome = mesh0["name"].get<std::string>();
    if (!mesh0.contains("primitives") || !mesh0["primitives"].is_array() ||
        mesh0["primitives"].empty()) {
        r.erro = falha("mesh sem primitives");
        return r;
    }
    r.primitivas_ignoradas = static_cast<int>(mesh0["primitives"].size()) - 1;
    const oj& prim = mesh0["primitives"][0];

    if (prim.contains("mode") && prim["mode"].is_number() && prim["mode"].get<int>() != 4) {
        r.erro = falha("primitiva mode=" + std::to_string(prim["mode"].get<int>()) +
                       " (so TRIANGLES = 4)");
        return r;
    }
    if (prim.contains("targets")) {
        r.erro = falha("morph targets nao suportados");
        return r;
    }
    if (!prim.contains("attributes") || !prim["attributes"].is_object()) {
        r.erro = falha("primitiva sem attributes");
        return r;
    }
    const oj& attrs = prim["attributes"];
    if (!attrs.contains("POSITION")) {
        r.erro = falha("primitiva sem POSITION");
        return r;
    }
    const bool tem_normal = attrs.contains("NORMAL");
    if (!prim.contains("indices")) {
        r.erro = falha("primitiva sem indices (so mesh indexada)");
        return r;
    }

    // Buffers: data URI no .gltf, ou o chunk BIN no .glb.
    std::vector<std::vector<std::uint8_t>> buffers;
    const oj vazio = oj::array();
    const oj& arr = doc.contains("buffers") ? doc["buffers"] : vazio;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const oj& b = arr[i];
        std::vector<std::uint8_t> dados;
        if (b.contains("uri") && b["uri"].is_string()) {
            const std::string uri = b["uri"].get<std::string>();
            bool ok = false;
            dados = decode_data_uri(uri, &ok);
            if (!ok) {
                r.erro = falha("buffer " + std::to_string(i) + " com uri externa (" + uri +
                               "): so data URI base64 ou GLB");
                return r;
            }
        } else if (!glb_bin.empty()) {
            dados = glb_bin;
        } else {
            r.erro = falha("buffer " + std::to_string(i) + " sem dados");
            return r;
        }
        buffers.push_back(std::move(dados));
    }
    if (buffers.empty()) {
        r.erro = falha("glTF sem buffers");
        return r;
    }

    const auto ler_accessor = [&](const oj& acc, int componentes, int tipo_float,
                                  std::vector<float>* out_f, std::vector<std::uint32_t>* out_u,
                                  std::string& erro) -> bool {
        if (!acc.is_object() || !acc.contains("bufferView")) {
            erro = "accessor sem bufferView";
            return false;
        }
        if (acc.contains("sparse")) {
            erro = "accessor sparse nao suportado";
            return false;
        }
        const int comp = acc.value("componentType", 0);
        const std::size_t count = acc.value("count", 0);
        if (count == 0) {
            erro = "accessor com count 0";
            return false;
        }
        if (comp != tipo_float) {
            erro = "componentType " + std::to_string(comp) + " nao suportado aqui";
            return false;
        }
        const std::string tipo_nome = acc.value("type", std::string());
        // Tamanho do componente em bytes: o índice pode ser ubyte/ushort/uint.
        int tam_comp = 4;
        if (comp == 5120 || comp == 5121) tam_comp = 1;
        else if (comp == 5122 || comp == 5123) tam_comp = 2;
        const int por_vertice = componentes;
        const int bv_index = acc.value("bufferView", 0);
        if (!doc.contains("bufferViews") || bv_index < 0 ||
            static_cast<std::size_t>(bv_index) >= doc["bufferViews"].size()) {
            erro = "bufferView invalido";
            return false;
        }
        const oj& bv = doc["bufferViews"][bv_index];
        const int buf = bv.value("buffer", 0);
        if (buf < 0 || static_cast<std::size_t>(buf) >= buffers.size()) {
            erro = "buffer invalido no bufferView";
            return false;
        }
        const std::size_t off_bv = bv.value("byteOffset", 0);
        const std::size_t off_acc = acc.value("byteOffset", 0);
        const std::size_t stride =
            bv.contains("byteStride") ? bv.value("byteStride", 0) : 0;
        const std::size_t stride_efetivo = stride > 0 ? stride
                                                      : static_cast<std::size_t>(por_vertice) *
                                                            static_cast<std::size_t>(tam_comp);
        const std::vector<std::uint8_t>& dados = buffers[static_cast<std::size_t>(buf)];
        const std::size_t base = off_bv + off_acc;
        if (base + (count - 1) * stride_efetivo + por_vertice * tam_comp > dados.size()) {
            erro = "accessor passou do fim do buffer (" + tipo_nome + ")";
            return false;
        }
        if (out_f) out_f->resize(count * por_vertice);
        if (out_u) out_u->resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint8_t* p = dados.data() + base + i * stride_efetivo;
            for (int c = 0; c < por_vertice; ++c) {
                if (out_f) {
                    float v = 0.0f;
                    std::memcpy(&v, p + c * tam_comp, sizeof(float));
                    (*out_f)[i * por_vertice + c] = v;
                }
            }
            if (out_u) {
                const std::uint8_t* q = dados.data() + base + i * stride_efetivo;
                std::uint32_t idx = 0;
                if (comp == 5121) {
                    idx = *q;
                } else if (comp == 5123) {
                    std::uint16_t v = 0;
                    std::memcpy(&v, q, sizeof(v));
                    idx = v;
                } else {
                    std::memcpy(&idx, q, sizeof(idx));
                }
                (void)0;
                (*out_u)[i] = idx;
            }
        }
        return true;
    };

    std::vector<float> pos, nor;
    std::vector<std::uint32_t> idx;
    std::string erro;
    if (!ler_accessor(doc["accessors"][attrs["POSITION"].get<int>()], 3, 5126, &pos, nullptr,
                      erro)) {
        r.erro = falha("POSITION: " + erro);
        return r;
    }
    if (tem_normal) {
        if (!ler_accessor(doc["accessors"][attrs["NORMAL"].get<int>()], 3, 5126, &nor, nullptr,
                          erro)) {
            r.erro = falha("NORMAL: " + erro);
            return r;
        }
    }
    const int acc_idx = prim["indices"].get<int>();
    if (acc_idx < 0 || static_cast<std::size_t>(acc_idx) >= doc["accessors"].size()) {
        r.erro = falha("accessor de indices invalido");
        return r;
    }
    const int comp_idx = doc["accessors"][acc_idx].value("componentType", 0);
    if (comp_idx != 5121 && comp_idx != 5123 && comp_idx != 5125) {
        r.erro = falha("indices componentType " + std::to_string(comp_idx) +
                       " (aceito 5121/5123/5125)");
        return r;
    }
    if (!ler_accessor(doc["accessors"][acc_idx], 1, comp_idx, nullptr, &idx, erro)) {
        r.erro = falha("indices: " + erro);
        return r;
    }

    if (tem_normal && pos.size() / 3 != nor.size() / 3) {
        r.erro = falha("POSITION e NORMAL com contagens diferentes");
        return r;
    }
    if (idx.size() % 3 != 0) {
        r.erro = falha("indices nao formam triangulos (" + std::to_string(idx.size()) + ")");
        return r;
    }

    const std::size_t n = pos.size() / 3;
    std::string normal_gerada;
    if (!tem_normal) {
        // Sem NORMAL no arquivo: acumula a normal de cada triângulo por vértice e
        // normaliza no fim. É normal suave (vértice compartilhado soma as faces).
        nor.assign(pos.size(), 0.0f);
        for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
            const std::uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
            if (a >= n || b >= n || c >= n) continue;
            const Vec3 pa(pos[a * 3], pos[a * 3 + 1], pos[a * 3 + 2]);
            const Vec3 pb(pos[b * 3], pos[b * 3 + 1], pos[b * 3 + 2]);
            const Vec3 pc(pos[c * 3], pos[c * 3 + 1], pos[c * 3 + 2]);
            const Vec3 nf = glm::cross(pb - pa, pc - pa);
            for (const std::uint32_t v : {a, b, c}) {
                nor[v * 3 + 0] += nf.x;
                nor[v * 3 + 1] += nf.y;
                nor[v * 3 + 2] += nf.z;
            }
        }
        for (std::size_t v = 0; v < n; ++v) {
            const Vec3 soma(nor[v * 3], nor[v * 3 + 1], nor[v * 3 + 2]);
            const float len = glm::length(soma);
            const Vec3 unit = len > 1e-6f ? soma / len : Vec3(0.0f, 1.0f, 0.0f);
            nor[v * 3 + 0] = unit.x;
            nor[v * 3 + 1] = unit.y;
            nor[v * 3 + 2] = unit.z;
        }
        normal_gerada = "normal suave gerada (arquivo sem NORMAL)";
    }
    r.mesh.vertices.resize(n * kMeshFloatsPerVertex);
    for (std::size_t i = 0; i < n; ++i) {
        r.mesh.vertices[i * kMeshFloatsPerVertex + 0] = pos[i * 3 + 0];
        r.mesh.vertices[i * kMeshFloatsPerVertex + 1] = pos[i * 3 + 1];
        r.mesh.vertices[i * kMeshFloatsPerVertex + 2] = pos[i * 3 + 2];
        r.mesh.vertices[i * kMeshFloatsPerVertex + 3] = nor[i * 3 + 0];
        r.mesh.vertices[i * kMeshFloatsPerVertex + 4] = nor[i * 3 + 1];
        r.mesh.vertices[i * kMeshFloatsPerVertex + 5] = nor[i * 3 + 2];
    }
    r.mesh.indices = std::move(idx);
    if (!r.mesh.valido()) {
        r.erro = falha("mesh resultante invalido (indice fora do intervalo)");
        return r;
    }
    if (!normal_gerada.empty()) {
        r.avisos = normal_gerada;
    }
    if (r.primitivas_ignoradas > 0) {
        r.avisos = std::to_string(r.primitivas_ignoradas) + " primitiva(s) extra ignorada(s)";
    }
    if (doc.contains("materials") || doc.contains("textures") || doc.contains("images")) {
        if (!r.avisos.empty()) r.avisos += "; ";
        r.avisos += "material/textura ignorados (desenha com cor unica)";
    }
    ENG_INFO("gltf", "%s: %zu vertices, %zu indices%s%s", path.c_str(), r.mesh.vertex_count(),
             r.mesh.indices.size(), r.nome.empty() ? "" : (", nome " + r.nome).c_str(),
             r.avisos.empty() ? "" : (", " + r.avisos).c_str());
    r.ok = true;
    return r;
}

}  // namespace eng
