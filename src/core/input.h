#pragma once
// Mapa de ações: teclas físicas viram ações, e o jogo nunca pergunta por tecla.
// Sem SDL aqui: recebe o estado de teclas e calcula held/just_pressed (1 tick exato).
#include <array>
#include <cstdint>

#include "platform/platform.h"

namespace eng {

class ActionMap {
public:
    static constexpr int kKeyCount = 512;

    bool bind(Action action, int key);            // false: ação inválida ou tecla já tomada
    int key_for(Action action) const;
    bool load_from_file(const char* path);        // linhas "jump=32", "#" comenta

    void update(const std::array<bool, kKeyCount>& keys_down);

    bool held(Action action) const;
    bool just_pressed(Action action) const;       // true em exatamente 1 tick
    bool just_released(Action action) const;

private:
    std::array<int, kActionCount> key_{};
    std::array<bool, kActionCount> held_{};
    std::array<bool, kActionCount> prev_{};

    static bool valid(Action a) { return static_cast<int>(a) >= 0 && static_cast<int>(a) < kActionCount; }
    static const char* action_name(Action a);
};

}  // namespace eng
