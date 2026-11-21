#pragma once
// Cena do editor: entidades com componentes, armazenamento contíguo por tipo
// (ADR-002). Sem herança e sem ECS puro: índice = id-1 e o editor anda nos vetores.
//
// Ids apagados voltam para uma lista de livres e são reusados (LIFO), então a cena não
// cresce para sempre no editor. Quem guarda id entre frames (seleção, pai) é avisado:
// destroy() solta os filhos e o editor limpa a seleção do id reciclado.
#include <cstdint>
#include <string>
#include <vector>

#include "core/math.h"
#include "render/render_types.h"

namespace eng {

using EntityId = std::uint32_t;  // 0 = nenhum
constexpr EntityId kNoEntity = 0;

struct Transform2D {
    Vec2 pos{0.0f, 0.0f};
    Vec2 size{32.0f, 32.0f};
    float rot = 0.0f;  // graus, sentido anti-horário (o render ainda não gira)
};

struct SpriteComp {
    int tile = 0;                 // índice no atlas (4x4)
    Color color{1.0f, 1.0f, 1.0f, 1.0f};
    int layer = 0;
    TextureId texture = kTextureDefault;
};

struct CameraComp {
    Vec2 pos{0.0f, 0.0f};
    float zoom = 1.0f;
};

class Scene {
public:
    void clear();

    EntityId create(const std::string& name, const Transform2D& t = Transform2D{});
    bool destroy(EntityId id);
    bool alive(EntityId id) const;

    std::size_t count() const { return alive_count_; }
    std::size_t capacity() const { return alive_.size(); }
    std::size_t next_id() const { return alive_.size() + 1; }
    std::size_t free_ids() const { return livres_.size(); }
    EntityId id_at(std::size_t index) const { return static_cast<EntityId>(index + 1); }

    const std::string& name(EntityId id) const;
    void set_name(EntityId id, const std::string& n);

    Transform2D* transform(EntityId id);
    const Transform2D* transform(EntityId id) const;
    void set_transform(EntityId id, const Transform2D& t);

    SpriteComp* sprite(EntityId id);              // nullptr se não tem
    const SpriteComp* sprite(EntityId id) const;
    SpriteComp* add_sprite(EntityId id);          // cria com default
    void remove_sprite(EntityId id);
    bool has_sprite(EntityId id) const;

    void set_parent(EntityId id, EntityId parent);  // kNoEntity = raiz
    EntityId parent(EntityId id) const;

    CameraComp& camera() { return camera_; }
    const CameraComp& camera() const { return camera_; }

    // Usado pelo carregamento em dois passos (ADR-003): reserva o id que vem do arquivo.
    EntityId create_with_id(EntityId id, const std::string& name);

private:
    std::vector<std::uint8_t> alive_;
    std::vector<std::string> names_;
    std::vector<Transform2D> transforms_;
    std::vector<std::uint8_t> has_sprite_;
    std::vector<SpriteComp> sprites_;
    std::vector<EntityId> parents_;
    CameraComp camera_{};
    std::size_t alive_count_ = 0;
    std::vector<EntityId> livres_;

    std::size_t index_of(EntityId id) const { return static_cast<std::size_t>(id - 1); }
    bool index_ok(EntityId id) const { return id != kNoEntity && index_of(id) < ids_size(); }
    std::size_t ids_size() const { return alive_.size(); }
    void ensure(EntityId id);
};

}  // namespace eng
