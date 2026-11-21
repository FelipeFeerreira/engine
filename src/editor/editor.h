#pragma once
// Estado do editor (M3a): cena, seleção, play-in-editor e salvar/carregar.
// Sem ImGui e sem SDL aqui de propósito: é o que dá para testar e o que deixa a UI
// (editor_app.cpp) ser só "desenha isto e chama aquilo".
#include <string>

#include "game/pong.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/camera2d.h"
#include "editor/undo.h"
#include "scene/scene.h"

namespace eng {

struct EditorOptions {
    int frames = 0;               // >0: fecha sozinho depois de N frames (verificação)
    bool start_play = false;
    bool save_and_exit = false;
    bool probe = false;           // lê os pixels do painel do jogo e conta cobertura
    int play_ticks = 0;           // >0: para o play depois de N ticks
    std::string scene_path = "assets/scenes/demo.json";
    int width = 1400;
    int height = 860;
};

class Editor {
public:
    void set_atlas(const AtlasImage& atlas);  // guarda os UV dos 16 tiles

    bool load_or_default(const std::string& path);  // carrega; se falhar, cena padrão
    bool save(std::string* err = nullptr);
    void new_scene();
    EntityId create_entity(const char* base_name);
    bool delete_selected();
    void select(EntityId id) { selected_ = id; }
    EntityId selected() const { return selected_; }

    void start_play();
    void stop_play();
    bool playing() const { return playing_; }
    // Só avança em play. Com autoplay o bot joga; sem, `eixo` vem do teclado (-1..1).
    void tick(float dt, float eixo = 0.0f);
    void set_autoplay(bool on) { autoplay_ = on; }
    bool autoplay() const { return autoplay_; }

    // Desenha a cena (edição) ou o Pong (play) na viewport do painel informado.
    void draw_world(IRenderer& r, float vp_w, float vp_h);

    Scene& scene() { return scene_; }
    const Scene& scene() const { return scene_; }
    PongWorld& pong() { return pong_; }
    const PongWorld& pong() const { return pong_; }
    Camera2D& camera() { return camera_; }

    // Undo/redo: instantâneo do JSON da cena, com limite de passos.
    void commit_undo();
    void reset_undo();
    bool undo();
    bool redo();
    std::size_t undo_count() const { return undo_.undo_count(); }
    std::size_t redo_count() const { return undo_.redo_count(); }

    const std::string& status() const { return status_; }
    void set_status(std::string s) { status_ = std::move(s); }
    bool dirty() const { return dirty_; }
    // Qualquer edição de campo no inspetor chama isto: o título passa a dizer "nao salvo".
    void mark_dirty() { dirty_ = true; }

    std::string scene_path;

private:
    Scene scene_;
    Camera2D camera_{1280.0f, 720.0f};
    AtlasImage atlas_{};
    UvRect uv_[16]{};
    EntityId selected_ = kNoEntity;
    PongWorld pong_;
    bool playing_ = false;
    bool autoplay_ = true;
    bool dirty_ = false;
    std::string status_;
    UndoStack undo_{64};
};

// Entrada do modo editor (SDL3 + ImGui). Definida em editor_app.cpp.
int run_editor(const EditorOptions& opts);

}  // namespace eng
