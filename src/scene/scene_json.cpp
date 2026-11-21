#include "scene/scene_json.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "core/log.h"
#include "json/json.hpp"

namespace eng {
namespace {

using oj = nlohmann::ordered_json;

constexpr int kSceneVersion = 1;
// Teto de id: o id do arquivo indexa vetores, então um id absurdo pediria memória
// absurda (revisão de 21/11: id 5.000.000 = 547 MB; id 4e9 = bad_alloc).
constexpr EntityId kMaxEntityId = 1000000;

// Linhas do texto em que aparece `"id": <valor>` — é o que dá "aviso com a linha".
std::vector<int> linhas_com_id(const std::string& texto, EntityId id) {
    std::vector<int> linhas;
    int linha = 1;
    std::size_t pos = 0;
    while (pos <= texto.size()) {
        const std::size_t fim = texto.find('\n', pos);
        const std::string l =
            texto.substr(pos, fim == std::string::npos ? std::string::npos : fim - pos);
        // Uma linha pode ter VÁRIOS "id" (JSON compacto): percorre todas as ocorrências.
        std::size_t busca = 0;
        while ((busca = l.find("\"id\"", busca)) != std::string::npos) {
            std::size_t i = busca + 4;
            busca += 4;
            while (i < l.size() && (l[i] == ' ' || l[i] == ':')) ++i;
            long long v = 0;
            bool tem = false;
            while (i < l.size() && l[i] >= '0' && l[i] <= '9') {
                v = v * 10 + (l[i] - '0');
                ++i;
                tem = true;
            }
            if (tem && static_cast<EntityId>(v) == id) linhas.push_back(linha);
        }
        ++linha;
        if (fim == std::string::npos) break;
        pos = fim + 1;
    }
    return linhas;
}

// 3 casas decimais em TUDO: é o que faz o round-trip ser byte-idêntico (o valor que sai
// já está no formato que volta).
double round3(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }
float to_f32(double v) { return static_cast<float>(v); }

const std::set<std::string> kEntityKeys = {"id",  "name", "parent", "transform", "sprite"};
const std::set<std::string> kTransformKeys = {"x", "y", "w", "h", "rot"};
const std::set<std::string> kSpriteKeys = {"tile", "layer", "r", "g", "b", "a", "texture"};
const std::set<std::string> kRootKeys = {"version", "camera", "entities", "name"};
const std::set<std::string> kCameraKeys = {"x", "y", "zoom"};

void warn_unknown(const oj& obj, const std::set<std::string>& known, const char* onde) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (known.count(it.key()) == 0) {
            ENG_WARN("scene", "campo desconhecido em %s: %s (ignorado)", onde, it.key().c_str());
        }
    }
}

double get_num(const oj& obj, const char* key, double def) {
    if (!obj.contains(key)) return def;
    const auto& v = obj[key];
    return v.is_number() ? v.get<double>() : def;
}

}  // namespace

Scene make_default_scene() {
    Scene s;
    s.camera().pos = Vec2(0.0f, 0.0f);
    s.camera().zoom = 1.0f;

    const auto caixa = [&](const char* nome, float x, float y, float w, float h, int tile,
                           Color c, int layer) {
        const EntityId e = s.create(nome, Transform2D{Vec2(x, y), Vec2(w, h), 0.0f});
        SpriteComp* sp = s.add_sprite(e);
        sp->tile = tile;
        sp->color = c;
        sp->layer = layer;
        return e;
    };

    const EntityId chao = caixa("chao", 0.0f, -340.0f, 1200.0f, 16.0f, 3,
                                Color{0.25f, 0.30f, 0.38f, 1.0f}, 0);
    const EntityId teto = caixa("teto", 0.0f, 340.0f, 1200.0f, 16.0f, 3,
                                Color{0.25f, 0.30f, 0.38f, 1.0f}, 0);
    const EntityId raquete_p = caixa("raquete_jogador", -560.0f, 0.0f, 18.0f, 104.0f, 1,
                                     Color{1.0f, 1.0f, 1.0f, 1.0f}, 0);
    const EntityId raquete_ia = caixa("raquete_ia", 560.0f, 0.0f, 18.0f, 104.0f, 1,
                                      Color{0.85f, 0.70f, 0.65f, 1.0f}, 0);
    const EntityId bola = caixa("bola", 0.0f, 0.0f, 18.0f, 18.0f, 2,
                                Color{1.0f, 1.0f, 1.0f, 1.0f}, 1);
    const EntityId titulo = caixa("titulo", 0.0f, 250.0f, 420.0f, 60.0f, 0,
                                  Color{0.35f, 0.55f, 0.85f, 0.35f}, 2);

    // Hierarquia de mentira só para o painel ter o que mostrar (filhos do chao).
    s.set_parent(raquete_p, chao);
    s.set_parent(raquete_ia, chao);
    s.set_parent(bola, teto);
    s.set_parent(titulo, teto);
    return s;
}

