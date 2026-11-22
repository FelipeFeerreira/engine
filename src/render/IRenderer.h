#pragma once
// A costura do ADR-001: o jogo fala com IRenderer, nunca com OpenGL.
//
// Contrato mínimo do M2 (metade 1):
//   init -> (por frame: begin_frame, set_camera, clear, draw_sprite x N, end_frame) -> shutdown
// Quem chama não sabe se por trás tem GL 4.6 ou um contador (backend nulo do headless).
//
// Textura 0 é o atlas padrão do backend; o jogo não cria textura ainda (entra na
// metade 2, junto com o carregamento de imagem).
#include <cstdint>

#include "render/camera2d.h"
#include "render/camera3d.h"
#include "render/mesh.h"
#include "render/render_types.h"

namespace eng {

class IRenderer {
public:
    virtual ~IRenderer() = default;

    virtual bool init(int width, int height) = 0;
    virtual void shutdown() = 0;

    virtual void begin_frame() = 0;
    virtual void set_camera(const Camera2D& cam) = 0;
    virtual void clear(Color c) = 0;
    virtual void draw_sprite(const Sprite& s) = 0;
    // Monta o batch, envia e desenha. Depois daqui stats() vale para este frame.
    virtual void end_frame() = 0;

    virtual const DrawStats& stats() const = 0;
    virtual const char* name() const = 0;

    // Liga/desliga o batch. Desligado = 1 chamada de desenho por sprite: é o A/B que
    // mede o ganho do batch com a mesma geometria e a mesma cena.
    virtual void set_batch_enabled(bool on) { (void)on; }

    // --- passada 3D (M4) -------------------------------------------------------
    // Sobe um mesh (posição + normal intercaladas, 24 bytes por vértice) e devolve o id.
    // 0 = falhou. draw_mesh conta como 1 chamada de desenho.
    virtual std::uint32_t create_mesh(const MeshData& mesh) {
        (void)mesh;
        return 0;
    }
    // Atualiza os vértices de um mesh já criado (mesma contagem e mesmo layout).
    // É o que a animação por skin usa: deforma na CPU e sobe os vértices.
    virtual bool update_mesh(std::uint32_t mesh_id, const MeshData& mesh) {
        (void)mesh_id; (void)mesh;
        return false;
    }
    // Começa a passada 3D: liga o teste de profundidade e limpa o depth do alvo.
    virtual bool begin_3d(const Camera3D& cam) {
        (void)cam;
        return false;
    }
    virtual void draw_mesh(std::uint32_t mesh_id, const Mat4& model, const Color& cor) {
        (void)mesh_id; (void)model; (void)cor;
    }
    virtual void end_3d() {}

    // Material + instâncias: cor por objeto (sem textura) e alpha < 1 = transparente.
    // Material PBR: fatores + imagens RGBA já decodificadas (a engine sobe as texturas).
    struct MaterialDesc {
        Color base{1.0f, 1.0f, 1.0f, 1.0f};
        float metallic = 0.0f;
        float roughness = 0.6f;
        Color emissivo{0.0f, 0.0f, 0.0f, 1.0f};
        float normal_scale = 1.0f;
        float uv_escala = 1.0f;   // tiling da textura base/relevo (1 = sem repetir)
        std::vector<std::uint8_t> base_rgba;
        int base_w = 0, base_h = 0;
        std::vector<std::uint8_t> mr_rgba;
        int mr_w = 0, mr_h = 0;
        std::vector<std::uint8_t> normal_rgba;
        int normal_w = 0, normal_h = 0;
        std::vector<std::uint8_t> emissivo_rgba;
        int emissivo_w = 0, emissivo_h = 0;
    };
    // 0 = sem material (usa cor/textura simples). create_material cria as texturas.
    virtual std::uint32_t create_material(const MaterialDesc& desc) {
        (void)desc;
        return 0;
    }

