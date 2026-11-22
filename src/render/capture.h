#pragma once
// Captura do alvo corrente (FBO ou janela) para PNG, com as linhas na ordem do PNG.
#include <cstdint>
#include <string>
#include <vector>

#include "render/IRenderer.h"

namespace eng {

// Lê w x h do framebuffer atual (origem embaixo, como o GL), inverte as linhas e grava.
bool capturar_png(IRenderer& r, int w, int h, const std::string& caminho);

// Lê o framebuffer atual e devolve RGBA de cima para baixo (linha 0 = topo).
bool ler_rgba(IRenderer& r, int w, int h, std::vector<std::uint8_t>& topo);

}  // namespace eng
