#include "render/gltf.h"

#include <cstring>
#include <cmath>
#include <functional>
#include <filesystem>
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

int b64_valor(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool ler_arquivo(const std::string& caminho, std::vector<std::uint8_t>& out) {
    std::ifstream f(caminho, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// Lê floats de um accessor (componentType 5126) com byteStride honrado.
bool ler_floats(const oj& doc, const std::vector<std::vector<std::uint8_t>>& buffers,
                const oj& acc, int componentes, std::vector<float>& out, std::string& erro) {
    if (!acc.is_object() || !acc.contains("bufferView")) {
        erro = "accessor sem bufferView";
        return false;
    }
    if (acc.contains("sparse")) {
        erro = "accessor sparse nao suportado";
        return false;
    }
    const int comp = acc.value("componentType", 0);
    if (comp != 5126) {
        erro = "componentType " + std::to_string(comp) + " (esperado 5126 float) no " +
               acc.value("type", std::string("?"));
        return false;
    }
    const std::size_t count = acc.value("count", 0);
    if (count == 0) {
        erro = "accessor com count 0";
        return false;
    }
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
    const std::size_t stride = bv.contains("byteStride") ? bv.value("byteStride", 0) : 0;
    const std::size_t stride_ef =
        stride > 0 ? stride : static_cast<std::size_t>(componentes) * sizeof(float);
    const std::vector<std::uint8_t>& dados = buffers[static_cast<std::size_t>(buf)];
    const std::size_t base = off_bv + off_acc;
    if (base + (count - 1) * stride_ef + componentes * sizeof(float) > dados.size()) {
        erro = "accessor passou do fim do buffer";
        return false;
    }
    out.resize(count * static_cast<std::size_t>(componentes));
    for (std::size_t i = 0; i < count; ++i) {
        for (int c = 0; c < componentes; ++c) {
            float v = 0.0f;
            std::memcpy(&v, dados.data() + base + i * stride_ef + c * sizeof(float), sizeof(float));
            out[i * static_cast<std::size_t>(componentes) + c] = v;
        }
    }
    return true;
}

bool ler_indices(const oj& doc, const std::vector<std::vector<std::uint8_t>>& buffers,
                 const oj& acc, std::vector<std::uint32_t>& out, std::string& erro) {
    if (!acc.is_object() || !acc.contains("bufferView")) {
        erro = "accessor de indices sem bufferView";
        return false;
    }
    if (acc.contains("sparse")) {
        erro = "accessor sparse nao suportado";
        return false;
    }
    const int comp = acc.value("componentType", 0);
    if (comp != 5121 && comp != 5123 && comp != 5125) {
        erro = "indices componentType " + std::to_string(comp) + " (aceito 5121/5123/5125)";
        return false;
    }
    const std::size_t count = acc.value("count", 0);
    if (count == 0) {
        erro = "accessor de indices com count 0";
        return false;
    }
    const int bv_index = acc.value("bufferView", 0);
    if (!doc.contains("bufferViews") || bv_index < 0 ||
        static_cast<std::size_t>(bv_index) >= doc["bufferViews"].size()) {
        erro = "bufferView invalido nos indices";
        return false;
    }
    const oj& bv = doc["bufferViews"][bv_index];
    const int buf = bv.value("buffer", 0);
    if (buf < 0 || static_cast<std::size_t>(buf) >= buffers.size()) {
        erro = "buffer invalido nos indices";
        return false;
    }
    const std::size_t tam = comp == 5121 ? 1 : (comp == 5123 ? 2 : 4);
    const std::size_t off_bv = bv.value("byteOffset", 0);
    const std::size_t off_acc = acc.value("byteOffset", 0);
    const std::size_t stride = bv.contains("byteStride") ? bv.value("byteStride", 0) : 0;
    const std::size_t stride_ef = stride > 0 ? stride : tam;
    const std::vector<std::uint8_t>& dados = buffers[static_cast<std::size_t>(buf)];
    const std::size_t base = off_bv + off_acc;
    if (base + (count - 1) * stride_ef + tam > dados.size()) {
        erro = "indices passaram do fim do buffer";
        return false;
    }
    out.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t* q = dados.data() + base + i * stride_ef;
        if (comp == 5121) {
            out[i] = *q;
        } else if (comp == 5123) {
            std::uint16_t v = 0;
            std::memcpy(&v, q, sizeof(v));
            out[i] = v;
        } else {
            std::uint32_t v = 0;
            std::memcpy(&v, q, sizeof(v));
            out[i] = v;
        }
    }
    return true;
}

// JOINTS_0: 4 inteiros por vértice (ubyte ou ushort).
bool ler_juntas(const oj& doc, const std::vector<std::vector<std::uint8_t>>& buffers,
                const oj& acc, std::vector<std::int32_t>& out, std::string& erro) {
    if (!acc.is_object() || !acc.contains("bufferView")) {
        erro = "JOINTS_0 sem bufferView";
        return false;
    }
    const int comp = acc.value("componentType", 0);
    if (comp != 5121 && comp != 5123) {
        erro = "JOINTS_0 componentType " + std::to_string(comp) + " (aceito 5121/5123)";
        return false;
    }
    const std::size_t count = acc.value("count", 0);
    const int bv_index = acc.value("bufferView", 0);
    if (count == 0 || bv_index < 0 ||
        static_cast<std::size_t>(bv_index) >= doc["bufferViews"].size()) {
        erro = "JOINTS_0 com accessor invalido";
        return false;
    }
    const oj& bv = doc["bufferViews"][bv_index];
    const int buf = bv.value("buffer", 0);
    if (buf < 0 || static_cast<std::size_t>(buf) >= buffers.size()) {
        erro = "JOINTS_0 com buffer invalido";
        return false;
    }
    const std::size_t tam = comp == 5121 ? 1 : 2;
    const std::size_t base = bv.value("byteOffset", 0) + acc.value("byteOffset", 0);
    const std::size_t stride = bv.contains("byteStride") ? bv.value("byteStride", 0) : tam * 4;
    const std::vector<std::uint8_t>& dados = buffers[static_cast<std::size_t>(buf)];
    if (base + (count - 1) * stride + tam * 4 > dados.size()) {
        erro = "JOINTS_0 passou do fim do buffer";
        return false;
    }
    out.resize(count * 4);
    for (std::size_t i = 0; i < count; ++i) {
        for (int c = 0; c < 4; ++c) {
            const std::uint8_t* q = dados.data() + base + i * stride + c * tam;
            if (comp == 5121) {
                out[i * 4 + c] = *q;
            } else {
                std::uint16_t v = 0;
                std::memcpy(&v, q, sizeof(v));
                out[i * 4 + c] = v;
            }
        }
    }
    return true;
}

// MAT4 float (inverseBindMatrices), coluna por coluna como o glTF guarda.
bool ler_matrizes(const oj& doc, const std::vector<std::vector<std::uint8_t>>& buffers,
                  const oj& acc, std::vector<Mat4>& out, std::string& erro) {
    if (!acc.is_object() || !acc.contains("bufferView")) {
        erro = "inverseBindMatrices sem bufferView";
        return false;
    }
    if (acc.value("componentType", 0) != 5126 || acc.value("type", std::string("")) != "MAT4") {
        erro = "inverseBindMatrices precisa ser MAT4 float";
        return false;
    }
    const std::size_t count = acc.value("count", 0);
    const int bv_index = acc.value("bufferView", 0);
    if (count == 0 || bv_index < 0 ||
        static_cast<std::size_t>(bv_index) >= doc["bufferViews"].size()) {
        erro = "inverseBindMatrices com accessor invalido";
        return false;
    }
    const oj& bv = doc["bufferViews"][bv_index];
    const int buf = bv.value("buffer", 0);
    if (buf < 0 || static_cast<std::size_t>(buf) >= buffers.size()) {
        erro = "inverseBindMatrices com buffer invalido";
        return false;
    }
    const std::size_t base = bv.value("byteOffset", 0) + acc.value("byteOffset", 0);
    const std::size_t stride = bv.contains("byteStride") ? bv.value("byteStride", 0) : 64;
    const std::vector<std::uint8_t>& dados = buffers[static_cast<std::size_t>(buf)];
    if (base + (count - 1) * stride + 64 > dados.size()) {
        erro = "inverseBindMatrices passou do fim do buffer";
        return false;
    }
    out.resize(count, Mat4(1.0f));
    for (std::size_t i = 0; i < count; ++i) {
        float f[16] = {};
        std::memcpy(f, dados.data() + base + i * stride, sizeof(f));
        Mat4 m(1.0f);
        for (int col = 0; col < 4; ++col) {
            for (int lin = 0; lin < 4; ++lin) m[col][lin] = f[col * 4 + lin];
        }
        out[i] = m;
    }
    return true;
}

// Normal suave quando o arquivo não traz NORMAL: soma a normal de cada triângulo.
void gerar_normais_suaves(const std::vector<float>& pos, const std::vector<std::uint32_t>& idx,
                          std::vector<float>& nor) {
    const std::size_t n = pos.size() / 3;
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
}

}  // namespace

std::size_t GltfCena::vertices_total() const {
    std::size_t n = 0;
    for (const GltfMesh& m : meshes) {
        for (const GltfPrimitiva& p : m.primitivas) n += p.mesh.vertex_count();
    }
    return n;
}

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

GltfCena load_gltf(const std::string& path) {
    GltfCena cena;

    std::vector<std::uint8_t> bytes;
    if (!ler_arquivo(path, bytes)) {
        cena.erro = "nao consegui abrir " + path;
        return cena;
    }
    if (bytes.size() < 12) {
        cena.erro = "arquivo pequeno demais para glTF/GLB";
        return cena;
    }

    std::string json_texto;
    std::vector<std::uint8_t> glb_bin;
    const bool glb = std::memcmp(bytes.data(), &kGlbMagic, 4) == 0;
    if (glb) {
        std::uint32_t versao = 0, tamanho = 0;
        std::memcpy(&versao, bytes.data() + 4, 4);
        std::memcpy(&tamanho, bytes.data() + 8, 4);
        if (versao != 2) {
            cena.erro = "GLB versao " + std::to_string(versao) + " (so aceito 2)";
            return cena;
        }
        if (tamanho > bytes.size()) {
            cena.erro = "GLB truncado";
            return cena;
        }
        std::size_t p = 12;
        int n_bin = 0;
        while (p + 8 <= bytes.size()) {
            std::uint32_t tam_chunk = 0, tipo = 0;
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
        }
        if (json_texto.empty()) {
            cena.erro = "GLB sem chunk JSON";
            return cena;
        }
        if (n_bin > 1) {
            cena.erro = "GLB com " + std::to_string(n_bin) + " chunks BIN (so aceito 1)";
            return cena;
        }
    } else {
        json_texto.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    oj doc;
    try {
        doc = oj::parse(json_texto);
    } catch (const std::exception& e) {
        cena.erro = std::string("JSON invalido: ") + e.what();
        return cena;
    }
    if (!doc.contains("asset") || !doc["asset"].contains("version") ||
        !doc["asset"]["version"].is_string()) {
        cena.erro = "glTF sem asset.version";
        return cena;
    }
    const std::string versao_txt = doc["asset"]["version"].get<std::string>();
    if (versao_txt.rfind("2", 0) != 0) {
        cena.erro = "glTF versao " + versao_txt + " (so aceito 2.x)";
        return cena;
    }
    if (!doc.contains("meshes") || !doc["meshes"].is_array() || doc["meshes"].empty()) {
        cena.erro = "glTF sem meshes";
        return cena;
    }

    // Buffers: data URI, .bin externo (relativo ao .gltf) ou o BIN do GLB.
    std::vector<std::vector<std::uint8_t>> buffers;
    const std::filesystem::path pasta = std::filesystem::path(path).parent_path();
    const oj vazio = oj::array();
    const oj& arr = doc.contains("buffers") ? doc["buffers"] : vazio;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const oj& b = arr[i];
        std::vector<std::uint8_t> dados;
        bool tem = false;
        if (b.contains("uri") && b["uri"].is_string()) {
            const std::string uri = b["uri"].get<std::string>();
            if (uri.rfind("data:", 0) == 0) {
                dados = decode_data_uri(uri, &tem);
                if (!tem) {
                    cena.erro = "buffer " + std::to_string(i) + " com data URI base64 invalido";
                    return cena;
                }
            } else {
                // .bin externo: caminho relativo à pasta do .gltf
                const std::filesystem::path alvo = pasta / uri;
                tem = ler_arquivo(alvo.string(), dados);
                if (!tem) {
                    cena.erro = "buffer externo nao encontrado: " + alvo.string();
                    return cena;
                }
                ENG_INFO("gltf", "buffer externo %s: %zu bytes", alvo.string().c_str(),
                         dados.size());
            }
        } else if (!glb_bin.empty()) {
            dados = glb_bin;
            tem = true;
        }
        if (!tem) {
            cena.erro = "buffer " + std::to_string(i) + " sem dados";
            return cena;
        }
        buffers.push_back(std::move(dados));
    }
    if (buffers.empty()) {
        cena.erro = "glTF sem buffers";
        return cena;
    }

    // Cores dos materiais (baseColorFactor; a textura é lida logo abaixo e multiplicada).
    std::vector<Color> cores_material;
    std::vector<std::string> nomes_material;
    if (doc.contains("materials") && doc["materials"].is_array()) {
        for (const auto& m : doc["materials"]) {
            Color cor{1.0f, 1.0f, 1.0f, 1.0f};
            if (m.contains("pbrMetallicRoughness") &&
                m["pbrMetallicRoughness"].contains("baseColorFactor")) {
                const auto& f = m["pbrMetallicRoughness"]["baseColorFactor"];
                if (f.is_array() && f.size() >= 3) {
                    cor = Color{f[0].get<float>(), f[1].get<float>(), f[2].get<float>(),
                                f.size() >= 4 ? f[3].get<float>() : 1.0f};
                }
            }
            cores_material.push_back(cor);
            nomes_material.push_back(m.value("name", std::string("")));
        }
    }

    // Texturas: materials[].baseColorTexture.index -> textures[].source -> images[].uri
    // (data URI ou arquivo ao lado do .gltf). Bytes ficam crus; quem decodifica é a engine.
    std::vector<int> materiais_textura;
    std::vector<int> fontes_textura;
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> imagens_textura;
    if (doc.contains("textures") && doc["textures"].is_array()) {
        for (const auto& t : doc["textures"]) {
            fontes_textura.push_back(t.value("source", -1));
        }
    }
    if (doc.contains("images") && doc["images"].is_array()) {
        for (const auto& im : doc["images"]) {
            std::string uri_img = im.value("uri", std::string(""));
            std::vector<std::uint8_t> bytes;
            bool ok_img = false;
            if (!uri_img.empty()) {
                if (uri_img.rfind("data:", 0) == 0) {
                    bytes = decode_data_uri(uri_img, &ok_img);
                } else {
                    const std::filesystem::path alvo = pasta / uri_img;
                    ok_img = ler_arquivo(alvo.string(), bytes);
                    if (ok_img) uri_img = alvo.string();
                }
            }
            imagens_textura.emplace_back(uri_img, ok_img ? bytes : std::vector<std::uint8_t>{});
        }
    }
    if (doc.contains("materials") && doc["materials"].is_array()) {
        for (const auto& m : doc["materials"]) {
            int tex = -1;
            if (m.contains("pbrMetallicRoughness") &&
                m["pbrMetallicRoughness"].contains("baseColorTexture")) {
                const auto& bct = m["pbrMetallicRoughness"]["baseColorTexture"];
                if (bct.contains("index") && bct["index"].is_number()) {
                    tex = bct["index"].get<int>();
                }
            }
            materiais_textura.push_back(tex);
        }
    }

    // Materiais PBR completos (fatores + texturas como bytes crus).
    if (doc.contains("materials") && doc["materials"].is_array()) {
        const auto carregar_img = [&](int tex_index, std::vector<std::uint8_t>& destino,
                                      std::string& erro) -> bool {
            if (tex_index < 0 || tex_index >= static_cast<int>(fontes_textura.size())) return true;
            const int img = fontes_textura[static_cast<std::size_t>(tex_index)];
            if (img < 0 || img >= static_cast<int>(imagens_textura.size())) return true;
            const auto& par = imagens_textura[static_cast<std::size_t>(img)];
            if (par.second.empty()) {
                erro = "imagem da textura nao carregou: " + par.first;
                return false;
            }
            destino = par.second;
            return true;
        };
        for (const auto& m : doc["materials"]) {
            GltfMaterial mat;
            mat.nome = m.value("name", std::string("material"));
            const oj pbr = m.contains("pbrMetallicRoughness") ? m["pbrMetallicRoughness"]
                                                              : oj::object();
            if (pbr.contains("baseColorFactor") && pbr["baseColorFactor"].is_array() &&
                pbr["baseColorFactor"].size() >= 3) {
                const auto& f = pbr["baseColorFactor"];
                mat.base = Color{f[0].get<float>(), f[1].get<float>(), f[2].get<float>(),
                                 f.size() >= 4 ? f[3].get<float>() : 1.0f};
            }
            mat.metallic = pbr.value("metallicFactor", 1.0f);
            mat.roughness = pbr.value("roughnessFactor", 1.0f);
            std::string erro_img;
            if (pbr.contains("baseColorTexture") && pbr["baseColorTexture"].contains("index")) {
                if (!carregar_img(pbr["baseColorTexture"]["index"].get<int>(), mat.base_img,
                                  erro_img)) {
                    cena.erro = erro_img;
                    return cena;
                }
            }
            if (pbr.contains("metallicRoughnessTexture") &&
                pbr["metallicRoughnessTexture"].contains("index")) {
                if (!carregar_img(pbr["metallicRoughnessTexture"]["index"].get<int>(), mat.mr_img,
                                  erro_img)) {
                    cena.erro = erro_img;
                    return cena;
                }
            }
            if (m.contains("normalTexture") && m["normalTexture"].contains("index")) {
                if (!carregar_img(m["normalTexture"]["index"].get<int>(), mat.normal_img,
                                  erro_img)) {
                    cena.erro = erro_img;
                    return cena;
                }
                mat.normal_scale = m["normalTexture"].value("scale", 1.0f);
            }
            if (m.contains("emissiveFactor") && m["emissiveFactor"].is_array() &&
                m["emissiveFactor"].size() >= 3) {
                mat.emissivo = Color{m["emissiveFactor"][0].get<float>(),
                                     m["emissiveFactor"][1].get<float>(),
                                     m["emissiveFactor"][2].get<float>(), 1.0f};
            }
            if (m.contains("emissiveTexture") && m["emissiveTexture"].contains("index")) {
                if (!carregar_img(m["emissiveTexture"]["index"].get<int>(), mat.emissivo_img,
                                  erro_img)) {
                    cena.erro = erro_img;
                    return cena;
                }
            }
            if (m.contains("extensions") && m["extensions"].contains("KHR_materials_occlusion")) {
                const auto& oc = m["extensions"]["KHR_materials_occlusion"];
                mat.occlusion = oc.value("strength", 1.0f);
            }
            cena.materiais.push_back(std::move(mat));
        }
    }

    // Todos os meshes e todas as primitivas.
    bool alguma_normal_gerada = false;
    bool alguma_mode_ignorada = false;
    for (const auto& m : doc["meshes"]) {
        GltfMesh gm;
        gm.nome = m.value("name", std::string("mesh"));
        if (!m.contains("primitives") || !m["primitives"].is_array() || m["primitives"].empty()) {
            cena.erro = "mesh '" + gm.nome + "' sem primitives";
            return cena;
        }
        for (const auto& prim : m["primitives"]) {
            if (prim.contains("mode") && prim["mode"].is_number() &&
                prim["mode"].get<int>() != 4) {
                ++cena.primitivas_ignoradas;
                alguma_mode_ignorada = true;
                continue;  // ignora a primitiva, mas avisa no fim
            }
            if (prim.contains("targets")) {
                cena.erro = "morph targets nao suportados";
                return cena;
            }
            if (!prim.contains("attributes") || !prim["attributes"].is_object() ||
                !prim["attributes"].contains("POSITION")) {
                cena.erro = "primitiva do mesh '" + gm.nome + "' sem POSITION";
                return cena;
            }
            if (!prim.contains("indices")) {
                cena.erro = "primitiva do mesh '" + gm.nome + "' sem indices";
                return cena;
            }
            const oj& attrs = prim["attributes"];
            std::vector<float> pos, nor;
            std::vector<std::uint32_t> idx;
            std::string erro;
            if (!ler_floats(doc, buffers, doc["accessors"][attrs["POSITION"].get<int>()], 3, pos,
                            erro)) {
                cena.erro = "POSITION (" + gm.nome + "): " + erro;
                return cena;
            }
            const bool tem_normal = attrs.contains("NORMAL");
            if (tem_normal &&
                !ler_floats(doc, buffers, doc["accessors"][attrs["NORMAL"].get<int>()], 3, nor,
                            erro)) {
                cena.erro = "NORMAL (" + gm.nome + "): " + erro;
                return cena;
            }
            if (!ler_indices(doc, buffers, doc["accessors"][prim["indices"].get<int>()], idx,
                             erro)) {
                cena.erro = "indices (" + gm.nome + "): " + erro;
                return cena;
            }
            if (pos.size() % 3 != 0 || idx.size() % 3 != 0) {
                cena.erro = "POSITION ou indices com tamanho invalido em '" + gm.nome + "'";
                return cena;
            }
            if (tem_normal && nor.size() != pos.size()) {
                cena.erro = "POSITION e NORMAL com contagens diferentes em '" + gm.nome + "'";
                return cena;
            }
            if (!tem_normal) {
                gerar_normais_suaves(pos, idx, nor);
                alguma_normal_gerada = true;
            }
            GltfPrimitiva gp;
            const std::size_t n = pos.size() / 3;
            if (attrs.contains("JOINTS_0") && attrs.contains("WEIGHTS_0")) {
                std::vector<std::int32_t> juntas;
                if (!ler_juntas(doc, buffers, doc["accessors"][attrs["JOINTS_0"].get<int>()],
                                juntas, erro)) {
                    cena.erro = "JOINTS_0 (" + gm.nome + "): " + erro;
                    return cena;
                }
                std::vector<float> pesos;
                if (!ler_floats(doc, buffers, doc["accessors"][attrs["WEIGHTS_0"].get<int>()], 4,
                                pesos, erro)) {
                    cena.erro = "WEIGHTS_0 (" + gm.nome + "): " + erro;
                    return cena;
                }
                if (juntas.size() == n * 4 && pesos.size() == n * 4) {
                    gp.joints = std::move(juntas);
                    gp.pesos = std::move(pesos);
                } else {
                    cena.erro = "JOINTS_0/WEIGHTS_0 com contagem diferente dos vertices em '" +
                                gm.nome + "'";
                    return cena;
                }
            }
            if (attrs.contains("TANGENT")) {
                std::vector<float> tan;
                if (!ler_floats(doc, buffers, doc["accessors"][attrs["TANGENT"].get<int>()], 4,
                                tan, erro)) {
                    cena.erro = "TANGENT (" + gm.nome + "): " + erro;
                    return cena;
                }
                if (tan.size() == n * 4) gp.mesh.tangents = std::move(tan);
            }
            if (attrs.contains("TEXCOORD_0")) {
                std::vector<float> uv;
                if (!ler_floats(doc, buffers, doc["accessors"][attrs["TEXCOORD_0"].get<int>()], 2,
                                uv, erro)) {
                    cena.erro = "TEXCOORD_0 (" + gm.nome + "): " + erro;
                    return cena;
                }
                if (uv.size() == n * 2) gp.mesh.uvs = std::move(uv);
            }
            gp.mesh.vertices.resize(n * kMeshFloatsPerVertex);
            for (std::size_t i = 0; i < n; ++i) {
                gp.mesh.vertices[i * 6 + 0] = pos[i * 3 + 0];
                gp.mesh.vertices[i * 6 + 1] = pos[i * 3 + 1];
                gp.mesh.vertices[i * 6 + 2] = pos[i * 3 + 2];
                gp.mesh.vertices[i * 6 + 3] = nor[i * 3 + 0];
                gp.mesh.vertices[i * 6 + 4] = nor[i * 3 + 1];
                gp.mesh.vertices[i * 6 + 5] = nor[i * 3 + 2];
            }
            gp.mesh.indices = std::move(idx);
            if (!gp.mesh.tem_tangente() && gp.mesh.tem_uv()) {
                // glTF sem TANGENT: calculo pela UV (documentado no docs/M5.md)
                calcular_tangentes(gp.mesh);
            }
            if (!gp.mesh.valido()) {
                cena.erro = "mesh invalido em '" + gm.nome + "' (indice fora do intervalo)";
                return cena;
            }
            if (prim.contains("material") && prim["material"].is_number()) {
                const std::size_t mat = prim["material"].get<std::size_t>();
                if (mat < cena.materiais.size()) {
                    gp.cor = cena.materiais[mat].base;
                    gp.material = cena.materiais[mat].nome;
                    gp.mat_index = static_cast<int>(mat);
                }
                // Textura do material: baseColorTexture -> textures[i].source -> images[j]
                if (mat < cena.materiais.size() && !cena.materiais[mat].base_img.empty()) {
                    gp.imagem = cena.materiais[mat].base_img;
                    gp.imagem_uri = cena.materiais[mat].nome;
                } else if (mat < materiais_textura.size() && materiais_textura[mat] >= 0) {
                    const int tex = materiais_textura[mat];
                    if (tex < static_cast<int>(fontes_textura.size())) {
                        const int img = fontes_textura[static_cast<std::size_t>(tex)];
                        if (img >= 0 && img < static_cast<int>(imagens_textura.size())) {
                            const auto& par = imagens_textura[static_cast<std::size_t>(img)];
                            gp.imagem = par.second;
                            gp.imagem_uri = par.first;
                            if (gp.imagem.empty()) {
                                cena.erro = "imagem da textura nao carregou: " + par.first +
                                            " (material '" + gp.material + "')";
                                return cena;
                            }
                        }
                    }
                }
            }
            gm.primitivas.push_back(std::move(gp));
            ++cena.primitivas_total;
        }
        cena.meshes.push_back(std::move(gm));
    }
    if (cena.primitivas_total == 0) {
        cena.erro = "nenhuma primitiva desenhavel (mode != TRIANGLES?)";
        return cena;
    }
    if (alguma_normal_gerada) cena.avisos += "normal suave gerada (arquivo sem NORMAL); ";
    if (alguma_mode_ignorada) {
        cena.avisos += std::to_string(cena.primitivas_ignoradas) +
                       " primitiva(s) com mode != TRIANGLES ignorada(s); ";
    }

    // Hierarquia de nós: matriz local (T*R*S ou `matrix`) composta até a raiz.
    if (doc.contains("nodes") && doc["nodes"].is_array()) {
        const std::size_t total = doc["nodes"].size();
        std::vector<std::vector<std::size_t>> filhos(total);
        std::vector<std::string> nomes_no(total);
        std::vector<Mat4> locais(total, Mat4(1.0f));
        std::vector<int> mesh_do_no(total, -1);
        std::vector<bool> tem_pai(total, false);

        cena.nos_base.resize(total);
        for (std::size_t i = 0; i < total; ++i) {
            const auto& no = doc["nodes"][i];
            nomes_no[i] = no.value("name", std::string("no"));
            GltfNoBase& nb = cena.nos_base[i];
            nb.nome = nomes_no[i];
            if (no.contains("children") && no["children"].is_array()) {
                for (const auto& c : no["children"]) {
                    const std::size_t ci = c.get<std::size_t>();
                    if (ci < total) {
                        filhos[i].push_back(ci);
                        tem_pai[ci] = true;
                    }
                }
            }
            if (no.contains("mesh") && no["mesh"].is_number()) {
                mesh_do_no[i] = no["mesh"].get<int>();
                nb.mesh = mesh_do_no[i];
            }
            if (no.contains("skin") && no["skin"].is_number()) {
                nb.skin = no["skin"].get<int>();
            }
            nb.filhos.clear();
            for (const std::size_t f : filhos[i]) nb.filhos.push_back(static_cast<int>(f));
            Mat4 m(1.0f);
            Vec3 t(0.0f);
            Vec3 s(1.0f);
            Quat q(1.0f, 0.0f, 0.0f, 0.0f);
            if (no.contains("matrix") && no["matrix"].is_array() && no["matrix"].size() == 16) {
                // glTF guarda a matriz por coluna
                for (int col = 0; col < 4; ++col) {
                    for (int lin = 0; lin < 4; ++lin) {
                        m[col][lin] = no["matrix"][col * 4 + lin].get<float>();
                    }
                }
            } else {
                // t/s/q vêm do escopo de fora: nb.translacao/rotacao/escala usam os mesmos
                if (no.contains("translation") && no["translation"].is_array() &&
                    no["translation"].size() >= 3) {
                    t = Vec3(no["translation"][0].get<float>(), no["translation"][1].get<float>(),
                             no["translation"][2].get<float>());
                }
                if (no.contains("scale") && no["scale"].is_array() && no["scale"].size() >= 3) {
                    s = Vec3(no["scale"][0].get<float>(), no["scale"][1].get<float>(),
                             no["scale"][2].get<float>());
                }
                if (no.contains("rotation") && no["rotation"].is_array() &&
                    no["rotation"].size() >= 4) {
                    // glTF: quaternion (x, y, z, w) -> glm: (w, x, y, z)
                    q = Quat(no["rotation"][3].get<float>(), no["rotation"][0].get<float>(),
                             no["rotation"][1].get<float>(), no["rotation"][2].get<float>());
                }
                m = glm::translate(Mat4(1.0f), t) * glm::mat4_cast(q) * glm::scale(Mat4(1.0f), s);
            }
            nb.translacao = t;
            nb.rotacao = q;
            nb.escala = s;
            nb.tem_matriz = no.contains("matrix");
            nb.matriz = m;
            locais[i] = m;
        }

        // Raízes: as listadas em scenes[0].nodes; se não houver, os nós sem pai.
        std::vector<std::size_t> raizes;
        if (doc.contains("scenes") && doc["scenes"].is_array() && !doc["scenes"].empty() &&
            doc["scenes"][0].contains("nodes")) {
            for (const auto& r : doc["scenes"][0]["nodes"]) {
                const std::size_t ri = r.get<std::size_t>();
                if (ri < total) raizes.push_back(ri);
            }
        }
        if (raizes.empty()) {
            for (std::size_t i = 0; i < total; ++i) {
                if (!tem_pai[i]) raizes.push_back(i);
            }
        }

        // Percorre a árvore compondo as matrizes (com guarda contra ciclo).
        std::vector<int> visitado(total, 0);
        std::function<void(std::size_t, const Mat4&)> visita = [&](std::size_t i,
                                                                   const Mat4& pai) {
            if (i >= total || visitado[i] >= 2) return;
            ++visitado[i];
            const Mat4 mundo = pai * locais[i];
            if (mesh_do_no[i] >= 0 && static_cast<std::size_t>(mesh_do_no[i]) < cena.meshes.size()) {
                GltfCena::No n;
                n.mesh = static_cast<std::size_t>(mesh_do_no[i]);
                n.mundo = mundo;
                n.translacao = Vec3(mundo[3]);
                n.nome = nomes_no[i];
                cena.nos.push_back(n);
            } else {
                ++cena.nos_sem_mesh;
            }
            for (const std::size_t f : filhos[i]) visita(f, mundo);
        };
        cena.raizes.clear();
        for (const std::size_t r : raizes) cena.raizes.push_back(static_cast<int>(r));
        for (const std::size_t r : raizes) visita(r, Mat4(1.0f));
        // pai de cada nó (para o runtime da animação)
        for (std::size_t i = 0; i < total; ++i) {
            for (const std::size_t f : filhos[i]) {
                if (f < total) cena.nos_base[f].pai = static_cast<int>(i);
            }
        }
    }

    // Skins: juntas e a matriz inversa da pose de repouso.
    if (doc.contains("skins") && doc["skins"].is_array()) {
        for (const auto& sk : doc["skins"]) {
            GltfSkin skin;
            if (sk.contains("joints") && sk["joints"].is_array()) {
                for (const auto& j : sk["joints"]) skin.juntas.push_back(j.get<int>());
            }
            if (skin.juntas.empty()) {
                cena.erro = "skin sem joints";
                return cena;
            }
            if (sk.contains("inverseBindMatrices") && sk["inverseBindMatrices"].is_number()) {
                std::string erro_ibm;
                if (!ler_matrizes(doc, buffers,
                                  doc["accessors"][sk["inverseBindMatrices"].get<int>()],
                                  skin.inversa_repouso, erro_ibm)) {
                    cena.erro = "skin: " + erro_ibm;
                    return cena;
                }
            }
            if (skin.inversa_repouso.size() != skin.juntas.size()) {
                skin.inversa_repouso.assign(skin.juntas.size(), Mat4(1.0f));
                cena.avisos += "skin sem inverseBindMatrices: usei identidade; ";
            }
            cena.skins.push_back(std::move(skin));
        }
    }

    // Animações: canais (nó + caminho) e samplers (tempos + valores).
    if (doc.contains("animations") && doc["animations"].is_array()) {
        for (const auto& an : doc["animations"]) {
            GltfAnimacao anim;
            anim.nome = an.value("name", std::string("animacao"));
            if (!an.contains("channels") || !an.contains("samplers")) continue;
            const oj& samp = an["samplers"];
            for (const auto& ch : an["channels"]) {
                if (!ch.contains("sampler") || !ch.contains("target")) continue;
                const auto& alvo = ch["target"];
                if (!alvo.contains("node") || !alvo.contains("path")) continue;
                const std::string caminho = alvo["path"].get<std::string>();
                GltfCanal canal;
                canal.no = alvo["node"].get<int>();
                if (caminho == "translation") {
                    canal.caminho = GltfCaminho::Translacao;
                } else if (caminho == "rotation") {
                    canal.caminho = GltfCaminho::Rotacao;
                } else if (caminho == "scale") {
                    canal.caminho = GltfCaminho::Escala;
                } else {
                    cena.avisos += "canal '" + caminho + "' ignorado (so T/R/S); ";
                    continue;
                }
                const int si = ch["sampler"].get<int>();
                if (si < 0 || static_cast<std::size_t>(si) >= samp.size()) continue;
                const auto& sm = samp[si];
                const std::string interp = sm.value("interpolation", std::string("LINEAR"));
                if (interp == "CUBICSPLINE") {
                    cena.avisos += "interpolacao CUBICSPLINE tratada como LINEAR; ";
                } else if (interp == "STEP") {
                    canal.interpolacao = GltfInterp::Step;
                }
                std::string erro_anim;
                if (!ler_floats(doc, buffers, doc["accessors"][sm["input"].get<int>()], 1,
                                canal.tempos, erro_anim)) {
                    cena.erro = "animacao input: " + erro_anim;
                    return cena;
                }
                std::vector<float> vals;
                const int componentes = canal.caminho == GltfCaminho::Rotacao ? 4 : 3;
                if (!ler_floats(doc, buffers, doc["accessors"][sm["output"].get<int>()],
                                componentes, vals, erro_anim)) {
                    cena.erro = "animacao output: " + erro_anim;
                    return cena;
                }
                canal.valores.resize(canal.tempos.size());
                for (std::size_t k = 0; k < canal.tempos.size(); ++k) {
                    Vec4 v(0.0f);
                    for (int c = 0; c < componentes; ++c) v[c] = vals[k * componentes + c];
                    if (componentes == 3) v.w = 0.0f;
                    canal.valores[k] = v;
                }
                if (!canal.tempos.empty()) {
                    anim.duracao = std::fmax(anim.duracao, canal.tempos.back());
                }
                anim.canais.push_back(std::move(canal));
            }
            cena.animacoes.push_back(std::move(anim));
        }
    }
    if (cena.nos.empty()) {
        // Sem nós: desenha cada mesh na origem (não é erro).
        for (std::size_t i = 0; i < cena.meshes.size(); ++i) {
            GltfCena::No n;
            n.mesh = i;
            cena.nos.push_back(n);
        }
        cena.avisos += "sem nodes: meshes desenhados na origem; ";
    }

    if (doc.contains("cameras") && doc["cameras"].is_array() && !doc["cameras"].empty()) {
        const auto& cam = doc["cameras"][0];
        if (cam.contains("perspective")) {
            const auto& p = cam["perspective"];
            cena.camera.presente = true;
            if (p.contains("yfov") && p["yfov"].is_number()) {
                cena.camera.yfov_deg = rad_to_deg(p["yfov"].get<float>());
            }
            if (p.contains("aspectRatio") && p["aspectRatio"].is_number()) {
                cena.camera.aspecto = p["aspectRatio"].get<float>();
            }
            cena.camera.znear = p.value("znear", 0.0f);
            cena.camera.zfar = p.value("zfar", 0.0f);
        }
    }

    if (doc.contains("extensions") && doc["extensions"].contains("KHR_lights_punctual")) {
        const auto& ext = doc["extensions"]["KHR_lights_punctual"];
        if (ext.contains("lights") && ext["lights"].is_array() && !ext["lights"].empty()) {
            const auto& luz = ext["lights"][0];
            const std::string tipo = luz.value("type", std::string(""));
            if (tipo == "directional") {
                cena.luz.presente = true;
                if (luz.contains("color") && luz["color"].is_array() &&
                    luz["color"].size() >= 3) {
                    cena.luz.cor = Color{luz["color"][0].get<float>(),
                                         luz["color"][1].get<float>(),
                                         luz["color"][2].get<float>(), 1.0f};
                }
                cena.luz.intensidade = luz.value("intensity", 1.0f);
                if (luz.contains("direction") && luz["direction"].is_array() &&
                    luz["direction"].size() >= 3) {
                    const Vec3 d(luz["direction"][0].get<float>(),
                                 luz["direction"][1].get<float>(),
                                 luz["direction"][2].get<float>());
                    if (glm::length(d) > 1e-6f) cena.luz.direcao = glm::normalize(d);
                } else {
                    cena.avisos += "luz sem 'direction': usei a direcao padrao; ";
                }
            } else {
                cena.avisos += "luz do tipo '" + tipo + "' ignorada (so directional); ";
            }
        }
    }

    if (!cena.camera.presente) cena.avisos += "arquivo sem camera: mantida a do editor; ";
    if (!cena.luz.presente) cena.avisos += "arquivo sem luz direcional: mantida a padrao";
    while (!cena.avisos.empty() && cena.avisos.back() == ' ') cena.avisos.pop_back();

    ENG_INFO("gltf", "%s: %zu meshes, %d primitivas, %zu vertices, %zu nos, camera %s, luz %s%s",
             path.c_str(), cena.meshes.size(), cena.primitivas_total, cena.vertices_total(),
             cena.nos.size(), cena.camera.presente ? "sim" : "nao",
             cena.luz.presente ? "sim" : "nao",
             cena.avisos.empty() ? "" : (", " + cena.avisos).c_str());
    cena.ok = true;
    return cena;
}

GltfResult load_gltf_mesh(const std::string& path) {
    GltfResult r;
    const GltfCena cena = load_gltf(path);
    r.erro = cena.erro;
    r.avisos = cena.avisos;
    r.primitivas_ignoradas = cena.primitivas_ignoradas;
    if (!cena.ok) return r;
    if (cena.meshes.empty() || cena.meshes[0].primitivas.empty()) {
        r.erro = "cena sem primitivas desenhaveis";
        return r;
    }
    r.nome = cena.meshes[0].nome;
    r.mesh = cena.meshes[0].primitivas[0].mesh;
    r.ok = true;
    return r;
}

}  // namespace eng
