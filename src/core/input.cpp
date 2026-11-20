#include "core/input.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/log.h"

namespace eng {

const char* ActionMap::action_name(Action a) {
    switch (a) {
        case Action::Jump:        return "jump";
        case Action::MoveLeft:    return "left";
        case Action::MoveRight:   return "right";
        case Action::MoveUp:      return "up";
        case Action::MoveDown:    return "down";
        case Action::ToggleDebug: return "debug";
        default:                  return "?";
    }
}

namespace {
bool action_from_name(const char* name, Action* out) {
    static const struct { const char* name; Action action; } kTable[] = {
        {"jump", Action::Jump},        {"left", Action::MoveLeft},
        {"right", Action::MoveRight},  {"up", Action::MoveUp},
        {"down", Action::MoveDown},    {"debug", Action::ToggleDebug},
    };
    for (const auto& e : kTable) {
        if (std::strcmp(e.name, name) == 0) { *out = e.action; return true; }
    }
    return false;
}
}  // namespace

bool ActionMap::bind(Action action, int key) {
    if (!valid(action) || key < 0 || key >= kKeyCount) return false;
    for (int i = 0; i < kActionCount; ++i) {
        if (i != static_cast<int>(action) && key_[i] == key) return false;  // tecla já usada
    }
    key_[static_cast<int>(action)] = key;
    return true;
}

int ActionMap::key_for(Action action) const {
    return valid(action) ? key_[static_cast<int>(action)] : -1;
}

bool ActionMap::load_from_file(const char* path) {
    std::FILE* f = std::fopen(path, "r");
    if (!f) {
        ENG_WARN("input", "mapa de acoes nao encontrado: %s", path);
        return false;
    }
    char line[128];
    int lidas = 0;
    while (std::fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '#' || *p == '\n' || *p == '\0') continue;
        char* eq = std::strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char* name = p;
        char* end = eq - 1;
        while (end > name && std::isspace(static_cast<unsigned char>(*end))) *end-- = '\0';
        const int value = std::atoi(eq + 1);
        Action action{};
        if (action_from_name(name, &action) && bind(action, value)) ++lidas;
        else ENG_WARN("input", "linha ignorada no mapa de acoes: %s", name);
    }
    std::fclose(f);
    ENG_INFO("input", "mapa de acoes: %d acoes lidas de %s", lidas, path);
    return lidas > 0;
}

void ActionMap::update(const std::array<bool, kKeyCount>& keys_down) {
    for (int i = 0; i < kActionCount; ++i) {
        const int k = key_[i];
        prev_[i] = held_[i];
        held_[i] = (k >= 0 && k < kKeyCount && keys_down[static_cast<std::size_t>(k)]);
    }
}

bool ActionMap::held(Action action) const {
    return valid(action) && held_[static_cast<int>(action)];
}

bool ActionMap::just_pressed(Action action) const {
    if (!valid(action)) return false;
    const int i = static_cast<int>(action);
    return held_[i] && !prev_[i];
}

bool ActionMap::just_released(Action action) const {
    if (!valid(action)) return false;
    const int i = static_cast<int>(action);
    return !held_[i] && prev_[i];
}

}  // namespace eng
