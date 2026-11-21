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
        window_ = SDL_CreateWindow(title, width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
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
            window_ = SDL_CreateWindow(title, width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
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

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) in.quit = true;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) in.quit = true;
        }
    }

    void present() override {
        glClearColor(0.08f, 0.09f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        // Prova de pixel sem depender de screenshot do compositor (Wayland nao entrega).
        if (++frames_ == 10) {
            unsigned char px[4] = {0, 0, 0, 0};
            glReadPixels(10, 10, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
            ENG_INFO("platform", "pixel do framebuffer em (10,10): %u,%u,%u,%u", px[0], px[1],
                     px[2], px[3]);
        }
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
    int frames_ = 0;
};
}  // namespace

IPlatform* create_sdl3_platform() { return new Sdl3Platform(); }

}  // namespace eng

#else

namespace eng {
IPlatform* create_sdl3_platform() { return nullptr; }  // build sem SDL3
}  // namespace eng

#endif
