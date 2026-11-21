#include "editor/editor.h"

#include <cmath>

#include "core/log.h"
#include "game/pong_render.h"
#include "scene/scene_json.h"

namespace eng {

void Editor::set_atlas(const AtlasImage& atlas) {
    atlas_ = atlas;
    for (int i = 0; i < 16 && i < atlas.tile_count(); ++i) uv_[i] = uv_for_tile(atlas, i);
}

bool Editor::load_or_default(const std::string& path) {
    scene_path = path;
    std::string err;
    if (scene_load(scene_, path, &err)) {
        status_ = "cena carregada: " + path + " (" + std::to_string(scene_.count()) + " entidades)";
        dirty_ = false;
        // Primeira entidade VIVA (id_at(0) pode estar morto em cena editada).
        selected_ = kNoEntity;
        for (std::size_t i = 0; i < scene_.capacity(); ++i) {
            const EntityId id = scene_.id_at(i);
            if (scene_.alive(id)) {
                selected_ = id;
                break;
            }
        }
        reset_undo();
        return true;
    }
    new_scene();
    status_ = "cena padrao criada (" + err + ")";
    return false;
}

void Editor::new_scene() {
    scene_ = make_default_scene();
    selected_ = kNoEntity;
    playing_ = false;
    dirty_ = true;
    reset_undo();
}

void Editor::reset_undo() { undo_.reset(scene_to_json(scene_), selected_); }

void Editor::commit_undo() {
    undo_.commit(scene_to_json(scene_), selected_);
    // Qualquer edição que chega aqui mudou o conteúdo: o título passa a "nao salvo".
    dirty_ = true;
}

bool Editor::undo() {
    std::string estado;
    EntityId sel = kNoEntity;
    if (!undo_.undo(estado, sel)) {
        status_ = "nada para desfazer";
        return false;
    }
    if (!scene_from_json(scene_, estado)) {
        status_ = "estado do undo invalido";
        return false;
    }
    selected_ = scene_.alive(sel) ? sel : kNoEntity;
    dirty_ = true;
    status_ = "desfeito (" + std::to_string(undo_.undo_count()) + " restantes)";
    ENG_INFO("editor", "undo: %zu restantes, %zu redo", undo_.undo_count(), undo_.redo_count());
    return true;
}

bool Editor::redo() {
    std::string estado;
    EntityId sel = kNoEntity;
    if (!undo_.redo(estado, sel)) {
        status_ = "nada para refazer";
        return false;
    }
    if (!scene_from_json(scene_, estado)) {
        status_ = "estado do redo invalido";
        return false;
    }
    selected_ = scene_.alive(sel) ? sel : kNoEntity;
    dirty_ = true;
    status_ = "refeito (" + std::to_string(undo_.redo_count()) + " restantes)";
    return true;
}

bool Editor::save(std::string* err) {
    const bool ok = scene_save(scene_, scene_path, err);
    if (ok) {
        dirty_ = false;
        status_ = "salvo: " + scene_path;
    } else {
        status_ = "falhou ao salvar: " + (err ? *err : std::string("?"));
    }
    return ok;
}

EntityId Editor::create_entity(const char* base_name) {
    // Nome único de verdade (o painel de hierarquia usa nome para achar entidade).
    int n = 1;
    std::string nome = std::string(base_name) + " 1";
    bool repetido = true;
    while (repetido) {
        repetido = false;
        for (std::size_t i = 0; i < scene_.capacity(); ++i) {
            const EntityId id = scene_.id_at(i);
            if (scene_.alive(id) && scene_.name(id) == nome) {
                ++n;
                nome = std::string(base_name) + " " + std::to_string(n);
                repetido = true;
                break;
            }
        }
    }
    Transform2D t;
    t.pos = camera_.position();
    t.size = Vec2(64.0f, 64.0f);
    const EntityId id = scene_.create(nome, t);
    SpriteComp* sp = scene_.add_sprite(id);
    sp->tile = 3;
    sp->layer = 1;
    sp->color = Color{1.0f, 1.0f, 1.0f, 1.0f};
    selected_ = id;
    dirty_ = true;
    commit_undo();
    status_ = "entidade criada: " + nome;
    return id;
}

bool Editor::delete_selected() {
    if (selected_ == kNoEntity) return false;
    const std::string nome = scene_.name(selected_);
    if (!scene_.destroy(selected_)) return false;
    selected_ = kNoEntity;
    dirty_ = true;
    commit_undo();
    status_ = "entidade apagada: " + nome;
    return true;
}

void Editor::start_play() {
    pong_ = PongWorld{};
    pong_.start_play();
    playing_ = true;
    status_ = "play-in-editor: Pong rodando";
    ENG_INFO("editor", "play iniciado (Pong, alvo %d)", pong_.target_score);
}

void Editor::stop_play() {
    playing_ = false;
    // A câmera do play é enquadrada no campo: volta para a câmera de edição.
    camera_.set_zoom(scene_.camera().zoom > 0.0f ? scene_.camera().zoom : 1.0f);
    camera_.set_position(scene_.camera().pos);
    status_ = "play parado: placar " + std::to_string(pong_.score_player()) + " x " +
              std::to_string(pong_.score_ai());
    ENG_INFO("editor", "play parado: placar %d x %d, %lld ticks", pong_.score_player(),
             pong_.score_ai(), pong_.ticks());
}

void Editor::tick(float dt, float eixo) {
    if (!playing_) return;
    pong_.tick(dt, autoplay_ ? pong_.auto_axis() : eixo);
}

void Editor::draw_world(IRenderer& r, float vp_w, float vp_h) {
    r.begin_frame();
    r.clear(Color{0.05f, 0.06f, 0.09f, 1.0f});

    if (playing_) {
        // Pong dentro do editor: câmera enquadra o campo inteiro no painel.
        const float zoom = std::fmin(vp_w / 1280.0f, vp_h / 720.0f);
        camera_.set_viewport(vp_w, vp_h);
        camera_.set_zoom(zoom > 0.05f ? zoom : 0.05f);
        camera_.set_position(Vec2(0.0f, 0.0f));
        r.set_camera(camera_);
        PongAssets assets;
        assets.texture = kTextureDefault;
        assets.from_atlas(atlas_);
        draw_pong(r, pong_, assets);
    } else {
        camera_.set_viewport(vp_w, vp_h);
        r.set_camera(camera_);
        for (std::size_t i = 0; i < scene_.capacity(); ++i) {
            const EntityId id = scene_.id_at(i);
            if (!scene_.alive(id)) continue;
            const SpriteComp* sp = scene_.sprite(id);
            const Transform2D* t = scene_.transform(id);
            if (!sp || !t) continue;
            Sprite s;
            s.rect = Rect{t->pos.x, t->pos.y, t->size.x, t->size.y};
            s.uv = uv_[sp->tile & 15];
            s.color = sp->color;
            s.layer = sp->layer;
            s.texture = sp->texture;
            s.rot = t->rot;  // o inspetor edita, o render agora gira
            r.draw_sprite(s);
        }
    }
    r.end_frame();
}

}  // namespace eng