std::string scene_to_json(const Scene& scene) {
    oj root;
    root["version"] = kSceneVersion;
    root["name"] = "cena";
    oj cam;
    cam["x"] = round3(scene.camera().pos.x);
    cam["y"] = round3(scene.camera().pos.y);
    cam["zoom"] = round3(scene.camera().zoom);
    root["camera"] = cam;

    oj ents = oj::array();
    for (std::size_t i = 0; i < scene.capacity(); ++i) {
        const EntityId id = scene.id_at(i);
        if (!scene.alive(id)) continue;
        oj e;
        e["id"] = id;
        e["name"] = scene.name(id);
        if (const EntityId p = scene.parent(id); p != kNoEntity) e["parent"] = p;

        const Transform2D* t = scene.transform(id);
        oj tf;
        tf["x"] = round3(t ? t->pos.x : 0.0f);
        tf["y"] = round3(t ? t->pos.y : 0.0f);
        tf["w"] = round3(t ? t->size.x : 32.0f);
        tf["h"] = round3(t ? t->size.y : 32.0f);
        tf["rot"] = round3(t ? t->rot : 0.0f);
        e["transform"] = tf;

        if (const SpriteComp* sp = scene.sprite(id)) {
            oj s;
            s["tile"] = sp->tile;
            s["layer"] = sp->layer;
            s["r"] = round3(sp->color.r);
            s["g"] = round3(sp->color.g);
            s["b"] = round3(sp->color.b);
            s["a"] = round3(sp->color.a);
            s["texture"] = sp->texture;
            e["sprite"] = s;
        }
        ents.push_back(e);
    }
    root["entities"] = ents;
    return root.dump(2) + "\n";
}

