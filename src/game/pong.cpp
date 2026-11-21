#include "game/pong.h"

#include <cmath>

namespace eng {
namespace {
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

PongWorld::PongWorld() { reset_match(); }

void PongWorld::reset_match() {
    phase_ = PongPhase::Title;
    score_player_ = 0;
    score_ai_ = 0;
    winner_ = 0;
    refers_ = 0;
    ticks_ = 0;
    bounces_ = 0;
    ball_pos_ = Vec2(0.0f, 0.0f);
    ball_vel_ = Vec2(0.0f, 0.0f);
    player_y_ = 0.0f;
    ai_y_ = 0.0f;
    serve_timer_ = 0.0f;
    for (int i = 0; i < kHist; ++i) hist_[i] = 0.0f;
    hist_i_ = 0;
}

void PongWorld::start_play() {
    score_player_ = 0;
    score_ai_ = 0;
    winner_ = 0;
    refers_ = 0;
    bounces_ = 0;
    phase_ = PongPhase::Playing;
    serve(1);
}

Aabb PongWorld::player_box() const { return Aabb{-paddle_x, player_y_, paddle_hw, paddle_hh}; }
Aabb PongWorld::ai_box() const { return Aabb{paddle_x, ai_y_, paddle_hw, paddle_hh}; }
Aabb PongWorld::ball_box() const { return Aabb{ball_pos_.x, ball_pos_.y, ball_hw, ball_hh}; }

void PongWorld::serve(int direction) {
    ball_pos_ = Vec2(0.0f, 0.0f);
    // Ângulo do saque sai do contador (determinístico): 3 padrões que se repetem.
    const float fator_y[3] = {0.35f, -0.45f, 0.60f};
    const float fy = fator_y[refers_ % 3];
    ++refers_;
    Vec2 dir(static_cast<float>(direction), fy);
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (len > 0.0f) dir /= len;
    ball_vel_ = Vec2(dir.x * ball_speed, dir.y * ball_speed);
    serve_timer_ = serve_delay;
}

void PongWorld::award(int who) {
    if (who > 0) {
        ++score_player_;
        winner_ = score_player_ >= target_score ? 1 : 0;
    } else {
        ++score_ai_;
        winner_ = score_ai_ >= target_score ? -1 : 0;
    }
    if (winner_ != 0) {
        phase_ = PongPhase::Over;
        ball_vel_ = Vec2(0.0f, 0.0f);
        return;
    }
    serve(-who);  // saca quem levou o ponto, bola indo para o lado de quem tomou
}

void PongWorld::bounce_off(float paddle_y, int direction) {
    // Sai da caixa do paddle que rebateu (não deixa colar e recontar colisão no frame
    // seguinte). `direction` é o sentido novo da bola: o paddle está do lado oposto.
    ball_pos_.x = -static_cast<float>(direction) * (paddle_x + paddle_hw + ball_hw + 0.5f);
    const float vel = std::sqrt(ball_vel_.x * ball_vel_.x + ball_vel_.y * ball_vel_.y);
    float nova = vel * ball_ramp;
    if (nova > ball_speed_max) nova = ball_speed_max;
    if (nova < ball_speed) nova = ball_speed;
    // Onde bateu no paddle manda no ângulo: é o "controle" do jogador. O empurrão
    // alternado garante que a bola nunca fique quase horizontal (senão o rali não acaba
    // nunca: paddle parado na altura certa devolve tudo).
    float vy = (ball_pos_.y - paddle_y) * 4.0f;
    vy += (bounces_ % 2 == 0 ? 1.0f : -1.0f) * nova * 0.20f;
    vy = clampf(vy, -nova * 0.85f, nova * 0.85f);
    const float vx = std::sqrt(nova * nova - vy * vy);
    ball_vel_ = Vec2(static_cast<float>(direction) * vx, vy);
    ++bounces_;
}

void PongWorld::clamp_paddles() {
    const float lim = half_h - paddle_hh;
    player_y_ = clampf(player_y_, -lim, lim);
    ai_y_ = clampf(ai_y_, -lim, lim);
}

void PongWorld::tick(float dt, float player_axis) {
    if (dt <= 0.0f) return;
    ++ticks_;
    if (phase_ == PongPhase::Title) {
        // Qualquer comando começa a partida; o relógio não corre no título.
        if (player_axis != 0.0f) start_play();
        return;
    }
    if (phase_ == PongPhase::Over) return;

    player_y_ += clampf(player_axis, -1.0f, 1.0f) * paddle_speed * dt;

    // Histórico do y da bola: a IA olha para trás `ai_lag_ticks`, não para o presente.
    hist_[hist_i_] = ball_pos_.y;
    hist_i_ = (hist_i_ + 1) % kHist;
    int lag = ai_lag_ticks < 0 ? 0 : (ai_lag_ticks >= kHist ? kHist - 1 : ai_lag_ticks);
    const float bola_atrasada = hist_[(hist_i_ + kHist - lag) % kHist];

    // IA: persegue (atrasada) só quando a bola vem na direção dela, com velocidade menor.
    const float alvo = ball_vel_.x > 0.0f ? bola_atrasada : 0.0f;
    const float erro = alvo - ai_y_;
    if (std::fabs(erro) > ai_deadzone) {
        const float passo = ai_speed * dt;
        ai_y_ += clampf(erro, -passo, passo);
    }
    clamp_paddles();

    if (serve_timer_ > 0.0f) {
        serve_timer_ -= dt;
        return;
    }

    ball_pos_ += ball_vel_ * dt;

    // Teto e chão do campo.
    if (ball_pos_.y + ball_hh > half_h) {
        ball_pos_.y = half_h - ball_hh;
        ball_vel_.y = -std::fabs(ball_vel_.y);
    } else if (ball_pos_.y - ball_hh < -half_h) {
        ball_pos_.y = -half_h + ball_hh;
        ball_vel_.y = std::fabs(ball_vel_.y);
    }

    // Paddles: só conta quando a bola vem na direção dele.
    if (ball_vel_.x < 0.0f && overlaps(ball_box(), player_box())) {
        bounce_off(player_y_, 1);
    } else if (ball_vel_.x > 0.0f && overlaps(ball_box(), ai_box())) {
        bounce_off(ai_y_, -1);
    }

    // Ponto: bola passou da parede lateral por fora.
    if (ball_pos_.x - ball_hw > half_w + 40.0f) {
        award(1);
    } else if (ball_pos_.x + ball_hw < -half_w - 40.0f) {
        award(-1);
    }
}

float PongWorld::auto_axis(float deadzone) const {
    if (serve_timer_ > 0.0f) return 0.0f;
    const float d = ball_pos_.y - player_y_;
    if (d > deadzone) return 1.0f;
    if (d < -deadzone) return -1.0f;
    return 0.0f;
}

}  // namespace eng
