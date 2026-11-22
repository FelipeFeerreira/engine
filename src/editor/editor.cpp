#include "editor/editor.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>

#include "core/log.h"
#include "game/pong_render.h"
#include "scene/scene_json.h"

namespace eng {

void FileWatcher::sync() {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path_, ec);
    mtime_ = ec ? std::filesystem::file_time_type{} : t;
}

bool FileWatcher::mudou() {
    if (path_.empty()) return false;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path_, ec);
    if (ec) return false;
    if (mtime_ == std::filesystem::file_time_type{}) {
        mtime_ = t;
        return false;
    }
    if (t == mtime_) return false;
    mtime_ = t;
    return true;
}

void Editor::set_atlas(const AtlasImage& atlas, TextureId textura) {
    atlas_texture_ = textura;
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
        sync_mtime();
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
        sync_mtime();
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
    selecao_.clear();
    selecao_.push_back(id);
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
    selecao_.clear();
    dirty_ = true;
    commit_undo();
    status_ = "entidade apagada: " + nome;
    return true;
}

void Editor::start_play() {
    // Fotografa a cena: se o play mexer em algo, o stop devolve o estado de antes.
    play_snapshot_ = scene_to_json(scene_);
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
    // Stop devolve a cena ao estado anterior ao play (só recarrega se algo mudou).
    if (!play_snapshot_.empty() && scene_to_json(scene_) != play_snapshot_) {
        Scene restaurada;
        if (scene_from_json(restaurada, play_snapshot_)) {
            scene_ = restaurada;
            if (!scene_.alive(selected_)) selected_ = kNoEntity;
            selecao_.clear();
            dirty_ = false;
            commit_undo();
            status_ += " | cena restaurada";
            ENG_INFO("editor", "stop: cena restaurada ao estado de antes do play");
        }
    }
    play_snapshot_.clear();
    ENG_INFO("editor", "play parado: placar %d x %d, %lld ticks", pong_.score_player(),
             pong_.score_ai(), pong_.ticks());
}

void Editor::tick(float dt, float eixo) {
    if (!playing_) return;
    pong_.tick(dt, autoplay_ ? pong_.auto_axis() : eixo);
}

float snap_to(float v, float passo) {
    if (passo <= 0.0f) return v;
    return std::round(v / passo) * passo;
}

bool painel_para_mundo(int bx, int by, int bw, int bh, int alvo_w, int alvo_h, int win_h,
                       float esc, float mx, float my, const Camera2D& cam, Vec2& out) {
    if (bw <= 0 || bh <= 0 || alvo_w <= 0 || alvo_h <= 0) return false;
    const float px = mx * esc;
    const float py = static_cast<float>(win_h) - my * esc;  // GL: y para cima
    const float u = (px - static_cast<float>(bx)) / static_cast<float>(bw);
    const float v = (py - static_cast<float>(by)) / static_cast<float>(bh);
    if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) return false;
    // Pixel do alvo (y para baixo, que é o que a câmera espera).
    const float fx = u * static_cast<float>(alvo_w);
    const float fy = v * static_cast<float>(alvo_h);
    out = cam.screen_to_world(Vec2(fx, static_cast<float>(alvo_h) - fy));
    return true;
}

void Editor::select(EntityId id) {
    selected_ = id;
    selecao_.clear();
    if (id != kNoEntity && scene_.alive(id)) selecao_.push_back(id);
}

void Editor::toggle_select(EntityId id) {
    if (id == kNoEntity || !scene_.alive(id)) return;
    for (auto it = selecao_.begin(); it != selecao_.end(); ++it) {
        if (*it == id) {
            selecao_.erase(it);
            if (selected_ == id) selected_ = selecao_.empty() ? kNoEntity : selecao_.back();
            return;
        }
    }
    selecao_.push_back(id);
    selected_ = id;
}

bool Editor::is_selected(EntityId id) const {
    for (const EntityId s : selecao_) {
        if (s == id) return true;
    }
    return false;
}

std::size_t Editor::delete_selecionadas() {
    if (selecao_.empty()) {
        if (selected_ == kNoEntity) return 0;
        return delete_selected() ? 1 : 0;
    }
    std::size_t n = 0;
    for (const EntityId id : selecao_) {
        if (scene_.destroy(id)) ++n;
    }
    selecao_.clear();
    selected_ = kNoEntity;
    if (n > 0) {
        dirty_ = true;
        commit_undo();
        status_ = std::to_string(n) + " entidades apagadas";
    }
    return n;
}

