#pragma once
// Grava PNG de verdade (assinatura, IHDR, IDAT, IEND) sem biblioteca nova.
//
// O deflate vai em blocos "stored" (sem compressão) dentro de um stream zlib válido:
// qualquer visualizador abre, o arquivo é maior que um PNG comprimido. Foi assim porque
// esta máquina tem o runtime do zlib (libz.so.1) mas não os headers de desenvolvimento.
#include <cstdint>
#include <string>

namespace eng {

// `rgba` é a imagem de cima para baixo (linha 0 = topo), 4 bytes por pixel.
bool write_png(const std::string& caminho, int largura, int altura, const std::uint8_t* rgba);

}  // namespace eng
