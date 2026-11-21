#pragma once
// Demo 3D do M6: nível pequeno, jogador no plano, obstáculos com colisão AABB e itens de
// coleta. Lógica pura (sem GL, sem SDL): recebe dt e os eixos de comando.
#include <vector>

#include "core/math.h"
#include "render/render_types.h"

namespace eng {

struct DemoCaixa {
    Vec3 centro{0.0f, 0.0f, 0.0f};
    Vec3 meio{1.0f, 1.0f, 1.0f};  // meia-extensão
    Color cor{0.6f, 0.6f, 0.65f, 1.0f};
};

struct DemoItem {
    Vec3 pos{0.0f, 0.0f, 0.0f};
    bool coletado = false;
};

class DemoWorld {
public:
    // Área jogável: quadrado de lado 2*area (o jogador não sai daqui).
    float area = 9.0f;
    float jogador_raio = 0.45f;
    float jogador_vel = 6.0f;
    float item_raio = 0.55f;
    float altura_chao = 0.0f;

    DemoWorld() { reset(); }
    void reset(int n_itens = 6);

    // eixos em -1..1 (x = direita, z = frente/trás)
    void tick(float dt, float ex, float ez);

    Vec3 jogador() const { return jogador_; }
    const std::vector<DemoCaixa>& caixas() const { return caixas_; }
    const std::vector<DemoItem>& itens() const { return itens_; }
    int coletados() const { return coletados_; }
    int restantes() const { return static_cast<int>(itens_.size()) - coletados_; }
    int total() const { return static_cast<int>(itens_.size()); }
    bool terminou() const { return coletados_ >= total(); }
    long long ticks() const { return ticks_; }

    // Bot determinístico: vai no item não coletado mais próximo e, se travar numa
    // caixa (pouco deslocamento por vários ticks), contorna de lado.
    void auto_eixos(float& ex, float& ez);

private:
    void resolver_colisoes();

    Vec3 jogador_{0.0f, 0.0f, 0.0f};
    std::vector<DemoCaixa> caixas_;
    std::vector<DemoItem> itens_;
    int coletados_ = 0;
    long long ticks_ = 0;
    Vec3 ultimo_bot_{0.0f, 0.0f, 0.0f};
    int parado_ = 0;
    int desvio_ticks_ = 0;
    float lado_ = 1.0f;
};

}  // namespace eng
