#include "render/png.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "core/log.h"

namespace eng {
namespace {

std::uint32_t crc32_tabela[256];
bool tabela_pronta = false;

void preparar_crc() {
    if (tabela_pronta) return;
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc32_tabela[i] = c;
    }
    tabela_pronta = true;
}

std::uint32_t crc32(const std::uint8_t* dados, std::size_t n) {
    preparar_crc();
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) c = crc32_tabela[(c ^ dados[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

void chunk(std::vector<std::uint8_t>& out, const char tipo[4],
           const std::vector<std::uint8_t>& dados) {
    be32(out, static_cast<std::uint32_t>(dados.size()));
    const std::size_t inicio = out.size();
    out.insert(out.end(), tipo, tipo + 4);
    out.insert(out.end(), dados.begin(), dados.end());
    const std::uint32_t c = crc32(out.data() + inicio, 4 + dados.size());
    be32(out, c);
}

// Adler-32 do stream zlib.
std::uint32_t adler32(const std::vector<std::uint8_t>& dados) {
    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t v : dados) {
        a = (a + v) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

}  // namespace

bool write_png(const std::string& caminho, int largura, int altura, const std::uint8_t* rgba) {
    if (!rgba || largura <= 0 || altura <= 0) return false;

    // Dados crus do PNG: cada linha começa com o byte de filtro (0 = nenhum).
    std::vector<std::uint8_t> cru;
    cru.reserve(static_cast<std::size_t>(altura) * (1 + static_cast<std::size_t>(largura) * 4));
    for (int y = 0; y < altura; ++y) {
        cru.push_back(0);
        const std::uint8_t* linha = rgba + static_cast<std::size_t>(y) * largura * 4;
        cru.insert(cru.end(), linha, linha + static_cast<std::size_t>(largura) * 4);
    }

    // zlib com blocos stored: cabeçalho 0x78 0x01, blocos de até 65535 bytes, adler32.
    std::vector<std::uint8_t> z;
    z.push_back(0x78);
    z.push_back(0x01);
    std::size_t pos = 0;
    while (pos < cru.size()) {
        const std::size_t n = std::min<std::size_t>(65535, cru.size() - pos);
        const bool ultimo = (pos + n) >= cru.size();
        z.push_back(ultimo ? 1 : 0);  // BFINAL, BTYPE=00 (stored)
        z.push_back(static_cast<std::uint8_t>(n & 0xFF));
        z.push_back(static_cast<std::uint8_t>((n >> 8) & 0xFF));
        const std::uint16_t inv = static_cast<std::uint16_t>(~n & 0xFFFF);
        z.push_back(static_cast<std::uint8_t>(inv & 0xFF));
        z.push_back(static_cast<std::uint8_t>((inv >> 8) & 0xFF));
        z.insert(z.end(), cru.begin() + static_cast<long>(pos),
                 cru.begin() + static_cast<long>(pos + n));
        pos += n;
    }
    const std::uint32_t adler = adler32(cru);
    z.push_back(static_cast<std::uint8_t>((adler >> 24) & 0xFF));
    z.push_back(static_cast<std::uint8_t>((adler >> 16) & 0xFF));
    z.push_back(static_cast<std::uint8_t>((adler >> 8) & 0xFF));
    z.push_back(static_cast<std::uint8_t>(adler & 0xFF));

    std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<std::uint8_t> ihdr;
    be32(ihdr, static_cast<std::uint32_t>(largura));
    be32(ihdr, static_cast<std::uint32_t>(altura));
    ihdr.push_back(8);  // bits por canal
    ihdr.push_back(6);  // RGBA
    ihdr.push_back(0);  // deflate
    ihdr.push_back(0);  // filtro adaptativo
    ihdr.push_back(0);  // sem entrelaçamento
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", {});

    std::FILE* f = std::fopen(caminho.c_str(), "wb");
    if (!f) {
        ENG_ERROR("png", "nao consegui criar %s", caminho.c_str());
        return false;
    }
    const std::size_t escritos = std::fwrite(png.data(), 1, png.size(), f);
    std::fclose(f);
    if (escritos != png.size()) {
        ENG_ERROR("png", "escrevi %zu de %zu bytes em %s", escritos, png.size(), caminho.c_str());
        return false;
    }
    ENG_INFO("png", "%s: %dx%d, %zu bytes", caminho.c_str(), largura, altura, png.size());
    return true;
}

}  // namespace eng
