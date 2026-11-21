#pragma once
// Câmera 3D em perspectiva, separada da Camera2D (que continua intocada).
// Puro glm: dá para testar sem contexto GL.
//
// Convenção: y para cima, olhando para -z, órbita em volta de um alvo (yaw/pitch em graus).
#include "core/math.h"

namespace eng {

class Camera3D {
public:
    void set_perspective(float fov_deg = 60.0f, float aspect = 16.0f / 9.0f,
                         float znear = 0.1f, float zfar = 200.0f) {
        fov_deg_ = fov_deg > 1.0f ? fov_deg : 60.0f;
        aspect_ = aspect > 0.01f ? aspect : 1.0f;
        znear_ = znear > 0.0f ? znear : 0.1f;
        zfar_ = zfar > znear_ ? zfar : znear_ + 200.0f;
    }

    // Orbita em volta de `target`: distance > 0, yaw gira no plano xz, pitch sobe/desce.
    void orbit(Vec3 target, float distance, float yaw_deg, float pitch_deg) {
        target_ = target;
        distance_ = distance > 0.01f ? distance : 0.01f;
        yaw_ = yaw_deg;
        const float p = pitch_deg > 89.0f ? 89.0f : (pitch_deg < -89.0f ? -89.0f : pitch_deg);
        pitch_ = p;
    }

    Vec3 target() const { return target_; }
    float distance() const { return distance_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float fov_deg() const { return fov_deg_; }
    float aspect() const { return aspect_; }
    float znear() const { return znear_; }
    float zfar() const { return zfar_; }

    Vec3 eye() const {
        const float ry = deg_to_rad(yaw_);
        const float rp = deg_to_rad(pitch_);
        const float cp = std::cos(rp);
        return target_ + Vec3(distance_ * cp * std::sin(ry), distance_ * std::sin(rp),
                              distance_ * cp * std::cos(ry));
    }

    Mat4 view() const { return glm::lookAt(eye(), target_, Vec3(0.0f, 1.0f, 0.0f)); }
    Mat4 proj() const { return glm::perspective(deg_to_rad(fov_deg_), aspect_, znear_, zfar_); }
    Mat4 view_proj() const { return proj() * view(); }

private:
    Vec3 target_{0.0f, 0.0f, 0.0f};
    float distance_ = 6.0f;
    float yaw_ = 35.0f;
    float pitch_ = 25.0f;
    float fov_deg_ = 60.0f;
    float aspect_ = 16.0f / 9.0f;
    float znear_ = 0.1f;
    float zfar_ = 200.0f;
};

}  // namespace eng
