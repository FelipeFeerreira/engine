#pragma once
// Câmera 2D ortográfica. Puro glm, sem GL: é o que o teste pode cobrir sem GPU.
// Mundo com y para cima; tela com y para baixo (a convenção de mouse do SDL).
#include "core/math.h"
#include "render/render_types.h"

namespace eng {

class Camera2D {
public:
    Camera2D() = default;
    Camera2D(float viewport_w, float viewport_h) : viewport_w_(viewport_w), viewport_h_(viewport_h) {}

    void set_viewport(float w, float h) {
        viewport_w_ = w > 1.0f ? w : 1.0f;
        viewport_h_ = h > 1.0f ? h : 1.0f;
    }
    void set_position(Vec2 p) { position_ = p; }
    void set_zoom(float z) { zoom_ = z > 0.0001f ? z : 0.0001f; }

    Vec2 position() const { return position_; }
    float zoom() const { return zoom_; }
    float viewport_w() const { return viewport_w_; }
    float viewport_h() const { return viewport_h_; }

    // Largura/altura visíveis em unidades de mundo.
    float world_width() const { return viewport_w_ / zoom_; }
    float world_height() const { return viewport_h_ / zoom_; }

    // Matriz que leva mundo -> clip space. Zoom 1 = 1 unidade de mundo por pixel.
    Mat4 view_proj() const {
        const float hw = world_width() * 0.5f;
        const float hh = world_height() * 0.5f;
        const Mat4 proj = glm::ortho(-hw, hw, -hh, hh, -1.0f, 1.0f);
        const Mat4 view = glm::translate(Mat4(1.0f), Vec3(-position_.x, -position_.y, 0.0f));
        return proj * view;
    }

    // Tela (pixels, y para baixo) -> mundo.
    Vec2 screen_to_world(Vec2 px) const {
        const float wx = (px.x - viewport_w_ * 0.5f) / zoom_ + position_.x;
        const float wy = (viewport_h_ * 0.5f - px.y) / zoom_ + position_.y;
        return Vec2(wx, wy);
    }

    // Mundo -> tela (pixels, y para baixo).
    Vec2 world_to_screen(Vec2 w) const {
        const float sx = (w.x - position_.x) * zoom_ + viewport_w_ * 0.5f;
        const float sy = viewport_h_ * 0.5f - (w.y - position_.y) * zoom_;
        return Vec2(sx, sy);
    }

private:
    Vec2 position_{0.0f, 0.0f};
    float zoom_ = 1.0f;
    float viewport_w_ = 1280.0f;
    float viewport_h_ = 720.0f;
};

}  // namespace eng
