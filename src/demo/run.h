#pragma once
// Modo demo 3D (M6): monta a cena com o que a engine já tem (chão, caixas, modelo glTF
// texturizado por instância), roda o jogador com colisão e coleta.
#include <string>

#include "demo/demo.h"

namespace eng {

struct DemoOptions {
    bool windowed = false;
    long long ticks = 3000;      // headless: teto de ticks
    bool to_end = false;         // roda até coletar tudo (teto interno)
    int width = 1280;
    int height = 720;
    bool finish = false;         // glFinish por frame (mede GPU de verdade)
    std::string screenshot;      // caminho do PNG (vazio = não captura)
    int shot = 0;                // 0 = último frame, 1 = intro, 2 = meio (3/6), 3 = fim
    std::string seq_prefixo;     // grava N PNG seguidos (prefixo-0001.png ...)
    std::string gif;             // grava GIF animado direto do render
    int gif_fps = 15;            // quadros por segundo do GIF
    int frames = 0;
    float exposicao = 0.80f;              // quantos quadros gravar (0 = até o fim)
};

int run_demo(const DemoOptions& opts);

}  // namespace eng