    struct MeshInstance {
        Mat4 model{1.0f};
        Color cor{};
        float alpha = 1.0f;
        TextureId textura = kTextureDefault;  // 0 = sem textura (só a cor do material)
        std::uint32_t material = 0;           // 0 = caminho simples; != 0 = PBR
    };
    // N instâncias do MESMO mesh em 1 chamada de desenho. Se alguma tiver alpha < 1,
    // elas entram na lista transparente (ordenada de trás para frente no end_3d).
    virtual void draw_mesh_instanced(std::uint32_t mesh, const MeshInstance* dados, std::size_t n) {
        (void)mesh; (void)dados; (void)n;
    }
    // Luz principal: direção em que ela viaja e cor (o que o glTF diz, se disser).
    virtual void set_light(const Vec3& direcao, const Color& cor) {
        (void)direcao; (void)cor;
    }
    // Intensidade da segunda luz direcional (0 = desligada). Padrão do renderer: 0,35.
    virtual void set_second_light(float intensidade) { (void)intensidade; }
    // Apresentação: aplica exposição + tone mapping (ACES/Narkowicz) + gama sRGB e escreve
    // no alvo de saída (RGBA8). O FBO de trabalho continua linear/HDR (RGBA16F).
    // Depois disso, captura e blit usam a imagem apresentada.
    virtual bool apresentar(float exposicao) {
        (void)exposicao;
        return false;
    }
    // Ambiente difuso (o "branco" que lava a cena): 0..1.
    virtual void set_ambiente(float valor) { (void)valor; }
    // Taps do PCF da sombra: 1 = uma amostra (borda dura), 9 = 3x3 (borda suave).
    virtual void set_pcf(int taps) { (void)taps; }
    // Raio do PCF em texels do shadow map (1 = 3x3, 2 = 5x5, 3 = 7x7...).
    virtual void set_pcf_raio(int texels) { (void)texels; }
    // Meia-largura do ortho da luz em unidades de mundo (padrão 8). Apertar aumenta o
    // texel do shadow map na cena e dá penumbra visível ao raio do PCF.
    virtual void set_luz_ortho(float meia_largura) { (void)meia_largura; }
    // Céu em degradê vertical, desenhado no alvo SEM geometria (triângulo de tela cheia,
    // sem teste de profundidade). Substitui as faixas de quads que apareciam como lajes.
    virtual void desenhar_ceu(const Color& topo, const Color& base) {
        (void)topo; (void)base;
    }
    // Desenho de UI (HUD) DEPOIS do tone map, no alvo de saída em espaço de exibição:
    // begin_ui troca o destino dos sprites; end_ui submete e volta.
    virtual bool begin_ui() { return false; }
    virtual void end_ui() {}
    virtual void set_tonemap(bool ligado) { (void)ligado; }
    virtual void set_gama(bool ligado) { (void)ligado; }
    // Lê a imagem APRESENTADA (8 bits, pós tone mapping e gama). É o que vai para o PNG.
    virtual bool ler_apresentado(int x, int y, int w, int h, std::uint8_t* rgba) {
        (void)x; (void)y; (void)w; (void)h; (void)rgba;
        return false;
    }
    // Espera a GPU terminar (usado só pela medição de tempo, não pelo jogo).
    virtual void finish() {}
    // Liga/desliga a consulta da sombra na passada de cor (o A/B do teste por pixel).
    virtual void set_shadow_enabled(bool on) { (void)on; }

    // Alvo offscreen de resolução própria (FBO no backend GL). begin_target troca o
    // destino do desenho para uma textura w x h; blit_target copia essa textura para a
    // janela mantendo a proporção (letterbox). Devolve false se o backend não tem alvo.
    virtual bool begin_target(int w, int h) {
        (void)w; (void)h;
        return false;
    }
    virtual void end_target() {}
    virtual bool blit_target(int x, int y, int w, int h) {
        (void)x; (void)y; (void)w; (void)h;
        return false;
    }
    // Retângulo (em pixels da janela) que o último blit_target usou, e a proporção real.
    virtual bool blit_rect(int& x, int& y, int& w, int& h) const {
        (void)x; (void)y; (void)w; (void)h;
        return false;
    }
    virtual float blit_aspect() const { return 0.0f; }
    virtual void target_size(int& w, int& h) const { w = 0; h = 0; }

    // Sobe uma imagem RGBA8 (de load_image ou do atlas procedural) e devolve o id que
    // os sprites usam em `texture`. Backends sem GPU devolvem só um id.
    virtual TextureId create_texture(int w, int h, const std::uint8_t* rgba) {
        (void)w; (void)h; (void)rgba;
        return kTextureDefault;
    }

    // Leitura de pixel do framebuffer (prova de que o sprite chegou na tela).
    // Backend sem framebuffer devolve false.
    virtual bool read_pixel(int x, int y, std::uint8_t rgba[4]) {
        (void)x; (void)y; (void)rgba;
        return false;
    }

    // Região do framebuffer em rgba8 (y na origem de baixo, como o GL). Usado uma vez
    // por medição para provar quantos pixels o desenho realmente cobriu.
    virtual bool read_region(int x, int y, int w, int h, std::uint8_t* rgba) {
        (void)x; (void)y; (void)w; (void)h; (void)rgba;
        return false;
    }

    // Primitivas que o **driver** diz que recebeu no último frame (ARB_pipeline_statistics_query).
    // 0 = backend não sabe responder. Serve de segunda opinião contra o meu contador.
    virtual std::uint32_t driver_primitives() const { return 0; }
};

IRenderer* create_null_renderer();
IRenderer* create_gl_renderer();  // nullptr se o binário foi compilado sem GL

}  // namespace eng
