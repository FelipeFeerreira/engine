#include "render/gif.h"

#include <cstring>
#include <unordered_map>

#include "core/log.h"

namespace eng {
namespace {

// LZW do GIF: códigos de largura variável a partir de min+1 bits, empacotados em sub-blocos
// de até 255 bytes. Dicionário por (prefixo, caractere) -> código.
class Lzw {
public:
    explicit Lzw(int min_code_size) : min_(min_code_size) {
        clear_ = 1 << min_;
        fim_ = clear_ + 1;
        reiniciar();
    }

    // Comprime os índices e devolve os sub-blocos prontos (com o byte de tamanho e o
    // terminador 0x00).
    std::vector<std::uint8_t> comprimir(const std::uint8_t* dados, std::size_t n) {
        saida_.clear();
        bits_ = 0;
        nbits_ = 0;
        bloco_.clear();
        reiniciar();
        emitir(clear_);

        int prefixo = -1;
        for (std::size_t i = 0; i < n; ++i) {
            const int c = dados[i];
            if (prefixo < 0) {
                prefixo = c;
                continue;
            }
            const std::uint32_t chave = (static_cast<std::uint32_t>(prefixo) << 8) |
                                        static_cast<std::uint32_t>(c);
            const auto it = dicionario_.find(chave);
            if (it != dicionario_.end()) {
                prefixo = it->second;
                continue;
            }
            emitir(prefixo);
            dicionario_[chave] = proximo_++;
            if (proximo_ > (1 << largura_) && largura_ < 12) {
                ++largura_;
            }
            if (proximo_ >= 4096) {
                emitir(clear_);
                reiniciar();
            }
            prefixo = c;
        }
        if (prefixo >= 0) emitir(prefixo);
        emitir(fim_);
        // completa o último byte
        if (nbits_ > 0) {
            bloco_.push_back(static_cast<std::uint8_t>(bits_ & 0xFF));
            bits_ = 0;
            nbits_ = 0;
        }
        descarregar_bloco();
        saida_.push_back(0x00);  // terminador dos sub-blocos
        return saida_;
    }

private:
    void reiniciar() {
        dicionario_.clear();
        proximo_ = fim_ + 1;
        largura_ = min_ + 1;
    }

    void emitir(int codigo) {
        bits_ |= static_cast<std::uint32_t>(codigo) << nbits_;
        nbits_ += largura_;
        while (nbits_ >= 8) {
            bloco_.push_back(static_cast<std::uint8_t>(bits_ & 0xFF));
            bits_ >>= 8;
            nbits_ -= 8;
            if (bloco_.size() == 255) descarregar_bloco();
        }
    }

    void descarregar_bloco() {
        if (bloco_.empty()) return;
        saida_.push_back(static_cast<std::uint8_t>(bloco_.size()));
        saida_.insert(saida_.end(), bloco_.begin(), bloco_.end());
        bloco_.clear();
    }

    int min_;
    int clear_;
    int fim_;
    int proximo_ = 0;
    int largura_ = 0;
    std::unordered_map<std::uint32_t, int> dicionario_;
    std::vector<std::uint8_t> saida_;
    std::vector<std::uint8_t> bloco_;
    std::uint32_t bits_ = 0;
    int nbits_ = 0;
};

}  // namespace

std::uint8_t quantizar_332(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return static_cast<std::uint8_t>(((r >> 5) << 5) | ((g >> 5) << 2) | (b >> 6));
}

void cor_da_entrada_332(int i, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    const int ri = (i >> 5) & 7;
    const int gi = (i >> 2) & 7;
    const int bi = i & 3;
    r = static_cast<std::uint8_t>(ri * 255 / 7);
    g = static_cast<std::uint8_t>(gi * 255 / 7);
    b = static_cast<std::uint8_t>(bi * 255 / 3);
}

void GifWriter::escrever(const void* dados, std::size_t n) {
    if (!f_) return;
    std::fwrite(dados, 1, n, f_);
    bytes_ += static_cast<long>(n);
}

bool GifWriter::abrir(const std::string& caminho, int largura, int altura, int fps) {
    if (largura <= 0 || altura <= 0 || fps <= 0) return false;
    f_ = std::fopen(caminho.c_str(), "wb");
    if (!f_) {
        ENG_ERROR("gif", "nao consegui criar %s", caminho.c_str());
        return false;
    }
    w_ = largura;
    h_ = altura;
    // GIF guarda o atraso em centésimos de segundo.
    atraso_ = 100 / fps;
    if (atraso_ < 2) atraso_ = 2;
    quadros_ = 0;
    bytes_ = 0;

    const char assinatura[6] = {'G', 'I', 'F', '8', '9', 'a'};
    escrever(assinatura, 6);
    const std::uint8_t tela[7] = {static_cast<std::uint8_t>(w_ & 0xFF),
                                  static_cast<std::uint8_t>((w_ >> 8) & 0xFF),
                                  static_cast<std::uint8_t>(h_ & 0xFF),
                                  static_cast<std::uint8_t>((h_ >> 8) & 0xFF),
                                  0xF7,  // tabela global de 256 cores, 8 bits por cor
                                  0x00,  // cor de fundo
                                  0x00}; // sem aspecto
    escrever(tela, 7);
    // Global Color Table: 256 entradas de 3 bytes (a paleta 3-3-2).
    for (int i = 0; i < 256; ++i) {
        std::uint8_t r = 0, g = 0, b = 0;
        cor_da_entrada_332(i, r, g, b);
        const std::uint8_t rgb[3] = {r, g, b};
        escrever(rgb, 3);
    }
    ENG_INFO("gif", "%s: %dx%d, %d fps (atraso %d/100 s)", caminho.c_str(), w_, h_, fps,
             atraso_);
    return true;
}

bool GifWriter::quadro(const std::uint8_t* rgba) {
    if (!f_ || !rgba) return false;
    indices_.resize(static_cast<std::size_t>(w_) * h_);
    for (int i = 0; i < w_ * h_; ++i) {
        indices_[static_cast<std::size_t>(i)] =
            quantizar_332(rgba[i * 4 + 0], rgba[i * 4 + 1], rgba[i * 4 + 2]);
    }

    // Graphic Control Extension: dispose = 1 (não descartar), sem transparência.
    const std::uint8_t gce[8] = {0x21, 0xF9, 0x04, 0x04,
                                 static_cast<std::uint8_t>(atraso_ & 0xFF),
                                 static_cast<std::uint8_t>((atraso_ >> 8) & 0xFF), 0x00, 0x00};
    escrever(gce, 8);

    // Image Descriptor: quadro inteiro, sem tabela local, sem entrelaçamento.
    const std::uint8_t desc[10] = {0x2C, 0, 0, 0, 0,
                                   static_cast<std::uint8_t>(w_ & 0xFF),
                                   static_cast<std::uint8_t>((w_ >> 8) & 0xFF),
                                   static_cast<std::uint8_t>(h_ & 0xFF),
                                   static_cast<std::uint8_t>((h_ >> 8) & 0xFF), 0x00};
    escrever(desc, 10);

    escrever_byte(8);  // min code size = 8 bits (256 cores)
    Lzw lzw(8);
    const std::vector<std::uint8_t> dados = lzw.comprimir(indices_.data(), indices_.size());
    escrever(dados.data(), dados.size());

    ++quadros_;
    return true;
}

bool GifWriter::fechar() {
    if (!f_) return false;
    escrever_byte(0x3B);  // trailer
    std::fclose(f_);
    f_ = nullptr;
    ENG_INFO("gif", "fechado: %d quadros, %ld bytes", quadros_, bytes_);
    return true;
}

}  // namespace eng
