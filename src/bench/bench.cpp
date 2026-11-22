// Medição de desempenho da passada 3D: cena de N objetos em 1920x1080 (alvo do plano),
// renderizada num FBO fora da janela e cronometrada com glFinish (tempo de GPU incluso).
// Escreve logs/frame.csv com as mesmas colunas do resto da engine.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/log.h"
#include "core/profiler.h"
#include "render/IRenderer.h"
#include "render/camera3d.h"
#include "render/gltf.h"
#include "render/mesh.h"

namespace eng {

int run_bench(int objetos, int frames, int largura, int altura, bool instanciado, bool sombra) {
    const bool sem_apresentar = std::getenv("ENGINE_SEM_APRESENTAR") != nullptr;
    const float exposicao = 1.0f;
    if (objetos <= 0) objetos = 200;
    if (frames <= 0) frames = 60;
    if (largura <= 0 || altura <= 0) {
        largura = 1920;
        altura = 1080;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        ENG_ERROR("bench", "SDL_Init falhou: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_Window* janela =
        SDL_CreateWindow("bench", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!janela) {
        ENG_ERROR("bench", "sem janela GL: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(janela);
    if (!ctx) {
        ENG_ERROR("bench", "sem contexto GL: %s", SDL_GetError());
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    IRenderer* r = create_gl_renderer();
    if (!r || !r->init(largura, altura)) {
        ENG_ERROR("bench", "backend GL nao iniciou");
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }
    r->set_shadow_enabled(sombra);
    if (const char* pr = std::getenv("ENGINE_PCF_RAIO")) r->set_pcf_raio(std::atoi(pr));

    // Mesh: tenta o glTF do repo; se faltar, usa o cubo gerado.
    std::uint32_t mesh = 0;
    const GltfResult gltf = load_gltf_mesh("assets/models/cubo.gltf");
    if (gltf.ok) {
        mesh = r->create_mesh(gltf.mesh);
        ENG_INFO("bench", "mesh do glTF: %zu vertices", gltf.mesh.vertex_count());
    } else {
        mesh = r->create_mesh(make_cube_mesh(0.5f));
        ENG_WARN("bench", "glTF indisponivel (%s); usando cubo gerado", gltf.erro.c_str());
    }
    if (mesh == 0) {
        ENG_ERROR("bench", "nao consegui criar o mesh");
        r->shutdown();
        delete r;
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    // Grade de objetos cobrindo a vista (lado ~ sqrt(N)).
    int cols = 1;
    while (cols * cols < objetos) ++cols;
    const float passo = 1.6f;
    const float meio = (cols - 1) * passo * 0.5f;
    std::vector<IRenderer::MeshInstance> inst;
    inst.reserve(static_cast<std::size_t>(objetos));
    for (int i = 0; i < objetos; ++i) {
        const int cx = i % cols;
        const int cy = i / cols;
        IRenderer::MeshInstance mi;
        mi.model = glm::translate(Mat4(1.0f),
                                  Vec3(static_cast<float>(cx) * passo - meio, 0.6f,
                                       static_cast<float>(cy) * passo - meio));
        const float t = cols > 1 ? static_cast<float>(cx) / static_cast<float>(cols - 1) : 0.0f;
        mi.cor = Color{0.45f + 0.5f * t, 0.75f, 1.0f - 0.4f * t, 1.0f};
        mi.alpha = 1.0f;
        inst.push_back(mi);
    }

    Camera3D cam;
    const float lado = cols * passo;
    cam.set_perspective(60.0f, static_cast<float>(largura) / static_cast<float>(altura), 0.1f,
                        400.0f);
    cam.orbit(Vec3(0.0f, 0.0f, 0.0f), lado * 1.15f, 35.0f, 32.0f);

    std::FILE* csv = std::fopen("logs/frame.csv", "w");
    Profiler profiler(csv);
    ENG_INFO("bench", "%d objetos | %dx%d | %d frames | %s | sombra %s", objetos, largura, altura,
             frames, instanciado ? "instanciado" : "1 chamada por objeto",
             sombra ? "ligada" : "desligada");

    long long chamadas = 0;
    for (int f = 0; f < frames; ++f) {
        const double t0 = now_ms();
        profiler.begin_frame();
        if (!r->begin_target(largura, altura)) {
            ENG_ERROR("bench", "alvo %dx%d falhou", largura, altura);
            break;
        }
        r->begin_frame();
        r->clear(Color{0.05f, 0.06f, 0.09f, 1.0f});
        const double m0 = now_ms();
        r->begin_3d(cam);
        if (instanciado) {
            r->draw_mesh_instanced(mesh, inst.data(), inst.size());
        } else {
            for (const auto& mi : inst) r->draw_mesh(mesh, mi.model, mi.cor);
        }
        r->end_3d();
        const double m1 = now_ms();
        profiler.set_render_ms(m1 - m0);
        r->end_frame();
        if (!sem_apresentar) r->apresentar(exposicao);
        r->finish();  // espera a GPU: o tempo medido inclui o desenho de verdade
        r->end_target();
        chamadas = r->stats().draw_calls;
        profiler.set_counters(r->stats().draw_calls, static_cast<int>(inst.size()));
        profiler.end_frame();
        if (f == frames - 1) {
            ENG_INFO("bench", "frame %d: %d chamadas | mundo %.3f ms", f, r->stats().draw_calls,
                     m1 - m0);
        }
        (void)t0;
    }

    const double avg_frame = profiler.avg_frame_ms();
    const double min_frame = profiler.min_frame_ms();
    const double max_frame = profiler.max_frame_ms();
    std::printf(
        "bench: %d objetos %s | %dx%d | %lld chamadas/frame | mundo %.3f ms | frame "
        "min/avg/max = %.3f/%.3f/%.3f ms | %.1f fps\n",
        objetos, instanciado ? "instanciados" : "1 chamada cada", largura, altura, chamadas,
        profiler.frames() ? avg_frame : 0.0, min_frame, avg_frame, max_frame,
        avg_frame > 0.0 ? 1000.0 / avg_frame : 0.0);

    if (csv) std::fclose(csv);
    r->shutdown();
    delete r;
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    return 0;
}

}  // namespace eng
