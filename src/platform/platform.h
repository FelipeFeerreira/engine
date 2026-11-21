#pragma once
// Camada de plataforma atrás de interface: janela/input hoje vem do headless (roda sem
// SDL e sem tela) e amanhã do SDL3, sem o loop saber a diferença.
#include <cstdint>

namespace eng {

enum class Action : int {
    Jump = 0, MoveLeft, MoveRight, MoveUp, MoveDown, ToggleDebug, Count
};
constexpr int kActionCount = static_cast<int>(Action::Count);

struct InputState {
    bool quit = false;
    bool held[kActionCount] = {};
    bool just_pressed[kActionCount] = {};  // true em exatamente 1 tick
};

class IPlatform {
public:
    virtual ~IPlatform() = default;
    virtual bool init(const char* title, int width, int height) = 0;
    virtual void pump(InputState& in) = 0;
    virtual void present() = 0;
    virtual void shutdown() = 0;
    virtual const char* name() const = 0;
    // Só a janela tem vsync; headless ignora. Serve para medir frame sem o teto de 16,6 ms.
    virtual void set_vsync(bool on) { (void)on; }
};

IPlatform* create_headless_platform(int frames_until_quit);
IPlatform* create_sdl3_platform();  // nullptr se o binário foi compilado sem SDL3

}  // namespace eng
