#pragma once
// Modo demo 3D (M6): monta a cena com o que a engine já tem (chão, caixas, modelo glTF
// texturizado por instância), roda o jogador com colisão e coleta.
#include "demo/demo.h"

namespace eng {

struct DemoOptions {
    bool windowed = false;
    long long ticks = 3000;      // headless: teto de ticks
    bool to_end = false;         // roda até coletar tudo (teto interno)
    int width = 1280;
    int height = 720;
    bool finish = false;         // glFinish por frame (mede GPU de verdade)
};

int run_demo(const DemoOptions& opts);

}  // namespace eng