bool scene_from_json(Scene& scene, const std::string& text, std::string* err) {
    oj root;
    try {
        root = oj::parse(text);
    } catch (const std::exception& e) {
        if (err) *err = std::string("JSON invalido: ") + e.what();
        ENG_ERROR("scene", "JSON invalido: %s", e.what());
        return false;
    }
    if (!root.is_object() || !root.contains("entities") || !root["entities"].is_array()) {
        if (err) *err = "cena sem lista 'entities'";
        ENG_ERROR("scene", "cena sem lista 'entities'");
        return false;
    }
    warn_unknown(root, kRootKeys, "raiz");

    int version = kSceneVersion;
    if (root.contains("version") && root["version"].is_number()) {
        version = root["version"].get<int>();
    } else {
        ENG_WARN("scene", "cena sem 'version': assumindo %d", kSceneVersion);
    }
    if (version > kSceneVersion) {
        ENG_WARN("scene", "cena da versao %d e esta engine le %d (sigo e preencho o que falta)",
                 version, kSceneVersion);
    }

    scene.clear();
    if (root.contains("camera") && root["camera"].is_object()) {
        const oj& cam = root["camera"];
        warn_unknown(cam, kCameraKeys, "camera");
        scene.camera().pos = Vec2(to_f32(get_num(cam, "x", 0.0)), to_f32(get_num(cam, "y", 0.0)));
        scene.camera().zoom = to_f32(get_num(cam, "zoom", 1.0));
        if (scene.camera().zoom <= 0.0f) scene.camera().zoom = 1.0f;
    }

    // Passo 1: entidades, componentes e o id do pai guardado para depois.
    std::vector<std::pair<EntityId, EntityId>> pais;
    std::vector<std::pair<EntityId, EntityId>> renumerados;  // (id do arquivo, id novo)
    EntityId proximo_livre = 0;
    for (const auto& e : root["entities"]) {
        if (!e.is_object()) continue;
        warn_unknown(e, kEntityKeys, "entidade");
        const EntityId id = e.contains("id") && e["id"].is_number()
                                ? e["id"].get<EntityId>()
                                : kNoEntity;
        const std::string nome = e.contains("name") && e["name"].is_string()
                                     ? e["name"].get<std::string>()
                                     : std::string("entidade");
        if (id > kMaxEntityId) {
            const std::vector<int> linhas = linhas_com_id(text, id);
            const std::string onde = linhas.empty() ? std::string("?") : std::to_string(linhas.front());
            const std::string msg = "id " + std::to_string(id) + " na linha " + onde +
                                    " acima do teto " + std::to_string(kMaxEntityId) +
                                    "; cena recusada";
            ENG_ERROR("scene", "%s", msg.c_str());
            if (err) *err = msg;
            scene.clear();
            return false;
        }

        EntityId id_efetivo = id;
        if (id != kNoEntity && scene.alive(id)) {
            // Id repetido: a primeira ocorrência fica com o id do arquivo e a segunda é
            // renumerada para o próximo livre (determinístico: ordem do arquivo).
            if (proximo_livre == 0) proximo_livre = static_cast<EntityId>(scene.capacity() + 1);
            id_efetivo = proximo_livre++;
            const std::vector<int> linhas = linhas_com_id(text, id);
            const std::string linha = linhas.empty() ? std::string("?") : std::to_string(linhas.back());
            ENG_WARN("scene",
                     "id %u repetido na linha %s: entidade '%s' renumerada para id %u",
                     id, linha.c_str(), nome.c_str(), id_efetivo);
            renumerados.emplace_back(id, id_efetivo);
        }
        const EntityId novo = scene.create_with_id(id_efetivo, nome);

        if (e.contains("transform") && e["transform"].is_object()) {
            const oj& tf = e["transform"];
            warn_unknown(tf, kTransformKeys, "transform");
            Transform2D t;
            t.pos = Vec2(to_f32(get_num(tf, "x", 0.0)), to_f32(get_num(tf, "y", 0.0)));
            t.size = Vec2(to_f32(get_num(tf, "w", 32.0)), to_f32(get_num(tf, "h", 32.0)));
            t.rot = to_f32(get_num(tf, "rot", 0.0));
            scene.set_transform(novo, t);
        }

        if (e.contains("sprite") && e["sprite"].is_object()) {
            const oj& sp = e["sprite"];
            warn_unknown(sp, kSpriteKeys, "sprite");
            SpriteComp* c = scene.add_sprite(novo);
            c->tile = static_cast<int>(get_num(sp, "tile", 0.0));
            c->layer = static_cast<int>(get_num(sp, "layer", 0.0));
            c->color = Color{to_f32(get_num(sp, "r", 1.0)), to_f32(get_num(sp, "g", 1.0)),
                             to_f32(get_num(sp, "b", 1.0)), to_f32(get_num(sp, "a", 1.0))};
            c->texture = static_cast<TextureId>(get_num(sp, "texture", 0.0));
        }

        if (e.contains("parent") && e["parent"].is_number()) {
            pais.emplace_back(novo, e["parent"].get<EntityId>());
        }
    }

    // Passo 2: referências (pai), agora que todo id do arquivo já existe.
    for (const auto& [filho, pai] : pais) {
        if (scene.alive(pai)) {
            scene.set_parent(filho, pai);
        } else {
            ENG_WARN("scene", "entidade %u aponta para pai %u inexistente", filho, pai);
        }
    }

    ENG_INFO("scene", "cena carregada: %zu entidades, versao %d%s", scene.count(), version,
             renumerados.empty() ? "" : " (ids repetidos foram renumerados)");
    return true;
}

bool scene_save(const Scene& scene, const std::string& path, std::string* err) {
    const std::string texto = scene_to_json(scene);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        if (err) *err = "nao consegui abrir " + path + " para escrita";
        ENG_ERROR("scene", "nao consegui abrir %s para escrita", path.c_str());
        return false;
    }
    f << texto;
    f.close();
    if (!f) {
        if (err) *err = "falha ao gravar " + path;
        return false;
    }
    ENG_INFO("scene", "cena salva: %s (%zu entidades, %zu bytes)", path.c_str(), scene.count(),
             texto.size());
    return true;
}

bool scene_load(Scene& scene, const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (err) *err = "nao consegui abrir " + path;
        ENG_WARN("scene", "nao consegui abrir %s", path.c_str());
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return scene_from_json(scene, ss.str(), err);
}

}  // namespace eng
