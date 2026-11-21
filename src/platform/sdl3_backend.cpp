// Backend SDL3. Só entra no build quando os headers existirem (ENGINE_HAVE_SDL3).
// Contra esta máquina: nao ha /usr/include/SDL3, entao este arquivo nao compila hoje.
#include "platform/platform.h"

#if defined(ENGINE_HAVE_SDL3)

#include <SDL3/SDL.h>
#include <GL/gl.h>

#include "core/log.h"

namespace eng {
namespace {
class Sdl3Platform final : public IPlatform {
public:
    bool init(const char* title, int width, int height) override {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            ENG_ERROR("platform", "SDL_Init falhou: %s", SDL_GetError());
            return false;
        }
        // ADR-001 pede GL 4.6 core: perfil pedido de proposito, com queda para o padrao do driver.
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        // Sem RESIZABLE até existir glViewport + camera.set_viewport no evento de resize:
        // redimensionar hoje distorce a cena (achado do Revisor).
        window_ = SDL_CreateWindow(title, width, height, SDL_WINDOW_OPENGL);
        if (!window_) {
            ENG_ERROR("platform", "SDL_CreateWindow falhou: %s", SDL_GetError());
            return false;
        }
        gl_ = SDL_GL_CreateContext(window_);
        if (!gl_) {
            ENG_WARN("platform", "contexto 4.6 core falhou (%s); tento o perfil padrao",
                     SDL_GetError());
            SDL_GL_ResetAttributes();
            SDL_DestroyWindow(window_);
            window_ = SDL_CreateWindow(title, width, height, SDL_WINDOW_OPENGL);
            gl_ = window_ ? SDL_GL_CreateContext(window_) : nullptr;
        }
        if (!gl_) {
            ENG_ERROR("platform", "contexto GL falhou: %s", SDL_GetError());
            return false;
        }
        SDL_GL_SetSwapInterval(1);
        const auto* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const auto* rend = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        ENG_INFO("platform", "janela %dx%d aberta | GL %s | %s", width, height,
                 ver ? ver : "?", rend ? rend : "?");
        return true;
    }

    void pump(InputState& in) override {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        in.held[static_cast<int>(Action::Jump)] = keys[SDL_SCANCODE_SPACE];
        in.held[static_cast<int>(Action::MoveLeft)] = keys[SDL_SCANCODE_A];
        in.held[static_cast<int>(Action::MoveRight)] = keys[SDL_SCANCODE_D];
        in.held[static_cast<int>(Action::MoveUp)] = keys[SDL_SCANCODE_W];
        in.held[static_cast<int>(Action::MoveDown)] = keys[SDL_SCANCODE_S];
        in.held[static_cast<int>(Action::ToggleDebug)] = keys[SDL_SCANCODE_F1];
        in.just_pressed[static_cast<int>(Action::ToggleDebug)] =
            keys[SDL_SCANCODE_F1] && !prev_debug_;

        // Sem isto o fim de partida NUNCA reiniciava: run.cpp passou a exigir
        // just_pressed[Jump] e o backend de janela só escrevia held[Jump] (achado do Revisor).
        in.just_pressed[static_cast<int>(Action::Jump)] = keys[SDL_SCANCODE_SPACE] && !prev_space_;

        prev_debug_ = keys[SDL_SCANCODE_F1];
        prev_space_ = keys[SDL_SCANCODE_SPACE];
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) in.quit = true;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) in.quit = true;
        }
    }

    void set_vsync(bool on) override {
        if (gl_) {
            SDL_GL_SetSwapInterval(on ? 1 : 0);
            ENG_INFO("platform", "vsync %s", on ? "ligado" : "desligado");
        }
    }

    void present() override {
        // O clear agora é do renderer (ele é quem desenha o frame); aqui só troca o buffer.
        SDL_GL_SwapWindow(window_);
    }

    void shutdown() override {
        if (gl_) SDL_GL_DestroyContext(gl_);
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
        gl_ = nullptr;
        window_ = nullptr;
    }

    const char* name() const override { return "sdl3"; }

private:
    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_ = nullptr;
    bool prev_debug_ = false;
    bool prev_space_ = false;
    int frames_ = 0;  // reservado: contador de frame da janela (a sonda de pixel vive no main)
};
}  // namespace

IPlatform* create_sdl3_platform() { return new Sdl3Platform(); }

}  // namespace eng

#else

namespace eng {
IPlatform* create_sdl3_platform() { return nullptr; }  // build sem SDL3
}  // namespace eng

#endif
