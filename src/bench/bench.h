#pragma once
// Medição de desempenho da passada 3D (1080p, glFinish, CSV). Só roda com janela GL.
namespace eng {
int run_bench(int objetos, int frames, int largura, int altura, bool instanciado, bool sombra);
}  // namespace eng
