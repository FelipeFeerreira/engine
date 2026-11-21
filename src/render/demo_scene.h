#pragma once
// Cena de demonstração sem arquivo e sem aleatoriedade do sistema: mesma entrada, mesma
// saída em qualquer máquina (é o que deixa o número do frame.csv comparável).
#include <vector>

#include "render/render_types.h"

namespace eng {

// N sprites de 16x16 unidades distribuídos numa grade sobre a área visível, tile do
// atlas variando e cor levemente diferente por linha. Determinístico.
std::vector<Sprite> make_demo_scene(int n, float view_area_w, float view_area_h);

}  // namespace eng
