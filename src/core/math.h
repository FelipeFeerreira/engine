#pragma once
// Álgebra do projeto: glm vendorizado em third_party/glm (header-only, sem instalar nada).
// Aqui ficam só os apelidos e constantes que a engine usa, para trocar de lib depois ser barato.
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace eng {
using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat4 = glm::mat4;
using Quat = glm::quat;

constexpr float kPi = 3.14159265358979323846f;
inline float deg_to_rad(float d) { return d * (kPi / 180.0f); }
inline float rad_to_deg(float r) { return r * (180.0f / kPi); }
}  // namespace eng
