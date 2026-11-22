#pragma once
// Estado do editor (M3a): cena, seleção, play-in-editor e salvar/carregar.
// Sem ImGui e sem SDL aqui de propósito: é o que dá para testar e o que deixa a UI
// (editor_app.cpp) ser só "desenha isto e chama aquilo".
#include <filesystem>
#include <string>
#include <vector>

#include "game/pong.h"
#include "render/camera3d.h"
#include "render/modelo.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/camera2d.h"
#include "editor/undo.h"
#include "scene/scene.h"

namespace eng {

// Modo do gizmo: um arrasto no viewport edita posição, rotação ou escala.
enum class GizmoMode { Translate, Rotate, Scale };

// Vigia de arquivo por data de modificação (mtime). Usado pela cena e pelo asset.
class FileWatcher {
public:
    void set_path(const std::string& p) {
        path_ = p;
        sync();
    }
    void sync();
    bool mudou();  // true uma vez, quando o arquivo muda no disco
    const std::string& path() const { return path_; }

private:
    std::string path_;
    std::filesystem::file_time_type mtime_{};
};

struct EditorOptions {
    int frames = 0;               // >0: fecha sozinho depois de N frames (verificação)
    bool start_play = false;
    bool save_and_exit = false;
    bool probe = false;           // lê os pixels do painel do jogo e conta cobertura
    bool view_3d = false;         // começa no viewport 3D (M4 parte 1)
    int play_ticks = 0;           // >0: para o play depois de N ticks
    std::string scene_path = "assets/scenes/demo.json";
    std::string screenshot;      // captura a janela no último frame (vazio = não)
    std::string modelo = "assets/models/dois-meshes.gltf";
    float exposicao = 1.05f;  // cena 3D do editor (céu escuro de M5/6b)
    int width = 1400;
    int height = 860;
};

class Editor {
public:
    void set_atlas(const AtlasImage& atlas, TextureId textura = kTextureDefault);

    bool load_or_default(const std::string& path);  // carrega; se falhar, cena padrão
    bool save(std::string* err = nullptr);
    void new_scene();
    EntityId create_entity(const char* base_name);
    bool delete_selected();
    void select(EntityId id);  // seleção única (zera a lista)
    EntityId selected() const { return selected_; }
    // Multi-seleção: shift+clique alterna; apagar/mover usa a lista toda.
    void toggle_select(EntityId id);
    bool is_selected(EntityId id) const;
    const std::vector<EntityId>& selecao() const { return selecao_; }
    std::size_t delete_selecionadas();

    void start_play();
    void stop_play();
    bool playing() const { return playing_; }
    // Só avança em play. Com autoplay o bot joga; sem, `eixo` vem do teclado (-1..1).
    void tick(float dt, float eixo = 0.0f);
    void set_autoplay(bool on) { autoplay_ = on; }
    bool autoplay() const { return autoplay_; }

    // Desenha a cena (edição) ou o Pong (play) na viewport do painel informado.
    void draw_world(IRenderer& r, float vp_w, float vp_h);

    // --- M4 parte 1: viewport 3D ------------------------------------------------
    // Meshes criados pelo app (o editor não tem contexto GL para criar).
    void set_meshes(std::uint32_t cubo, std::uint32_t plano) {
        mesh_cubo_ = cubo;
        mesh_plano_ = plano;
    }
    struct ModeloParte {
        std::uint32_t mesh = 0;
        Color cor{1.0f, 1.0f, 1.0f, 1.0f};
        Mat4 mundo{1.0f};                        // transformação composta do nó
        TextureId textura = kTextureDefault;     // textura do material (0 = só cor)
        std::uint32_t material = 0;              // 0 = caminho simples; != 0 = PBR
    };
    void set_modelo(const std::vector<ModeloParte>& partes) { modelo_ = partes; }
    void set_modelo(std::uint32_t m) {
        modelo_.clear();
        if (m != 0) {
            modelo_.push_back(ModeloParte{m, Color{1.0f, 1.0f, 1.0f, 1.0f}, Mat4(1.0f),
                                          kTextureDefault});
        }
    }
    // Câmera do arquivo glTF (perspectiva): fov/aspecto substituem o padrão do editor.
    // Personagem com skin e animação dentro do editor (relógio próprio).
    bool carregar_boneco(IRenderer& r, const std::string& caminho);
    void set_boneco_tempo(float t) { tempo_boneco_ = t; }
    bool boneco_ok() const { return boneco_.ok() && mesh_boneco_ != 0; }

