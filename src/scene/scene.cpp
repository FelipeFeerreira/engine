#include "scene/scene.h"

namespace eng {

void Scene::clear() {
    alive_.clear();
    names_.clear();
    transforms_.clear();
    has_sprite_.clear();
    sprites_.clear();
    parents_.clear();
    camera_ = CameraComp{};
    alive_count_ = 0;
    livres_.clear();
}

void Scene::ensure(EntityId id) {
    const std::size_t need = static_cast<std::size_t>(id);
    if (alive_.size() >= need) return;
    alive_.resize(need, 0);
    names_.resize(need);
    transforms_.resize(need);
    has_sprite_.resize(need, 0);
    sprites_.resize(need);
    parents_.resize(need, kNoEntity);
}

EntityId Scene::create(const std::string& name, const Transform2D& t) {
    // Recicla o último id liberado antes de crescer (a cena não infla no editor).
    EntityId id = kNoEntity;
    while (!livres_.empty()) {
        const EntityId candidato = livres_.back();
        livres_.pop_back();
        if (!index_ok(candidato) || !alive_[index_of(candidato)]) {
            id = candidato;
            break;
        }
    }
    if (id == kNoEntity) id = static_cast<EntityId>(alive_.size() + 1);
    ensure(id);
    const std::size_t i = index_of(id);
    alive_[i] = 1;
    names_[i] = name;
    transforms_[i] = t;
    has_sprite_[i] = 0;
    sprites_[i] = SpriteComp{};
    parents_[i] = kNoEntity;
    ++alive_count_;
    return id;
}

EntityId Scene::create_with_id(EntityId id, const std::string& name) {
    if (id == kNoEntity) id = static_cast<EntityId>(alive_.size() + 1);
    ensure(id);
    const std::size_t i = index_of(id);
    // se esse id estava na lista de livres, sai dela (o arquivo manda)
    for (auto it = livres_.begin(); it != livres_.end(); ++it) {
        if (*it == id) {
            livres_.erase(it);
            break;
        }
    }
    if (!alive_[i]) ++alive_count_;
    alive_[i] = 1;
    names_[i] = name;
    has_sprite_[i] = 0;
    sprites_[i] = SpriteComp{};
    parents_[i] = kNoEntity;
    return id;
}

bool Scene::destroy(EntityId id) {
    if (!index_ok(id)) return false;
    const std::size_t i = index_of(id);
    if (!alive_[i]) return false;
    alive_[i] = 0;
    has_sprite_[i] = 0;
    parents_[i] = kNoEntity;
    --alive_count_;
    // entra na lista de livres (uma vez só)
    bool ja = false;
    for (const EntityId l : livres_) {
        if (l == id) {
            ja = true;
            break;
        }
    }
    if (!ja) livres_.push_back(id);
    // filhos ficam soltos como raiz (o editor não apaga em cascata no v1)
    for (std::size_t k = 0; k < parents_.size(); ++k) {
        if (parents_[k] == id) parents_[k] = kNoEntity;
    }
    return true;
}

bool Scene::alive(EntityId id) const {
    if (!index_ok(id)) return false;
    return alive_[index_of(id)] != 0;
}

const std::string& Scene::name(EntityId id) const {
    static const std::string kEmpty;
    if (!index_ok(id)) return kEmpty;
    return names_[index_of(id)];
}

void Scene::set_name(EntityId id, const std::string& n) {
    if (!index_ok(id)) return;
    names_[index_of(id)] = n;
}

Transform2D* Scene::transform(EntityId id) {
    if (!index_ok(id)) return nullptr;
    return &transforms_[index_of(id)];
}

const Transform2D* Scene::transform(EntityId id) const {
    if (!index_ok(id)) return nullptr;
    return &transforms_[index_of(id)];
}

void Scene::set_transform(EntityId id, const Transform2D& t) {
    if (!index_ok(id)) return;
    transforms_[index_of(id)] = t;
}

bool Scene::has_sprite(EntityId id) const {
    if (!index_ok(id)) return false;
    return has_sprite_[index_of(id)] != 0;
}

SpriteComp* Scene::sprite(EntityId id) {
    if (!has_sprite(id)) return nullptr;
    return &sprites_[index_of(id)];
}

const SpriteComp* Scene::sprite(EntityId id) const {
    if (!has_sprite(id)) return nullptr;
    return &sprites_[index_of(id)];
}

SpriteComp* Scene::add_sprite(EntityId id) {
    if (!index_ok(id)) return nullptr;
    const std::size_t i = index_of(id);
    if (!has_sprite_[i]) {
        has_sprite_[i] = 1;
        sprites_[i] = SpriteComp{};
    }
    return &sprites_[i];
}

void Scene::remove_sprite(EntityId id) {
    if (!index_ok(id)) return;
    has_sprite_[index_of(id)] = 0;
}

void Scene::set_parent(EntityId id, EntityId p) {
    if (!index_ok(id)) return;
    parents_[index_of(id)] = p;
}

EntityId Scene::parent(EntityId id) const {
    if (!index_ok(id)) return kNoEntity;
    return parents_[index_of(id)];
}

}  // namespace eng
