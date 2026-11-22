#pragma once
// Escritor de GIF89a animado, sem biblioteca: cabeçalho + tabela global de cores +
// Graphic Control Extension por quadro + Image Descriptor + LZW próprio.
//
// Paleta: quantização fixa 3-3-2 (8 níveis de R, 8 de G, 4 de B = 256 cores), sem
// dithering. É o que cabe na tabela global de 256 entradas e documenta o erro: cada canal
// perde precisão nos bits baixos (R e G ficam com 8 níveis, B com 4).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace eng {

// Quantiza RGB para o índice 3-3-2. Puro, testável sem GL.
std::uint8_t quantizar_332(std::uint8_t r, std::uint8_t g, std::uint8_t b);

// Cor da entrada `i` da tabela global (para conferir o mapeamento).
void cor_da_entrada_332(int i, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b);

class GifWriter {
public:
    // `fps` define o atraso de cada quadro (1/100 s por unidade do GIF).
    bool abrir(const std::string& caminho, int largura, int altura, int fps);
    // Quadro RGBA de cima para baixo (linha 0 = topo), w*h*4 bytes.
    bool quadro(const std::uint8_t* rgba);
    bool fechar();
    bool aberto() const { return f_ != nullptr; }
    int quadros() const { return quadros_; }
    long bytes() const { return bytes_; }

private:
    void escrever(const void* dados, std::size_t n);
    void escrever_byte(std::uint8_t b) { escrever(&b, 1); }

    std::FILE* f_ = nullptr;
    int w_ = 0;
    int h_ = 0;
    int atraso_ = 7;  // 1/100 s
    int quadros_ = 0;
    long bytes_ = 0;
    std::vector<std::uint8_t> indices_;  // w*h, reaproveitado entre quadros
};

}  // namespace eng