EntityId Editor::pick(float wx, float wy) const {
    // Do topo para a base: o último desenhado (maior layer) ganha o clique.
    EntityId melhor = kNoEntity;
    int melhor_layer = -1000;
    for (std::size_t i = 0; i < scene_.capacity(); ++i) {
        const EntityId id = scene_.id_at(i);
        if (!scene_.alive(id)) continue;
        const SpriteComp* sp = scene_.sprite(id);
        const Transform2D* t = scene_.transform(id);
        if (!sp || !t) continue;
        // Leva o ponto para o espaço do sprite (desfaz a rotação dele).
        const float rad = -t->rot * 0.01745329252f;
        const float dx = wx - t->pos.x;
        const float dy = wy - t->pos.y;
        const float lx = dx * std::cos(rad) - dy * std::sin(rad);
        const float ly = dx * std::sin(rad) + dy * std::cos(rad);
        if (std::fabs(lx) > t->size.x * 0.5f || std::fabs(ly) > t->size.y * 0.5f) continue;
        if (sp->layer >= melhor_layer) {
            melhor_layer = sp->layer;
            melhor = id;
        }
    }
    return melhor;
}

void Editor::begin_drag(EntityId id, float wx, float wy) {
    if (id == kNoEntity) return;
    const Transform2D* t = scene_.transform(id);
    if (!t) return;
    drag_id_ = id;
    drag_inicio_ = Vec2(wx, wy);
    drag_orig_ = t->pos;
    drag_orig_tamanho_ = t->size;
    drag_ang0_ = std::atan2(wy - t->pos.y, wx - t->pos.x) * 57.29577951f;
    selected_ = id;
    if (!is_selected(id)) {
        selecao_.clear();
        selecao_.push_back(id);
    }
    status_ = "arrastando " + scene_.name(id);
}

void Editor::update_drag(float wx, float wy, float snap) {
    if (drag_id_ == kNoEntity) return;
    Transform2D* t = scene_.transform(drag_id_);
    if (!t) return;
    if (gizmo_ == GizmoMode::Translate) {
        const Vec2 alvo = drag_orig_ + Vec2(wx - drag_inicio_.x, wy - drag_inicio_.y);
        // Grid snap: o objeto anda em passos de `snap` unidades de mundo.
        t->pos = Vec2(snap_to(alvo.x, snap), snap_to(alvo.y, snap));
    } else if (gizmo_ == GizmoMode::Rotate) {
        // Ângulo do vetor centro->mouse; snap de 15 graus em relação ao início.
        const float ang = std::atan2(wy - t->pos.y, wx - t->pos.x) * 57.29577951f;
        t->rot = snap_to(t->rot + (ang - drag_ang0_), 15.0f);
        drag_ang0_ = ang;  // acumula: cada passo já está aplicado
    } else {
        // Escala proporcional: razão entre a distância atual e a do início do arrasto.
        const float d0 = std::sqrt((drag_inicio_.x - drag_orig_.x) * (drag_inicio_.x - drag_orig_.x) +
                                   (drag_inicio_.y - drag_orig_.y) * (drag_inicio_.y - drag_orig_.y));
        const float d1 = std::sqrt((wx - drag_orig_.x) * (wx - drag_orig_.x) +
                                   (wy - drag_orig_.y) * (wy - drag_orig_.y));
        const float fator = d0 > 1.0f ? d1 / d0 : 1.0f;
        const float sx = snap_to(drag_orig_tamanho_.x * fator, snap > 0.0f ? snap * 0.1f : 0.0f);
        const float sy = snap_to(drag_orig_tamanho_.y * fator, snap > 0.0f ? snap * 0.1f : 0.0f);
        t->size = Vec2(sx < 2.0f ? 2.0f : sx, sy < 2.0f ? 2.0f : sy);
    }
    dirty_ = true;
}

