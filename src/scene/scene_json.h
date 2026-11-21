#pragma once
// Serialização de cena em JSON (ADR-003): campo `version`, defaults para campo que
// falta, aviso (não erro) para campo desconhecido, e referência de pai resolvida em
// segundo passo. O critério de pronto é o teste save -> load -> save byte-idêntico.
#include <string>

#include "scene/scene.h"

namespace eng {

// Cena inicial do editor: chão, duas raquetes, bola e um título. Serve de exemplo e
// de ponto de partida para o "abre, salva, reabre".
Scene make_default_scene();

std::string scene_to_json(const Scene& scene);
bool scene_from_json(Scene& scene, const std::string& text, std::string* err = nullptr);

bool scene_save(const Scene& scene, const std::string& path, std::string* err = nullptr);
bool scene_load(Scene& scene, const std::string& path, std::string* err = nullptr);

}  // namespace eng
