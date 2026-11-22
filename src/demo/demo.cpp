#include "demo/demo.h"

#include <cmath>

namespace eng {
namespace {
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

void DemoWorld::reset(int n_itens) {
    jogador_ = Vec3(0.0f, altura_chao, 0.0f);
    coletados_ = 0;
    ticks_ = 0;
    ultimo_bot_ = jogador_;
    parado_ = 0;
    desvio_ticks_ = 0;
    lado_ = 1.0f;

    // Obstáculos: caixas fixas (nada de aleatório: mesma cena em toda execução).
    caixas_ = {
        {Vec3(3.0f, 0.75f, 3.0f), Vec3(1.2f, 0.75f, 1.2f), Color{0.80f, 0.42f, 0.16f, 1.0f}},
        {Vec3(-3.5f, 0.75f, 2.0f), Vec3(1.0f, 0.75f, 1.6f), Color{0.20f, 0.40f, 0.85f, 1.0f}},
        {Vec3(0.0f, 0.75f, -4.0f), Vec3(2.5f, 0.75f, 0.8f), Color{0.30f, 0.70f, 0.28f, 1.0f}},
        {Vec3(-4.5f, 0.75f, -3.5f), Vec3(0.9f, 0.75f, 0.9f), Color{0.85f, 0.25f, 0.22f, 1.0f}},
        {Vec3(5.0f, 0.75f, -2.0f), Vec3(0.8f, 0.75f, 2.2f), Color{0.55f, 0.22f, 0.75f, 1.0f}},
    };

    // Itens de coleta: posições fixas, de propósito fora das caixas.
    const Vec3 posicoes[8] = {
        Vec3(-6.0f, 0.55f, 5.0f), Vec3(6.0f, 0.55f, 5.5f), Vec3(0.5f, 0.55f, 6.5f),
        Vec3(-6.8f, 0.55f, -1.0f), Vec3(2.5f, 0.55f, -6.5f), Vec3(6.5f, 0.55f, -6.5f),
        Vec3(-1.5f, 0.55f, 1.5f), Vec3(4.5f, 0.55f, 0.0f),
    };
    itens_.clear();
    for (int i = 0; i < n_itens && i < 8; ++i) {
        DemoItem it;
        it.pos = posicoes[i];
        itens_.push_back(it);
    }
}

void DemoWorld::resolver_colisoes() {
    // Empurra o jogador para fora de cada caixa pelo eixo de menor penetração.
    for (const DemoCaixa& c : caixas_) {
        const float dx = jogador_.x - c.centro.x;
        const float dz = jogador_.z - c.centro.z;
        const float px = c.meio.x + jogador_raio - std::fabs(dx);
        const float pz = c.meio.z + jogador_raio - std::fabs(dz);
        if (px <= 0.0f || pz <= 0.0f) continue;  // não encosta
        if (px < pz) {
            jogador_.x += (dx >= 0.0f ? px : -px);
        } else {
            jogador_.z += (dz >= 0.0f ? pz : -pz);
        }
    }
    // Limite do nível.
    const float lim = area - jogador_raio;
    jogador_.x = clampf(jogador_.x, -lim, lim);
    jogador_.z = clampf(jogador_.z, -lim, lim);
}

void DemoWorld::tick(float dt, float ex, float ez) {
    if (dt <= 0.0f || terminou()) return;
    ++ticks_;

    ex = clampf(ex, -1.0f, 1.0f);
    ez = clampf(ez, -1.0f, 1.0f);
    // Normaliza na diagonal para não andar mais rápido.
    float len = std::sqrt(ex * ex + ez * ez);
    if (len > 1.0f) {
        ex /= len;
        ez /= len;
    }
    jogador_.x += ex * jogador_vel * dt;
    jogador_.z += ez * jogador_vel * dt;
    resolver_colisoes();

    // Coleta: encostou, soma e o item sai da cena.
    for (DemoItem& it : itens_) {
        if (it.coletado) continue;
        const float dx = jogador_.x - it.pos.x;
        const float dz = jogador_.z - it.pos.z;
        if (dx * dx + dz * dz <= (jogador_raio + item_raio) * (jogador_raio + item_raio)) {
            it.coletado = true;
            ++coletados_;
        }
    }
}

void DemoWorld::auto_eixos(float& ex, float& ez) {
    ex = 0.0f;
    ez = 0.0f;
    if (terminou()) return;
    const DemoItem* alvo = nullptr;
    float melhor = 1e9f;
    for (const DemoItem& it : itens_) {
        if (it.coletado) continue;
        const float dx = it.pos.x - jogador_.x;
        const float dz = it.pos.z - jogador_.z;
        const float d = dx * dx + dz * dz;
        if (d < melhor) {
            melhor = d;
            alvo = &it;
        }
    }
    if (!alvo) return;

    // Detecção de travamento: andou menos de 1 cm no último tick.
    const float ax = jogador_.x - ultimo_bot_.x;
    const float az = jogador_.z - ultimo_bot_.z;
    ultimo_bot_ = jogador_;
    if (ax * ax + az * az < 0.0001f) {
        ++parado_;
    } else {
        parado_ = 0;
    }
    if (parado_ > 8) {
        desvio_ticks_ = 24;   // contorna por 0,4 s
        lado_ = -lado_;       // alterna o lado a cada travamento
        parado_ = 0;
    }

    const float dx = alvo->pos.x - jogador_.x;
    const float dz = alvo->pos.z - jogador_.z;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (d < 1e-4f) return;
    ex = dx / d;
    ez = dz / d;
    if (desvio_ticks_ > 0) {
        --desvio_ticks_;
        // anda de lado (perpendicular à direção do alvo) para escapar do obstáculo
        const float px = ez * lado_;
        const float pz = -ex * lado_;
        ex = (ex * 0.25f) + px;
        ez = (ez * 0.25f) + pz;
        const float len = std::sqrt(ex * ex + ez * ez);
        if (len > 1e-4f) {
            ex /= len;
            ez /= len;
        }
    }
}

}  // namespace eng