void Editor::end_drag() {
    if (drag_id_ == kNoEntity) return;
    const std::string nome = scene_.name(drag_id_);
    const Transform2D* t = scene_.transform(drag_id_);
    if (t) {
        status_ = "movido " + nome + " para " + std::to_string(static_cast<int>(t->pos.x)) + "," +
                  std::to_string(static_cast<int>(t->pos.y));
    }
    drag_id_ = kNoEntity;
    commit_undo();  // um arrasto = um passo de undo
}

void Editor::sync_mtime() {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(scene_path, ec);
    if (!ec) mtime_ = t;
}

bool Editor::poll_reload() {
    if (!reload_enabled_ || playing_ || dragging()) return false;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(scene_path, ec);
    if (ec) return false;               // arquivo sumiu: não faz nada
    if (mtime_ == std::filesystem::file_time_type{}) {
        mtime_ = t;
        return false;
    }
    if (t == mtime_) return false;
    mtime_ = t;
    Scene recarregada;
    std::string err;
    if (!scene_load(recarregada, scene_path, &err)) {
        status_ = "hot reload falhou: " + err;
        return false;
    }
    scene_ = recarregada;
    if (!scene_.alive(selected_)) selected_ = kNoEntity;
    dirty_ = false;
    commit_undo();  // o reload entra no histórico: Ctrl+Z volta ao estado anterior
    status_ = "cena recarregada do disco (hot reload)";
    ENG_INFO("editor", "hot reload: %zu entidades de %s", scene_.count(), scene_path.c_str());
    return true;
}

bool Editor::carregar_boneco(IRenderer& r, const std::string& caminho) {
    if (!boneco_.carregar(caminho)) return false;
    const GltfCena cena = load_gltf(caminho);
    if (!cena.ok || cena.meshes.empty() || cena.meshes[0].primitivas.empty()) return false;
    prim_boneco_ = cena.meshes[0].primitivas[0];
    mesh_boneco_ = r.create_mesh(prim_boneco_.mesh);
    for (const auto& nd : boneco_.nos_com_mesh()) {
        no_boneco_ = nd.no;
        skin_boneco_ = nd.skin;
        break;
    }
    ENG_INFO("editor", "boneco animado: %d nos, animacao '%s' (%.2f s), mesh %u",
             boneco_.nos(), boneco_.nome_animacao().c_str(), boneco_.duracao(), mesh_boneco_);
    return mesh_boneco_ != 0;
}

