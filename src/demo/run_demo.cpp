#include "demo/run.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <vector>

#include "core/log.h"
#include "core/profiler.h"
#include "render/IRenderer.h"
#include "render/camera3d.h"
#include "render/capture.h"
#include "render/gif.h"
#include "render/png.h"
#include "render/font.h"
#include "render/gltf.h"
#include "render/modelo.h"
#include "render/image.h"
#include "render/mesh.h"

namespace eng {
namespace {

constexpr int kPlayerMesh = 0;  // ids vêm do renderer; guardamos em variáveis locais

}  // namespace

int run_demo(const DemoOptions& opts) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        ENG_ERROR("demo", "SDL_Init falhou: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    const int win_w = opts.windowed ? opts.width : 64;
    const int win_h = opts.windowed ? opts.height : 64;
    const Uint32 flags = SDL_WINDOW_OPENGL | (opts.windowed ? SDL_WINDOW_RESIZABLE
                                                           : SDL_WINDOW_HIDDEN);
    SDL_Window* janela = SDL_CreateWindow("demo 3D — colete os cubos", win_w, win_h, flags);
    if (!janela) {
        ENG_ERROR("demo", "SDL_CreateWindow falhou: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(janela);
    if (!ctx) {
        ENG_ERROR("demo", "sem contexto GL: %s", SDL_GetError());
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(opts.windowed ? 1 : 0);

    IRenderer* r = create_gl_renderer();
    if (!r || !r->init(opts.width, opts.height)) {
        ENG_ERROR("demo", "backend GL nao iniciou");
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    r->set_ambiente(0.03f);  // ambiente quase zero: era o branco que lavava a cor
    // ---- cena: chão, caixas de obstáculo, jogador e itens de coleta ----
    DemoWorld mundo;
    mundo.reset(6);

    const std::uint32_t mesh_chao = r->create_mesh(make_plane_mesh(1.0f, 0.0f));
    const std::uint32_t mesh_caixa = r->create_mesh(make_cube_mesh(0.5f));
    if (mesh_chao == 0 || mesh_caixa == 0) {
        ENG_ERROR("demo", "nao consegui criar os meshes base");
        r->shutdown();
        delete r;
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    // Item de coleta = o modelo glTF texturizado que já existe no repo.
    std::uint32_t mesh_item = 0;
    TextureId tex_item = kTextureDefault;
    {
        const GltfCena cena = load_gltf("assets/models/texturizado.gltf");
        if (cena.ok && !cena.meshes.empty() && !cena.meshes[0].primitivas.empty()) {
            const GltfPrimitiva& p = cena.meshes[0].primitivas[0];
            mesh_item = r->create_mesh(p.mesh);
            if (!p.imagem.empty()) {
                Image img;
                if (decode_image(p.imagem.data(), p.imagem.size(), img)) {
                    tex_item = r->create_texture(img.width, img.height, img.rgba.data());
                }
            }
        }
        if (mesh_item == 0) {
            ENG_WARN("demo", "glTF do item nao carregou (%s); usando cubo gerado",
                     cena.erro.c_str());
            mesh_item = mesh_caixa;
        }
    }

    // Fonte embutida: atlas 48x48 gerado em memória e subido uma vez.
    const Fonte fonte = make_fonte();
    const TextureId tex_fonte =
        r->create_texture(fonte.atlas.width, fonte.atlas.height, fonte.atlas.rgba.data());
    ENG_INFO("demo", "fonte 5x7: atlas %dx%d, %zu glifos, textura %u", fonte.atlas.width,
             fonte.atlas.height, fonte.chars.size(), tex_fonte);

    enum class Estado { Intro, Jogando, Fim };
    Estado estado = (opts.windowed || opts.shot == 1) ? Estado::Intro : Estado::Jogando;

    // Gravação: GIF animado ou sequência de PNG, direto do render (sem gravador de tela).
    GifWriter gif;
    const bool gravando = !opts.gif.empty() || !opts.seq_prefixo.empty();
    if (!opts.gif.empty()) {
        if (!gif.abrir(opts.gif, opts.width, opts.height, opts.gif_fps)) {
            ENG_ERROR("demo", "nao consegui abrir o GIF %s", opts.gif.c_str());
        }
    }
    int gravados = 0;
    std::vector<std::uint8_t> pixels;
    double tempo_jogo = 0.0;

    // Personagem com skin e animação (M5/2): modelo glTF de 2 juntas, deformado na CPU.
    ModeloAnimado boneco;
    std::uint32_t mesh_boneco = 0;
    int no_malha_boneco = -1;
    int skin_boneco = -1;
    GltfPrimitiva prim_boneco;
    if (boneco.carregar("assets/models/boneco-skin.gltf")) {
        const GltfCena cena_boneco = load_gltf("assets/models/boneco-skin.gltf");
        if (cena_boneco.ok && !cena_boneco.meshes.empty() &&
            !cena_boneco.meshes[0].primitivas.empty()) {
            prim_boneco = cena_boneco.meshes[0].primitivas[0];
            mesh_boneco = r->create_mesh(prim_boneco.mesh);
            for (const auto& nd : boneco.nos_com_mesh()) {
                no_malha_boneco = nd.no;
                skin_boneco = nd.skin;
                break;
            }
        }
        ENG_INFO("demo", "personagem: %zu nos, %d skin, animacao '%s' (%.2f s)", boneco.nos(),
                 boneco.skins(), boneco.nome_animacao().c_str(), boneco.duracao());
    } else {
        ENG_WARN("demo", "boneco-skin.gltf nao carregou: %s", boneco.erro().c_str());
    }

    Camera3D cam;
    const float aspecto = static_cast<float>(opts.width) / static_cast<float>(opts.height);
    cam.set_perspective(55.0f, aspecto, 0.1f, 200.0f);
    Vec3 alvo_camera(0.0f, 0.0f, 0.0f);  // suavizado: a câmera persegue sem tremer

    double ms_hud = 0.0;
    long long n_hud = 0;
    std::FILE* csv = std::fopen("logs/frame.csv", "w");
    Profiler profiler(csv);
    ENG_INFO("demo", "cena: %zu caixas, %d itens | %dx%d | %s | glFinish %s", mundo.caixas().size(),
             mundo.total(), opts.width, opts.height, opts.windowed ? "janela" : "offscreen",
             opts.finish ? "sim" : "nao");

    const float dt = 1.0f / 60.0f;
    const float EXPOSICAO = opts.exposicao;
    const long long teto = opts.to_end ? 60LL * 300 : opts.ticks;
    int frames = 0;
    long long ticks = 0;
    int frames_fim_contador_ = 0;
    bool rodando = true;
    while (rodando) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) rodando = false;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) rodando = false;
        }

        // Comando: teclado na janela, bot no headless (determinístico).
        float ex = 0.0f, ez = 0.0f;
        if (opts.windowed) {
            const bool* k = SDL_GetKeyboardState(nullptr);
            if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] || k[SDL_SCANCODE_SPACE]) {
                if (estado == Estado::Intro) {
                    estado = Estado::Jogando;
                } else if (estado == Estado::Fim) {
                    // Reinício de verdade: mundo reconstruído e tempo zerado.
                    mundo.reset(6);
                    tempo_jogo = 0.0;
                    alvo_camera = Vec3(0.0f, 0.0f, 0.0f);
                    estado = Estado::Jogando;
                    ENG_INFO("demo", "reinicio: mundo reconstruido");
                }
            }
            ex = ((k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) ? 1.0f : 0.0f) -
                 ((k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT]) ? 1.0f : 0.0f);
            ez = ((k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN]) ? 1.0f : 0.0f) -
                 ((k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP]) ? 1.0f : 0.0f);
        } else {
            mundo.auto_eixos(ex, ez);
        }

        const double t0 = now_ms();
        profiler.begin_frame();
        if (estado == Estado::Jogando) {
            mundo.tick(dt, ex, ez);
            tempo_jogo += dt;
            ++ticks;
        }

        // Câmera persegue o jogador com amortecimento (sem tremida).
        const Vec3 p = mundo.jogador();
        const float k = 1.0f - std::exp(-8.0f * dt);
        alvo_camera += Vec3(p.x - alvo_camera.x, 0.0f, p.z - alvo_camera.z) * k;
        cam.orbit(alvo_camera + Vec3(0.0f, 0.0f, 0.0f), 10.0f, 30.0f, 34.0f);

        const double m0 = now_ms();
        r->begin_target(opts.width, opts.height);
        r->begin_frame();
        r->clear(Color{0.07f, 0.09f, 0.13f, 1.0f});
        r->begin_3d(cam);

        // Chão
        IRenderer::MeshInstance chao;
        chao.model = glm::scale(Mat4(1.0f), Vec3(mundo.area));
        chao.cor = Color{0.20f, 0.27f, 0.16f, 1.0f};  // verde do chão
        r->draw_mesh_instanced(mesh_chao, &chao, 1);

        // Céu em degradê: 8 faixas atrás do nível. Dá profundidade e contraste à cena
        // (antes o fundo era a cor de clear, chapada).
        for (int i = 0; i < 8; ++i) {
            const float t = static_cast<float>(i) / 7.0f;
            IRenderer::MeshInstance ceu;
            ceu.model = glm::translate(Mat4(1.0f), Vec3(0.0f, 1.0f + i * 4.5f, -34.0f)) *
                        glm::scale(Mat4(1.0f), Vec3(60.0f, 2.4f, 1.0f));
            ceu.cor = Color{0.30f + 0.10f * (1.0f - t), 0.42f + 0.16f * (1.0f - t),
                            0.58f + 0.22f * (1.0f - t), 1.0f};
            r->draw_mesh_instanced(mesh_caixa, &ceu, 1);
        }

        // Caixas de obstáculo (mesmo mesh, cores diferentes -> instâncias separadas por
        // material: a cor vai na instância, então saem em uma chamada só se eu agrupar).
        for (const DemoCaixa& c : mundo.caixas()) {
            IRenderer::MeshInstance mi;
            mi.model = glm::translate(Mat4(1.0f), c.centro) *
                       glm::scale(Mat4(1.0f), c.meio * 2.0f);
            mi.cor = c.cor;
            r->draw_mesh_instanced(mesh_caixa, &mi, 1);
        }

        // Jogador
        {
            IRenderer::MeshInstance mi;
            mi.model = glm::translate(Mat4(1.0f), p + Vec3(0.0f, 0.45f, 0.0f)) *
                       glm::scale(Mat4(1.0f), Vec3(0.9f));
            mi.cor = Color{0.95f, 0.85f, 0.35f, 1.0f};
            r->draw_mesh_instanced(mesh_caixa, &mi, 1);
        }

        // Personagem animado: deforma no tempo do jogo e sobe os vértices.
        if (mesh_boneco != 0 && boneco.ok()) {
            boneco.avaliar(static_cast<float>(tempo_jogo));
            const MeshData deformado = boneco.deformar(prim_boneco, skin_boneco, no_malha_boneco);
            r->update_mesh(mesh_boneco, deformado);
            IRenderer::MeshInstance mi;
            mi.model = glm::translate(Mat4(1.0f), Vec3(-2.0f, 0.9f, -1.5f)) *
                       glm::rotate(Mat4(1.0f), deg_to_rad(-35.0f), Vec3(0.0f, 1.0f, 0.0f)) *
                       glm::scale(Mat4(1.0f), Vec3(1.4f, 1.4f, 1.4f));
            mi.cor = Color{0.95f, 0.55f, 0.30f, 1.0f};
            r->draw_mesh_instanced(mesh_boneco, &mi, 1);
        }

        // Itens de coleta: todos os que faltam em UMA chamada instanciada.
        std::vector<IRenderer::MeshInstance> itens;
        for (const DemoItem& it : mundo.itens()) {
            if (it.coletado) continue;
            IRenderer::MeshInstance mi;
            mi.model = glm::translate(Mat4(1.0f), it.pos) *
                       glm::scale(Mat4(1.0f), Vec3(1.1f));
            mi.cor = Color{1.0f, 1.0f, 1.0f, 1.0f};
            mi.textura = tex_item;
            itens.push_back(mi);
        }
        if (!itens.empty()) r->draw_mesh_instanced(mesh_item, itens.data(), itens.size());
        r->end_3d();
        const double m3d = now_ms();
        const double fim_3d = m3d;
        (void)fim_3d;
        const double m1 = now_ms();
        ms_hud += m1 - m3d;

        // Captura: no FBO, depois do HUD (o PNG sai com o HUD desenhado).
        bool capturar = false;
        if (!opts.screenshot.empty()) {
            if (opts.shot == 1) {
                capturar = (frames == 3);                       // tela de início
            } else if (opts.shot == 2) {
                capturar = (mundo.coletados() >= 3 && frames > 3);  // jogando com 3/6
            } else if (opts.shot == 3) {
                capturar = (estado == Estado::Fim && frames > 3);
            } else {
                capturar = false;
            }
        }
        // end_frame() é quem submete o lote 2D, então a captura tem de vir depois dele.
        n_hud++;
        profiler.set_render_ms(m1 - m0);
        r->end_frame();
        r->apresentar(EXPOSICAO);  // exposição + ACES + gama sRGB

        // HUD DEPOIS da apresentação: desenhado no alvo de saída, em espaço de exibição
        // (o texto não passa pelo tone map, então branco sai branco).
        if (r->begin_ui()) {
            Camera2D tela(static_cast<float>(opts.width), static_cast<float>(opts.height));
            r->set_camera(tela);
        const float topo = static_cast<float>(opts.height) * 0.5f - 28.0f;
        const float esq = -static_cast<float>(opts.width) * 0.5f + 24.0f;
        const Color branco{1.0f, 1.0f, 1.0f, 1.0f};
        const Color amarelo{1.0f, 0.85f, 0.35f, 1.0f};
        char linha[128];
        if (estado == Estado::Jogando) {
            std::snprintf(linha, sizeof linha, "COLETADOS %d/%d", mundo.coletados(), mundo.total());
            draw_texto(*r, fonte, linha, Vec2(esq, topo), 26.0f, branco, tex_fonte);
            std::snprintf(linha, sizeof linha, "TEMPO %.1f S", tempo_jogo);
            draw_texto(*r, fonte, linha, Vec2(esq, topo - 34.0f), 26.0f, branco, tex_fonte);
            draw_texto(*r, fonte, "WASD MOVER   ESC SAIR", Vec2(esq, topo - 68.0f), 18.0f,
                       Color{0.70f, 0.75f, 0.82f, 1.0f}, tex_fonte);
        } else if (estado == Estado::Intro) {
            const char* titulo = "COLETE OS CUBOS";
            const float larg = fonte.largura(titulo, 44.0f);
            draw_texto(*r, fonte, titulo, Vec2(-larg * 0.5f, 60.0f), 44.0f, amarelo, tex_fonte);
            const char* dica = "PRESSIONE ENTER";
            draw_texto(*r, fonte, dica, Vec2(-fonte.largura(dica, 24.0f) * 0.5f, 0.0f), 24.0f,
                       branco, tex_fonte);
            draw_texto(*r, fonte, "WASD MOVER   ESC SAIR", Vec2(-fonte.largura("WASD MOVER   ESC SAIR", 16.0f) * 0.5f, -60.0f),
                       16.0f, Color{0.70f, 0.75f, 0.82f, 1.0f}, tex_fonte);
        } else {
            std::snprintf(linha, sizeof linha, "COLETOU %d DE %d EM %.1f S", mundo.coletados(),
                          mundo.total(), tempo_jogo);
            draw_texto(*r, fonte, linha,
                       Vec2(-fonte.largura(linha, 30.0f) * 0.5f, 40.0f), 30.0f, amarelo,
                       tex_fonte);
            const char* dica = "ENTER PARA JOGAR DE NOVO";
            draw_texto(*r, fonte, dica,
                       Vec2(-fonte.largura(dica, 20.0f) * 0.5f, -20.0f), 20.0f, branco,
                       tex_fonte);
        }
            r->end_ui();
        }
        // Sequência de PNG / GIF: DEPOIS do end_frame, que é quem submete o lote 2D do HUD.
        if (gravando && ler_rgba(*r, opts.width, opts.height, pixels)) {
            if (gif.aberto()) {
                gif.quadro(pixels.data());
            } else {
                char nome[512];
                std::snprintf(nome, sizeof nome, "%s%04d.png", opts.seq_prefixo.c_str(),
                              gravados + 1);
                write_png(nome, opts.width, opts.height, pixels.data());
            }
            ++gravados;
            if (opts.frames > 0 && gravados >= opts.frames) rodando = false;
        }
        if (capturar) {
            capturar_png(*r, opts.width, opts.height, opts.screenshot);
            ENG_INFO("demo", "captura gravada em %s (%dx%d)", opts.screenshot.c_str(),
                     opts.width, opts.height);
            rodando = false;
        }
        if (opts.finish) r->finish();
        if (opts.windowed) {
            r->blit_target(0, 0, opts.width, opts.height);
            SDL_GL_SwapWindow(janela);
        }
        r->end_target();

        profiler.set_counters(r->stats().draw_calls, mundo.restantes());
        profiler.end_frame();
        ++frames;

        if (estado == Estado::Jogando && mundo.terminou()) {
            if (opts.windowed || opts.shot == 3 || gravando) {
                estado = Estado::Fim;  // mostra o resultado e espera Enter
            } else {
                rodando = false;       // headless: imprime e sai, como antes
            }
        }
        if (gravando && estado == Estado::Fim && gravados > 0 &&
            ++frames_fim_contador_ > 30) {
            rodando = false;  // já mostrou a tela de fim por 1 s: encerra
        }
        if (!opts.windowed && ticks >= teto) rodando = false;
        (void)t0;
    }

    if (gif.aberto()) {
        gif.fechar();
        std::printf("gif: %d quadros, %ld bytes (%s)\n", gif.quadros(), gif.bytes(),
                    opts.gif.c_str());
    }
    if (!opts.seq_prefixo.empty()) {
        std::printf("sequencia: %d PNG em %s*.png\n", gravados, opts.seq_prefixo.c_str());
    }

    const double avg = profiler.avg_frame_ms();
    std::printf(
        "demo: coletei %d de %d | restantes %d | %lld ticks | %d frames | %d chamadas/frame | "
        "mundo %.3f ms | HUD %.3f ms | frame min/avg/max %.3f/%.3f/%.3f ms | %.1f fps (%s, "
        "glFinish %s)\n",
        mundo.coletados(), mundo.total(), mundo.restantes(), ticks, frames,
        r->stats().draw_calls, profiler.frames() ? avg : 0.0,
        n_hud ? ms_hud / static_cast<double>(n_hud) : 0.0, profiler.min_frame_ms(), avg,
        profiler.max_frame_ms(), avg > 0.0 ? 1000.0 / avg : 0.0,
        opts.windowed ? "janela" : "offscreen", opts.finish ? "sim" : "nao");
    ENG_INFO("demo", "fim: %d/%d coletados, %lld ticks, %d frames, %.3f ms/frame",
             mundo.coletados(), mundo.total(), ticks, frames, avg);

    if (csv) std::fclose(csv);
    r->shutdown();
    delete r;
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    return mundo.terminou() ? 0 : 1;
}

}  // namespace eng
