#include "render/modelo.h"

#include <cmath>

#include "core/log.h"

namespace eng {
namespace {

// Amostra um canal no tempo t: LINEAR (lerp/slerp) ou STEP (valor anterior).
Vec4 amostrar(const GltfCanal& c, float t) {
    if (c.tempos.empty() || c.valores.empty()) return Vec4(0.0f);
    if (t <= c.tempos.front()) return c.valores.front();
    if (t >= c.tempos.back()) return c.valores.back();
    std::size_t i = 0;
    while (i + 1 < c.tempos.size() && c.tempos[i + 1] <= t) ++i;
    const std::size_t j = i + 1 < c.tempos.size() ? i + 1 : i;
    if (c.interpolacao == GltfInterp::Step || j == i) return c.valores[i];
    const float t0 = c.tempos[i];
    const float t1 = c.tempos[j];
    const float u = t1 > t0 ? (t - t0) / (t1 - t0) : 0.0f;
    if (c.caminho == GltfCaminho::Rotacao) {
        const Vec4& a = c.valores[i];
        const Vec4& b = c.valores[j];
        Quat qa(a.w, a.x, a.y, a.z);
        Quat qb(b.w, b.x, b.y, b.z);
        Quat qm = glm::normalize(glm::slerp(qa, qb, u));
        return Vec4(qm.x, qm.y, qm.z, qm.w);
    }
    const Vec4 a = c.valores[i];
    const Vec4 b = c.valores[j];
    return a + (b - a) * u;
}

}  // namespace

bool ModeloAnimado::carregar(const std::string& caminho) {
    const GltfCena cena = load_gltf(caminho);
    if (!cena.ok) {
        erro_ = cena.erro;
        ok_ = false;
        return false;
    }
    nos_ = cena.nos_base;
    skins_ = cena.skins;
    animacoes_ = cena.animacoes;
    raizes_ = cena.raizes;
    locais_.assign(nos_.size(), Mat4(1.0f));
    mundo_.assign(nos_.size(), Mat4(1.0f));

    // TRS de repouso como ponto de partida.
    for (std::size_t i = 0; i < nos_.size(); ++i) {
        const GltfNoBase& n = nos_[i];
        locais_[i] = n.tem_matriz ? n.matriz
                                  : glm::translate(Mat4(1.0f), n.translacao) *
                                        glm::mat4_cast(n.rotacao) * glm::scale(Mat4(1.0f), n.escala);
    }
    recompor();

    nome_animacao_ = animacoes_.empty() ? std::string() : animacoes_[0].nome;
    if (!animacoes_.empty()) {
        ENG_INFO("modelo", "%s: %zu nos, %zu skins, %zu animacao(oes); tocando '%s' (%.2f s)",
                 caminho.c_str(), nos_.size(), skins_.size(), animacoes_.size(),
                 nome_animacao_.c_str(), duracao());
    } else {
        ENG_INFO("modelo", "%s: %zu nos, %zu skins, sem animacao", caminho.c_str(), nos_.size(),
                 skins_.size());
    }
    ok_ = true;
    return true;
}

float ModeloAnimado::duracao() const {
    return animacoes_.empty() ? 0.0f : animacoes_[0].duracao;
}

void ModeloAnimado::recompor() {
    // Percurso em profundidade a partir das raízes, compondo mundo = pai * local.
    std::vector<int> pilha;
    for (const int r : raizes_) {
        if (r >= 0 && r < static_cast<int>(nos_.size())) pilha.push_back(r);
    }
    for (std::size_t i = 0; i < nos_.size(); ++i) {
        if (nos_[i].pai < 0 && (raizes_.empty() || nos_[i].pai < -1)) {
            // nó solto: também entra (garante que todo nó tenha matriz)
        }
    }
    std::vector<bool> feito(nos_.size(), false);
    while (!pilha.empty()) {
        const int i = pilha.back();
        pilha.pop_back();
        if (i < 0 || i >= static_cast<int>(nos_.size()) || feito[static_cast<std::size_t>(i)]) {
            continue;
        }
        feito[static_cast<std::size_t>(i)] = true;
        const int pai = nos_[static_cast<std::size_t>(i)].pai;
        mundo_[static_cast<std::size_t>(i)] =
            (pai >= 0 ? mundo_[static_cast<std::size_t>(pai)] : Mat4(1.0f)) *
            locais_[static_cast<std::size_t>(i)];
        for (const int f : nos_[static_cast<std::size_t>(i)].filhos) {
            if (f >= 0 && f < static_cast<int>(nos_.size()) &&
                !feito[static_cast<std::size_t>(f)]) {
                pilha.push_back(f);
            }
        }
    }
    // Nós que não estavam em nenhuma raiz listada: compõe com o que tiver.
    for (std::size_t i = 0; i < nos_.size(); ++i) {
        if (feito[i]) continue;
        const int pai = nos_[i].pai;
        mundo_[i] = (pai >= 0 && pai < static_cast<int>(nos_.size())
                         ? mundo_[static_cast<std::size_t>(pai)]
                         : Mat4(1.0f)) *
                    locais_[i];
    }
}

void ModeloAnimado::avaliar(float t) {
    if (!ok_ || nos_.empty()) return;
    const float dur = duracao();
    float tempo = t;
    if (dur > 1e-6f) {
        tempo = std::fmod(t, dur);
        if (tempo < 0.0f) tempo += dur;
    }
    // Volta ao repouso e aplica os canais da primeira animação.
    for (std::size_t i = 0; i < nos_.size(); ++i) {
        const GltfNoBase& n = nos_[i];
        locais_[i] = glm::translate(Mat4(1.0f), n.translacao) * glm::mat4_cast(n.rotacao) *
                     glm::scale(Mat4(1.0f), n.escala);
    }
    if (!animacoes_.empty()) {
        for (const GltfCanal& c : animacoes_[0].canais) {
            if (c.no < 0 || c.no >= static_cast<int>(nos_.size())) continue;
            const Vec4 v = amostrar(c, tempo);
            GltfNoBase& n = nos_[static_cast<std::size_t>(c.no)];
            if (c.caminho == GltfCaminho::Translacao) {
                n.translacao = Vec3(v.x, v.y, v.z);
            } else if (c.caminho == GltfCaminho::Rotacao) {
                n.rotacao = Quat(v.w, v.x, v.y, v.z);
            } else {
                n.escala = Vec3(v.x, v.y, v.z);
            }
            locais_[static_cast<std::size_t>(c.no)] =
                glm::translate(Mat4(1.0f), n.translacao) * glm::mat4_cast(n.rotacao) *
                glm::scale(Mat4(1.0f), n.escala);
        }
    }
    recompor();
}

MeshData ModeloAnimado::deformar(const GltfPrimitiva& primitiva, int skin,
                                 int no_da_malha) const {
    MeshData out = primitiva.mesh;
    if (skin < 0 || skin >= static_cast<int>(skins_.size()) || !primitiva.tem_skin()) return out;
    const GltfSkin& sk = skins_[static_cast<std::size_t>(skin)];
    const std::size_t n = out.vertex_count();

    // matriz de cada junta: mundo(junta) * inversa da pose de repouso
    std::vector<Mat4> juntas(sk.juntas.size(), Mat4(1.0f));
    for (std::size_t j = 0; j < sk.juntas.size(); ++j) {
        const int no = sk.juntas[j];
        const Mat4 m = mundo(no) * sk.inversa_repouso[j];
        juntas[j] = m;
    }
    if (no_da_malha >= 0) {
        // o glTF define a deformação no espaço do nó da malha
        const Mat4 inv = glm::inverse(mundo(no_da_malha));
        for (Mat4& m : juntas) m = m * inv;
    }

    for (std::size_t i = 0; i < n; ++i) {
        const Vec3 p(out.vertices[i * 6 + 0], out.vertices[i * 6 + 1], out.vertices[i * 6 + 2]);
        const Vec3 nor(out.vertices[i * 6 + 3], out.vertices[i * 6 + 4],
                       out.vertices[i * 6 + 5]);
        Vec3 soma(0.0f);
        Vec3 soma_n(0.0f);
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const float w = primitiva.pesos[i * 4 + static_cast<std::size_t>(k)];
            if (w <= 0.0f) continue;
            const int j = primitiva.joints[i * 4 + static_cast<std::size_t>(k)];
            if (j < 0 || j >= static_cast<int>(juntas.size())) continue;
            const Mat4& m = juntas[static_cast<std::size_t>(j)];
            soma += Vec3(m * Vec4(p, 1.0f)) * w;
            soma_n += Vec3(m * Vec4(nor, 0.0f)) * w;
            total += w;
        }
        if (total > 1e-6f) {
            soma /= total;  // pesos normalizados na hora
            const float len = glm::length(soma_n);
            soma_n = len > 1e-6f ? soma_n / len : nor;
        } else {
            soma = p;
            soma_n = nor;
        }
        out.vertices[i * 6 + 0] = soma.x;
        out.vertices[i * 6 + 1] = soma.y;
        out.vertices[i * 6 + 2] = soma.z;
        out.vertices[i * 6 + 3] = soma_n.x;
        out.vertices[i * 6 + 4] = soma_n.y;
        out.vertices[i * 6 + 5] = soma_n.z;
    }
    return out;
}

std::vector<ModeloAnimado::NoDesenho> ModeloAnimado::nos_com_mesh() const {
    std::vector<NoDesenho> out;
    for (std::size_t i = 0; i < nos_.size(); ++i) {
        if (nos_[i].mesh >= 0) {
            out.push_back(NoDesenho{static_cast<int>(i), nos_[i].mesh, nos_[i].skin});
        }
    }
    return out;
}

}  // namespace eng