void Editor::draw_world(IRenderer& r, float vp_w, float vp_h) {
    r.begin_frame();
    r.clear(Color{0.05f, 0.06f, 0.09f, 1.0f});

    if (!playing_ && view_3d_) {
        // Passada 3D (M4 parte 1): câmera orbitando, cubo girando, luz direcional,
        // teste de profundidade ligado pelo backend.
        // Perspectiva: se o arquivo glTF trouxe câmera, uso o fov dele; o aspecto vem do
        // painel (o formato do arquivo seria o da tela original).
        const float aspecto = vp_w > 0.0f && vp_h > 0.0f ? vp_w / vp_h : 16.0f / 9.0f;
        camera3d_.set_perspective(camera_arquivo_ ? fov_arquivo_ : 60.0f, aspecto, 0.1f, 100.0f);
        const char* dv = std::getenv("ENGINE_CAM_DIST");
        const float dist = dv ? static_cast<float>(std::atof(dv)) : 7.2f;
        camera3d_.orbit(Vec3(0.0f, 0.8f, 0.0f), dist, 35.0f, 24.0f);  // tomada fixa do portfólio
        // Céu em degradê sem geometria (um triângulo de tela cheia): sem lajes, sem corte.
        r.desenhar_ceu(Color{0.42f, 0.62f, 0.86f, 1.0f}, Color{0.03f, 0.04f, 0.06f, 1.0f});
        if (r.begin_3d(camera3d_)) {
            if (mesh_plano_ != 0) {
                r.draw_mesh(mesh_plano_, glm::translate(Mat4(1.0f), Vec3(0.0f, -0.5f, 0.0f)),
                            Color{0.24f, 0.30f, 0.17f, 1.0f});
            }
            // Modelo carregado de glTF: todas as partes, cada uma com a cor do arquivo.
            if (!modelo_.empty()) {
                for (const ModeloParte& parte : modelo_) {
                    if (parte.mesh == 0) continue;
                    // A matriz do nó (hierarquia já composta) sobe um pouco para a cena
                    // ficar acima do chão; o resto é a transformação do arquivo.
                    const Mat4 m = glm::translate(Mat4(1.0f), Vec3(0.0f, 0.9f, 0.0f)) *
                                   parte.mundo;
                    IRenderer::MeshInstance mi;
                    mi.model = m;
                    mi.cor = parte.cor;
                    mi.textura = parte.textura;
                    mi.material = parte.material;
                    r.draw_mesh_instanced(parte.mesh, &mi, 1);
                }
            }
            const std::uint32_t girando = modelo_.empty() && mesh_modelo_ != 0 ? mesh_modelo_ : 0;
            if (girando != 0) {
                Mat4 giro = glm::rotate(glm::translate(Mat4(1.0f), Vec3(0.0f, 0.9f, 0.0f)),
                                        deg_to_rad(tempo_3d_ * 45.0f), Vec3(0.0f, 1.0f, 0.0f));
                giro = glm::rotate(giro, deg_to_rad(tempo_3d_ * 30.0f), Vec3(1.0f, 0.0f, 0.0f));
                giro = glm::scale(giro, Vec3(1.2f));
                r.draw_mesh(girando, giro, Color{0.88f, 0.82f, 0.35f, 1.0f});
            }
            if (boneco_ok()) {
                boneco_.avaliar(tempo_boneco_);
                const MeshData d = boneco_.deformar(prim_boneco_, skin_boneco_, no_boneco_);
                r.update_mesh(mesh_boneco_, d);
                IRenderer::MeshInstance mi;
                // Personagem em area livre da tomada (fora da laje inclinada, que o cobria).
                mi.model = glm::translate(Mat4(1.0f), Vec3(0.35f, 0.32f, 3.35f)) *
                           glm::scale(Mat4(1.0f), Vec3(1.35f, 1.35f, 1.35f));
                mi.cor = Color{0.95f, 0.55f, 0.30f, 1.0f};
                r.draw_mesh_instanced(mesh_boneco_, &mi, 1);
            }
            if (mesh_cubo_ != 0) {
                // segundo objeto atrás e ao lado: parte dele fica oculta pelo primeiro
                Mat4 atras = glm::translate(Mat4(1.0f), Vec3(1.8f, 0.4f, -2.2f));
                atras = glm::scale(atras, Vec3(0.8f));
                r.draw_mesh(mesh_cubo_, atras, Color{0.35f, 0.55f, 0.95f, 1.0f});
            }
            r.end_3d();
        }
    } else if (playing_) {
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
            s.texture = sp->texture == kTextureDefault ? atlas_texture_ : sp->texture;
            s.rot = t->rot;  // o inspetor edita, o render agora gira
            r.draw_sprite(s);
        }
        // Destaque de TODAS as selecionadas (a primária em verde, as outras em azul).
        for (const EntityId marcado : selecao_) {
            if (!scene_.alive(marcado)) continue;
            if (const Transform2D* t = scene_.transform(marcado)) {
                const float esp = 2.0f * (vp_w / 1280.0f);
                const float hw = t->size.x * 0.5f + esp * 2.0f;
                const float hh = t->size.y * 0.5f + esp * 2.0f;
                const bool primaria = (marcado == selected_);
                const Color cor = dragging()
                                      ? Color{1.0f, 0.85f, 0.25f, 1.0f}
                                      : (primaria ? Color{0.35f, 0.95f, 0.65f, 1.0f}
                                                  : Color{0.45f, 0.70f, 1.0f, 1.0f});
                const Rect lados[4] = {
                    Rect{t->pos.x, t->pos.y + hh, hw * 2.0f, esp},
                    Rect{t->pos.x, t->pos.y - hh, hw * 2.0f, esp},
                    Rect{t->pos.x - hw, t->pos.y, esp, hh * 2.0f},
                    Rect{t->pos.x + hw, t->pos.y, esp, hh * 2.0f}};
                for (const Rect& lado : lados) {
                    Sprite m;
                    m.rect = lado;
                    m.uv = uv_[0];
                    m.color = cor;
                    m.layer = 99;
                    m.texture = kTextureDefault;
                    r.draw_sprite(m);
                }
            }
        }
    }
    r.end_frame();
}

}  // namespace eng