    void set_camera_arquivo(bool tem, float fov_deg, float aspecto) {
        camera_arquivo_ = tem;
        fov_arquivo_ = fov_deg;
        aspecto_arquivo_ = aspecto;
    }
    bool view_3d() const { return view_3d_; }
    void set_view_3d(bool on) { view_3d_ = on; }
    void toggle_view_3d() { view_3d_ = !view_3d_; }
    void set_3d_time(float t) { tempo_3d_ = t; }
    Camera3D& camera3d() { return camera3d_; }

    // --- M3b/2: gizmo de translação com grid snap -------------------------------
    // Ponto de mundo -> entidade com sprite sob ele (0 = nada). Testa a caixa girada.
    EntityId pick(float wx, float wy) const;
    GizmoMode gizmo_mode() const { return gizmo_; }
    void set_gizmo_mode(GizmoMode m) { gizmo_ = m; }
    void cycle_gizmo() {
        gizmo_ = gizmo_ == GizmoMode::Translate  ? GizmoMode::Rotate
                 : gizmo_ == GizmoMode::Rotate   ? GizmoMode::Scale
                                                 : GizmoMode::Translate;
    }

    void begin_drag(EntityId id, float wx, float wy);
    void update_drag(float wx, float wy, float snap);
    void end_drag();  // fecha o movimento e grava um passo de undo
    bool dragging() const { return drag_id_ != kNoEntity; }
    EntityId dragged() const { return drag_id_; }

    // --- hot reload da cena em disco -------------------------------------------
    void set_reload_enabled(bool on) { reload_enabled_ = on; }
    bool reload_enabled() const { return reload_enabled_; }
    bool poll_reload();  // true se recarregou (arquivo mudou fora do editor)
    void sync_mtime();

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
    std::vector<EntityId> selecao_;
    GizmoMode gizmo_ = GizmoMode::Translate;
    EntityId drag_id_ = kNoEntity;
    Vec2 drag_inicio_{0.0f, 0.0f};
    Vec2 drag_orig_{0.0f, 0.0f};
    Vec2 drag_orig_tamanho_{0.0f, 0.0f};
    float drag_ang0_ = 0.0f;
    std::string play_snapshot_;
    TextureId atlas_texture_ = kTextureDefault;
    bool view_3d_ = false;
    std::uint32_t mesh_cubo_ = 0;
    std::uint32_t mesh_plano_ = 0;
    std::uint32_t mesh_modelo_ = 0;
    std::vector<ModeloParte> modelo_;
    ModeloAnimado boneco_;
    GltfPrimitiva prim_boneco_;
    std::uint32_t mesh_boneco_ = 0;
    int no_boneco_ = -1;
    int skin_boneco_ = -1;
    float tempo_boneco_ = 0.0f;
    bool camera_arquivo_ = false;
    float fov_arquivo_ = 60.0f;
    float aspecto_arquivo_ = 0.0f;
    Camera3D camera3d_;
    float tempo_3d_ = 0.0f;
    bool reload_enabled_ = true;
    std::filesystem::file_time_type mtime_{};
};

// Arredonda para o múltiplo mais próximo de `passo` (grid snap do gizmo).
float snap_to(float v, float passo);

// Mouse (points do ImGui) -> mundo, atravessando o letterbox do painel.
// `bx,by,bw,bh` é o retângulo do blit em pixels (y do GL, origem embaixo);
// `alvo_w/alvo_h` é a resolução do alvo (1280x720). Devolve false fora da caixa.
bool painel_para_mundo(int bx, int by, int bw, int bh, int alvo_w, int alvo_h, int win_h,
                       float esc, float mx, float my, const Camera2D& cam, Vec2& out);

// Entrada do modo editor (SDL3 + ImGui). Definida em editor_app.cpp.
int run_editor(const EditorOptions& opts);

}  // namespace eng
