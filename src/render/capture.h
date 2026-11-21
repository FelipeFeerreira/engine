#pragma once
// Captura do alvo corrente (FBO ou janela) para PNG, com as linhas na ordem do PNG.
#include <string>

#include "render/IRenderer.h"

namespace eng {

// Lê w x h do framebuffer atual (origem embaixo, como o GL), inverte as linhas e grava.
bool capturar_png(IRenderer& r, int w, int h, const std::string& caminho);

}  // namespace eng
