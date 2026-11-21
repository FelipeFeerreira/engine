#pragma once
// Pong-like: o jogo do P1 feito 100% com a engine (IRenderer + Camera2D + AABB).
// Lógica pura: não conhece renderer, janela nem teclado — recebe dt e um eixo -1..1.
// É isso que deixa colisão, pontuação e fim de partida testáveis sem GPU.
#include <vector>

#include "core/math.h"
#include "game/collision.h"
#include "render/render_types.h"

namespace eng {

enum class PongPhase { Title, Playing, Over };

class PongWorld {
public:
    // Campo em unidades de mundo (câmera 1280x720, zoom 1).
    float half_w = 600.0f;
    float half_h = 340.0f;
    float paddle_hw = 9.0f;
    float paddle_hh = 52.0f;
    float paddle_x = 560.0f;
    float ball_hw = 9.0f;
    float ball_hh = 9.0f;
    float paddle_speed = 560.0f;
    float ai_speed = 260.0f;  // mais lento que o jogador: dá para ganhar, e o rali acaba
    float ball_speed = 430.0f;
    float ball_speed_max = 980.0f;
    float ball_ramp = 1.09f;   // +9% por rebatida: rali curto o bastante para a partida acabar
    float serve_delay = 0.7f;
    int target_score = 5;

    PongWorld();

    void reset_match();                     // volta ao estado inicial (título)
    void start_play();                      // o jogo começa: 0x0 e saque
    void tick(float dt, float player_axis);  // player_axis: -1 sobe, +1 desce (y para baixo aqui)

    PongPhase phase() const { return phase_; }
    int score_player() const { return score_player_; }
    int score_ai() const { return score_ai_; }
    int winner() const { return winner_; }  // +1 jogador, -1 IA, 0 sem vencedor
    long long ticks() const { return ticks_; }
    int bounces() const { return bounces_; }

    Vec2 ball_pos() const { return ball_pos_; }
    Vec2 ball_vel() const { return ball_vel_; }
    float player_y() const { return player_y_; }
    float ai_y() const { return ai_y_; }
    float serve_timer() const { return serve_timer_; }

    Aabb player_box() const;
    Aabb ai_box() const;
    Aabb ball_box() const;

    // Atraso de reação da IA, em ticks: ela persegue onde a bola estava, não onde está.
    // É o que dá chance ao jogador (e o que faz uma partida terminar sem sorteio).
    int ai_lag_ticks = 24;
    float ai_deadzone = 6.0f;

    // Bot determinístico (o "jogador" do modo headless): segue a bola com zona morta.
    float auto_axis() const { return auto_axis(4.0f); }
    float auto_axis(float deadzone) const;

private:
    void serve(int direction);
    void award(int who);  // +1 jogador, -1 IA
    void bounce_off(float paddle_y, int direction);
    void clamp_paddles();

    PongPhase phase_ = PongPhase::Title;
    int score_player_ = 0;
    int score_ai_ = 0;
    int winner_ = 0;
    int refers_ = 0;  // quantos saques já houve (define o ângulo, sem dado aleatório)
    long long ticks_ = 0;
    int bounces_ = 0;
    Vec2 ball_pos_{0.0f, 0.0f};
    Vec2 ball_vel_{0.0f, 0.0f};
    float player_y_ = 0.0f;
    float ai_y_ = 0.0f;
    float serve_timer_ = 0.0f;
    static constexpr int kHist = 64;
    float hist_[kHist] = {};
    int hist_i_ = 0;
};

}  // namespace eng
