#pragma once
// Modo jogo: junta plataforma + renderer + PongWorld. É o menor loop possível que
// prova o P1 (jogo jogável feito só com a engine).
#include "game/pong.h"

namespace eng {

struct GameOptions {
    bool windowed = false;
    long long ticks = 600;   // headless: quantos ticks rodar
    bool play_to_end = false;  // roda até a partida acabar (teto interno)
    int width = 1280;
    int height = 720;
};

// Devolve 0 se rodou até o fim pedido; 1 se plataforma/renderer falharam ou se
// --to-end não chegou ao fim da partida dentro do teto.
int run_game(const GameOptions& opts);

}  // namespace eng
