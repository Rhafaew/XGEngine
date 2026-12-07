#include "engine/SceneJsonCoverage.hpp"
#include "engine/DocumentJson.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/GameInterfaceJson.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneLighting.hpp"
#include "engine/SceneMaterials.hpp"
#include "raymath.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <random>
#include <sstream>
#include <unordered_set>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace engine {
namespace {
using Json = nlohmann::json;
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
bool finite(Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
Json vec(Vector3 p) { return Json::array({p.x, p.y, p.z}); }
Vector3 vec(const Json &j) {
    check(j.is_array() && j.size() == 3, "Vetor de cena invalido.");
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}
std::filesystem::path resolve(const std::filesystem::path &base, const std::string &p) {
    if (p.empty())
        return {};
    return std::filesystem::absolute(base / std::filesystem::u8path(p)).lexically_normal();
}
std::string portablePath(const std::filesystem::path &file, const std::filesystem::path &base) {
    if (file.empty())
        return {};
    auto result = file.lexically_relative(base);
    return (result.empty() ? file : result).generic_u8string();
}
Json writeSurface(const MaterialValues &v, const std::filesystem::path &base) {
    Json result{{"color", {v.color.r, v.color.g, v.color.b, v.color.a}},
            {"texture", portablePath(v.texture, base)},
            {"tiling", {v.tiling.x, v.tiling.y}},
            {"roughness", v.roughness},
            {"metallic", v.metallic}};
    if (!v.normalMap.empty()) result["normal_map"] = portablePath(v.normalMap, base);
    if (!v.ormMap.empty()) result["orm_map"] = portablePath(v.ormMap, base);
    return result;
}
MaterialValues readSurface(const Json &j, const std::filesystem::path &base, int version) {
    const auto &color = j.at("color");
    check(color.is_array() && color.size() == 4, "Cor de material invalida.");
    for (const auto &c : color)
        check((jsonInteger(c,0,255,"Canal de cor invalido."), true),
              "Cor de material fora do intervalo.");
    const auto &uv = j.at("tiling");
    check(uv.is_array() && uv.size() == 2, "Repeticao de textura invalida.");
    MaterialValues v;
    v.color = {color[0], color[1], color[2], color[3]};
    v.texture = resolve(base, j.at("texture").get<std::string>());
    if (j.contains("normal_map") || j.contains("orm_map")) {
        check(version >= 17, "Mapas normal e ORM exigem cena v17.");
        v.normalMap = resolve(base, j.value("normal_map", std::string{}));
        v.ormMap = resolve(base, j.value("orm_map", std::string{}));
    }
    v.tiling = {uv[0], uv[1]};
    v.roughness = j.at("roughness");
    v.metallic = j.at("metallic");
    validateMaterialValues(v);
    return v;
}
SceneObject readObject(const Json &o, int version, const std::filesystem::path &base) {
    const Json *transform = &o;
    if (version >= 3) {
        const auto &components = o.at("components");
        check(components.is_object(), "Componentes devem formar um objeto JSON.");
        for (const auto &entry : components.items())
            check(entry.key() == "transform" || entry.key() == "model" || entry.key() == "box_collider" ||
                      (version >= 6 && entry.key() == "point_light") ||
                      (version >= 9 && entry.key() == "rigid_body") || (version >= 12 && entry.key() == "audio_source") || (version >= 13 && entry.key() == "behavior") || (version>=14 && entry.key()=="entry_point") || (version>=15 && entry.key()=="collectible"),
                  "Componente desconhecido; use um editor compativel para nao perder "
                  "dados.");
        transform = &components.at("transform");
    }
    const auto q = transform->at("rotation");
    check(q.is_array() && q.size() == 4, "Quaternion invalido.");
    SceneObject object;
    object.id = o.at("id");
    object.name = o.at("name");
    object.position = vec(transform->at("position"));
    object.scale = vec(transform->at("scale"));
    object.rotation = {q[0], q[1], q[2], q[3]};
    object.transformOverride = o.value("transform_override", false);
    object.assetOverride = o.value("asset_override", false);
    object.collisionOverride = o.value("collision_override", false);
    object.nameOverride = o.value("name_override", false);
    object.local = o.value("local", false);
    if (version < 3) {
        object.asset = o.at("asset");
        object.collision = o.at("collision").get<bool>();
    } else {
        const auto &components = o.at("components");
        if (components.contains("collectible")) {
            const auto &c = components.at("collectible");
            const auto &color = c.at("color");
            check(color.is_array() && color.size() == 4, "Cor de item invalida.");
            for (const auto &v : color) check((jsonInteger(v,0,255,"Canal de cor invalido."), true), "Cor de item fora do intervalo.");
            check(c.at("kind").is_number_integer(), "Tipo de item deve ser inteiro.");
            CollectibleOptions value;
            value.definition=c.value("definition",std::string{});
            value.enabled = c.at("enabled"); value.name = c.at("name");
            value.kind = ItemKind(jsonInteger(c.at("kind"),0,4,"Tipo de item invalido.")); value.reach = c.at("reach");
            value.color = {color[0], color[1], color[2], color[3]};
            object.collectible = value;
        }
        if(components.contains("entry_point")) {check(components.at("entry_point").is_object(),"Ponto de entrada invalido.");object.entryPoint=true;}
        if (components.contains("behavior")) {
            const auto &v=components.at("behavior");
            BehaviorOptions b;
            b.enabled=v.at("enabled"); b.interactable=v.at("interactable");
            b.initialState=v.at("initial_state"); b.once=v.at("once");
            b.playerOnly=v.at("player_only"); b.prompt=v.at("prompt");
            b.reach=v.at("reach"); b.cooldown=v.at("cooldown");
            check(v.at("rules").is_array() && v.at("rules").size()<=8,"Comportamento exige ate oito regras.");
            for(const auto &r:v.at("rules")) {
                check(r.at("event").is_number_integer() && r.at("condition").is_number_integer(),"Evento/condicao devem ser inteiros.");
                BehaviorRule rule; rule.enabled=r.at("enabled"); rule.requiredItem=r.value("required_item",std::string{});
                rule.event=BehaviorEvent(jsonInteger(r.at("event"),0,2,"Evento invalido.")); rule.condition=BehaviorCondition(jsonInteger(r.at("condition"),0,2,"Condicao invalida."));
                check(r.at("actions").is_array() && r.at("actions").size()<=8,"Regra exige ate oito acoes.");
                for(const auto &a:r.at("actions")) {
                    check(a.at("type").is_number_integer(),"Tipo da acao deve ser inteiro.");
                    BehaviorAction action{BehaviorActionType(jsonInteger(a.at("type"),0,8,"Acao invalida.")),a.at("target").get<std::string>()};
                    if(a.contains("scene") || a.contains("entry") || action.type==BehaviorActionType::ChangeScene) {check(version>=14,"Transicoes exigem cena v14.");action.scene=resolve(base,a.at("scene").get<std::string>());action.entry=a.at("entry").get<std::string>();}
                    rule.actions.push_back(std::move(action));
                }
                b.rules.push_back(std::move(rule));
            }
            object.behavior=std::move(b);
        }
        if (components.contains("model")) {
            const auto &model = components.at("model");
            object.asset = model.at("asset").get<std::string>();
            check(!object.asset.empty(), "Componente Modelo exige recurso.");
            object.modelEnabled = model.at("enabled").get<bool>();
            if (model.contains("materials")) {
                check(version >= 5 && model.at("materials").is_array(), "Materiais exigem cena v5.");
                for (const auto &b : model.at("materials")) {
                    MaterialBinding binding{int(jsonInteger(b.at("slot"),0,255,"Parte do material invalida.")), b.at("material"), {}};
                    if (!b.at("override").is_null())
                        binding.overrideValues = readSurface(b.at("override"), base, version);
                    object.materials.push_back(binding);
                }
            }
        }
        if (components.contains("audio_source")) {
            const auto &a=components.at("audio_source");
            object.audioSource=AudioSourceOptions{a.at("enabled"),a.at("looping"),a.at("spatial"),a.at("auto_play"),resolve(base,a.at("file").get<std::string>()),a.at("volume"),a.at("min_distance"),a.at("range")};
            if (a.contains("group")) object.audioSource->group=AudioGroup(jsonInteger(a.at("group"),0,2,"Grupo de fonte sonora invalido."));
        }
        if (components.contains("rigid_body")) {
            const auto &b = components.at("rigid_body");
            RigidBodyOptions r;
            r.enabled = b.at("enabled");
            r.lockRotation = b.at("lock_rotation");
            r.mass = b.at("mass");
            r.gravityScale = b.at("gravity_scale");
            r.friction = b.at("friction");
            r.restitution = b.at("restitution");
            r.linearDamping = b.at("linear_damping");
            r.angularDamping = b.at("angular_damping");
            r.velocity = vec(b.at("velocity"));
            object.rigidBody = r;
        }
        if (components.contains("point_light")) {
            const auto &l = components.at("point_light");
            const auto &c = l.at("color");
            check(c.is_array() && c.size() == 3, "Cor de luz invalida.");
            for (const auto &v : c)
                check((jsonInteger(v,0,255,"Canal de cor invalido."), true),
                      "Cor de luz invalida.");
            object.pointLight =
                PointLightOptions{l.at("enabled"), {c[0], c[1], c[2], 255}, l.at("intensity"), l.at("range")};
        }
        if (components.contains("box_collider")) {
            const auto &box = components.at("box_collider");
            object.collision = true;
            object.boxCollider.enabled = box.at("enabled").get<bool>();
            if(box.contains("surface")) {check(version>=12 && box.at("surface").is_number_integer(),"Superficie sonora exige cena v12.");object.boxCollider.surface=FootSurface(jsonInteger(box.at("surface"),0,2,"Superficie invalida."));}
            object.boxCollider.fitModel = box.at("fit_model").get<bool>();
            object.boxCollider.center = vec(box.at("center"));
            object.boxCollider.size = vec(box.at("size"));
            if (box.contains("sensor") || box.contains("layer") || box.contains("mask")) {
                check(version >= 9, "Gatilhos e camadas exigem cena v9.");
                check((!box.contains("layer") || box.at("layer").is_number_integer()) &&
                          (!box.contains("mask") || box.at("mask").is_number_integer()),
                      "Camada e mascara devem ser inteiras.");
                object.boxCollider.sensor = box.value("sensor", false);
                object.boxCollider.filter.layer = int(jsonInteger(box.value("layer",Json(0)),0,7,"Camada invalida."));
                object.boxCollider.filter.mask = int(jsonInteger(box.value("mask",Json(255)),0,255,"Mascara invalida."));
            }
            if (box.contains("shape")) {
                check(version >= 8, "Formas de colisao exigem cena v8.");
                const auto shape = box.at("shape").get<std::string>();
                check(shape == "world_box" || shape == "oriented_box" || shape == "static_mesh",
                      "Forma de colisao desconhecida.");
                object.boxCollider.shape =
                    shape == "oriented_box"
                        ? ColliderShape::OrientedBox
                        : (shape == "static_mesh" ? ColliderShape::StaticMesh : ColliderShape::WorldBox);
            }
        }
    }
    if (o.contains("editor")) {
        object.editorHidden = o.at("editor").value("hidden", false);
        object.editorLocked = o.at("editor").value("locked", false);
    }
    auto &stored = object;
    stored.parent = o.value("parent", std::string{});
    stored.group = o.value("group", false);
    stored.parentOverride = o.value("parent_override", false);
    stored.materialOverride = o.value("material_override", false);
    stored.lightOverride = o.value("light_override", false);
    stored.bodyOverride = o.value("body_override", false);
    stored.audioOverride = o.value("audio_override",false);
    stored.collectibleOverride=o.value("collectible_override",false);check(version>=15 || !stored.collectibleOverride,"Coletavel exige cena v15.");
    stored.entryOverride=o.value("entry_override",false);check(version>=14 || !stored.entryOverride,"Ponto de entrada exige cena v14.");
    stored.behaviorOverride = o.value("behavior_override",false);
    check(version>=13 || !stored.behaviorOverride,"Ajustes de comportamento exigem cena v13.");
    check(version>=12 || !stored.audioOverride,"Ajustes de audio exigem cena v12.");
    check(version >= 9 || !stored.bodyOverride, "Ajustes de corpo fisico exigem cena v9.");
    check(version >= 6 || !stored.lightOverride, "Luzes exigem cena v6.");
    check(version >= 5 || !stored.materialOverride, "Ajustes de material exigem cena v5.");
    check(version >= 2 || (stored.parent.empty() && !stored.group && !stored.parentOverride),
          "Hierarquia exige cena versao 2; preserve a origem e reexporte com o "
          "editor atual.");
    return object;
}
Json writeObject(const SceneObject &o, const std::filesystem::path &base) {
    Json components{{"transform",
                     {{"position", vec(o.position)},
                      {"rotation", {o.rotation.x, o.rotation.y, o.rotation.z, o.rotation.w}},
                      {"scale", vec(o.scale)}}}};
    if (!o.asset.empty())
        components["model"] = {{"asset", o.asset}, {"enabled", o.modelEnabled}};
    if (!o.materials.empty()) {
        auto &bindings = components["model"]["materials"];
        bindings = Json::array();
        for (const auto &b : o.materials)
            bindings.push_back(
                {{"slot", b.slot},
                 {"material", b.material},
                 {"override", b.overrideValues ? writeSurface(*b.overrideValues, base) : Json(nullptr)}});
    }
    if(o.audioSource) {
        const auto &a=*o.audioSource;
        components["audio_source"]={{"enabled",a.enabled},{"looping",a.looping},{"spatial",a.spatial},{"auto_play",a.autoPlay},{"file",portablePath(a.file,base)},{"volume",a.volume},{"min_distance",a.minDistance},{"range",a.range}};
        if (a.group) components["audio_source"]["group"]=int(*a.group);
    }
    if(o.collectible) {const auto &c=*o.collectible;components["collectible"]={{"enabled",c.enabled},{"name",c.name},{"kind",int(c.kind)},{"color",{c.color.r,c.color.g,c.color.b,c.color.a}},{"reach",c.reach}}; if (!c.definition.empty()) components["collectible"]["definition"]=c.definition;}
    if(o.entryPoint) components["entry_point"]=Json::object();
    if(o.behavior) {
        const auto &b=*o.behavior;
        Json rules=Json::array();
        for(const auto &r:b.rules) {
            Json actions=Json::array();
            for(const auto &a:r.actions) {Json v{{"type",int(a.type)},{"target",a.target}};if(a.type==BehaviorActionType::ChangeScene || !a.scene.empty() || !a.entry.empty()){v["scene"]=portablePath(a.scene,base);v["entry"]=a.entry;}actions.push_back(v);}
            rules.push_back({{"enabled",r.enabled},{"event",int(r.event)},{"condition",int(r.condition)},{"actions",actions}});
            if (!r.requiredItem.empty()) rules.back()["required_item"]=r.requiredItem;
        }
        components["behavior"]={{"enabled",b.enabled},{"interactable",b.interactable},{"initial_state",b.initialState},
          {"once",b.once},{"player_only",b.playerOnly},{"prompt",b.prompt},{"reach",b.reach},{"cooldown",b.cooldown},{"rules",rules}};
    }
    if (o.pointLight) {
        const auto &l = *o.pointLight;
        components["point_light"] = {{"enabled", l.enabled},
                                     {"color", {l.color.r, l.color.g, l.color.b}},
                                     {"intensity", l.intensity},
                                     {"range", l.range}};
    }
    if (o.collision)
        components["box_collider"] = {{"enabled", o.boxCollider.enabled},
                                      {"fit_model", o.boxCollider.fitModel},
                                      {"center", vec(o.boxCollider.center)},
                                      {"size", vec(o.boxCollider.size)}};
    if (o.collision && o.boxCollider.shape != ColliderShape::WorldBox)
        components["box_collider"]["shape"] =
            o.boxCollider.shape == ColliderShape::OrientedBox ? "oriented_box" : "static_mesh";
    if (o.collision &&
        (o.boxCollider.sensor || o.boxCollider.filter.layer != 0 || o.boxCollider.filter.mask != 255)) {
        auto &c = components["box_collider"];
        c["sensor"] = o.boxCollider.sensor;
        c["layer"] = o.boxCollider.filter.layer;
        c["mask"] = o.boxCollider.filter.mask;
    }
    if(o.collision && o.boxCollider.surface!=FootSurface::Stone) components["box_collider"]["surface"]=int(o.boxCollider.surface);
    if (o.rigidBody) {
        const auto &r = *o.rigidBody;
        components["rigid_body"] = {{"enabled", r.enabled},
                                    {"lock_rotation", r.lockRotation},
                                    {"mass", r.mass},
                                    {"gravity_scale", r.gravityScale},
                                    {"friction", r.friction},
                                    {"restitution", r.restitution},
                                    {"linear_damping", r.linearDamping},
                                    {"angular_damping", r.angularDamping},
                                    {"velocity", vec(r.velocity)}};
    }
    Json result{{"id", o.id},
                {"name", o.name},
                {"components", components},
                {"transform_override", o.transformOverride},
                {"asset_override", o.assetOverride},
                {"collision_override", o.collisionOverride},
                {"name_override", o.nameOverride},
                {"local", o.local},
                {"editor", {{"hidden", o.editorHidden}, {"locked", o.editorLocked}}},
                {"parent", o.parent},
                {"group", o.group},
                {"parent_override", o.parentOverride}};
    if (o.materialOverride)
        result["material_override"] = true;
    if (o.lightOverride)
        result["light_override"] = true;
    if (o.bodyOverride)
        result["body_override"] = true;
    if(o.audioOverride)result["audio_override"]=true;
    if(o.behaviorOverride)result["behavior_override"]=true;
    if(o.collectibleOverride)result["collectible_override"]=true;
    if(o.entryOverride)result["entry_override"]=true;
    return result;
}
} // namespace
std::string newSceneId() {
    static thread_local std::mt19937_64 rng(std::random_device{}());
    std::ostringstream s;
    s << std::hex << rng() << rng();
    return s.str();
}
const SceneAsset *SceneDocument::asset(const std::string &id) const {
    const auto a = std::find_if(assets.begin(), assets.end(), [&](const auto &x) { return x.id == id; });
    return a == assets.end() ? nullptr : &*a;
}
const SceneMaterial *SceneDocument::material(const std::string &id) const {
    const auto it =
        std::find_if(materials.begin(), materials.end(), [&](const auto &m) { return m.id == id; });
    return it == materials.end() ? nullptr : &*it;
}
void SceneDocument::validate() const {
    if(interface) {
        validateInterface(*interface);
        for(const auto &screen:interface->screens)for(const auto &element:screen.elements)
            if(element.action==UiAction::TriggerBehavior){
                const auto target=std::find_if(objects.begin(),objects.end(),[&](const auto &object){return object.id==element.target;});
                check(!element.target.empty()&&target!=objects.end()&&target->behavior.has_value(),
                      "O botao da interface deve apontar para um objeto com comportamento valido.");
            }
    }
    check(name.size() < 512 && assets.size() <= 10000 && objects.size() <= 10000 && deleted.size() <= 10000,
          "Cena muito grande.");
    check(finite(spawn) && Vector3Length(spawn) < 100000 && finite(sun) && Vector3Length(sun) > .001f,
          "Ambiente ou inicio invalido.");
    if (lighting)
        validateLighting(*lighting);
    if (character)
        validateCharacterSettings(*character);
    if (terrain) { terrain->validate(); check(prefabId.empty(), "Terreno pertence a cena, nao a um prefab."); }
    if(water) { water->validate();check(prefabId.empty(),"Agua pertence a cena, nao a um prefab."); }
    validateAudio(*this);
    validateBehaviors(*this);
    validateCollectibles(*this);
    int lightCount = 0;
    std::unordered_set<std::string> ids;
    for (const auto &a : assets) {
        check(!a.id.empty() && a.id.size() < 128 && ids.insert(a.id).second,
              "ID de recurso duplicado ou invalido.");
        auto extension = a.file.extension().u8string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        check(extension == ".glb" && a.file.is_absolute(),
              "O recurso precisa ser um GLB com caminho resolvido.");
        check(finite(a.bounds.min) && finite(a.bounds.max) && a.bounds.min.x <= a.bounds.max.x &&
                  a.bounds.min.y <= a.bounds.max.y && a.bounds.min.z <= a.bounds.max.z,
              "Limites de colisao invalidos.");
    }
    ids.clear();
    check(materials.size() <= 10000, "Muitos materiais na cena.");
    for (const auto &m : materials) {
        check(!m.id.empty() && m.id.size() < 128 && ids.insert(m.id).second && !m.name.empty() &&
                  m.name.size() < 128,
              "ID ou nome de material invalido/duplicado.");
        validateMaterialValues(m.values);
    }
    ids.clear();
    for (const auto &o : objects) {
        check(!o.id.empty() && o.id.size() < 128 && ids.insert(o.id).second && o.name.size() < 512 &&
                  o.parent.size() < 128 &&
                  ((o.group && o.asset.empty() && !o.collision && !o.pointLight && !o.audioSource && !o.behavior && !o.entryPoint && !o.collectible) ||
                   (!o.group && (o.asset.empty() || asset(o.asset)))),
              "Objeto possui ID duplicado ou recurso ausente.");
        if (o.pointLight) {
            validatePointLight(*o.pointLight);
            check(++lightCount <= maxPointLights, "Limite de 16 luzes pontuais por cena.");
        }
        check(finite(o.position) && Vector3Length(o.position) < 100000 && finite(o.scale) &&
                  o.scale.x >= .001f && o.scale.y >= .001f && o.scale.z >= .001f &&
                  Vector3Length(o.scale) < 10000,
              "Transformacao de objeto invalida.");
        if (o.collision) {
            const auto &box = o.boxCollider;
            check(box.shape == ColliderShape::WorldBox || box.shape == ColliderShape::OrientedBox ||
                      box.shape == ColliderShape::StaticMesh,
                  "Forma de colisao invalida.");
            check(box.shape != ColliderShape::StaticMesh || (asset(o.asset) && box.fitModel),
                  "Malha estatica exige Modelo e Ajustar ao modelo.");
            check(!box.fitModel || asset(o.asset), "Caixa ajustada exige componente Modelo.");
            check(finite(box.center) && Vector3Length(box.center) < 100000 && finite(box.size) &&
                      box.size.x >= .001f && box.size.y >= .001f && box.size.z >= .001f &&
                      Vector3Length(box.size) < 10000,
                  "Centro ou dimensoes da caixa invalidos.");
        }
        const float length = QuaternionLength(o.rotation);
        check(o.materials.empty() || !o.asset.empty(), "Materiais exigem componente Modelo.");
        std::unordered_set<int> slots;
        for (const auto &b : o.materials) {
            check(b.slot >= 0 && b.slot < 256 && slots.insert(b.slot).second && material(b.material),
                  "Parte de material duplicada, invalida ou recurso ausente.");
            if (b.overrideValues)
                validateMaterialValues(*b.overrideValues);
        }
        check(std::isfinite(length) && std::abs(length - 1) < .001f, "Rotacao de objeto invalida.");
    }
    std::unordered_set<std::string> removed;
    for (const auto &id : deleted)
        check(!id.empty() && id.size() < 128 && removed.insert(id).second && ids.count(id) == 0,
              "Lista de objetos removidos invalida.");
    validatePhysics(*this);
    validatePrefabLinks(*this);
    SceneGraph graph(*this);
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (const auto local = localColliderBounds(*this, objects[i], false)) {
            const auto box = matrixBounds(graph.world(i), *local);
            check(finite(box.min) && finite(box.max) && Vector3Length(box.min) < 2000000 &&
                      Vector3Length(box.max) < 2000000,
                  "Caixa mundial fora dos limites.");
        }
}
SceneDocument SceneDocument::load(const std::filesystem::path &file) {
    return parse(readDocumentText(file,maxFileBytes),file);
}
SceneDocument SceneDocument::parse(const std::string &text, const std::filesystem::path &file) {
    const auto j=parseDocumentJson(text,file.u8string(),maxFileBytes);
    requireDocumentKeys(j,{"version","name","source","blender_file","spawn","sun","background","assets","objects","deleted","materials","lighting","character","terrain","water","audio","interface","prefabs","type","prefab_id"},file.u8string());
    if(j.contains("type"))check(j.at("type")=="first-engine-scene"||j.at("type")=="first-engine-prefab","Tipo de documento nao e uma cena/prefab.");
    if(j.contains("prefab_id"))check(j.value("type",std::string{})=="first-engine-prefab","Identificador de prefab fora de um prefab.");
    const auto version = int(jsonInteger(j.at("version"),1,19,"Versao de cena nao suportada; arquivo preservado."));
    check(version >= 1 && version <= 19, "Versao de cena nao suportada. Abra com uma versao compativel do "
                                        "editor; arquivo preservado.");
    SceneDocument d;
    const auto base = std::filesystem::absolute(file).parent_path();
    d.name = j.at("name").get<std::string>();
    if(j.contains("interface")){check(version>=16,"Interface configuravel exige cena v16.");d.interface=readInterface(j.at("interface"));}
    if(j.contains("audio")) {
        check(version>=12,"Audio exige cena v12.");const auto &a=j.at("audio");SceneAudioSettings v;
        if(a.contains("groups")) {
            const auto &g=a.at("groups");
            requireDocumentKeys(g,{"environment","steps","interactions"},"Grupos de audio");
            v.groups={g.at("environment").get<float>(),g.at("steps").get<float>(),g.at("interactions").get<float>()};
        }
        v.master=a.at("master");check(a.at("terrain_surface").is_number_integer(),"Superficie sonora invalida.");v.terrainSurface=FootSurface(jsonInteger(a.at("terrain_surface"),0,2,"Superficie invalida."));
        check(a.at("cues").is_array()&&a.at("cues").size()==audioCueCount,"Vinculos de sons invalidos.");
        for(int i=0;i<audioCueCount;++i)v.cues[i]={resolve(base,a.at("cues")[i].at("file").get<std::string>()),a.at("cues")[i].at("volume")};d.audio=v;
    }
    d.source = resolve(base, j.value("source", std::string{}));
    d.blender = resolve(base, j.value("blender_file", std::string{}));
    d.spawn = vec(j.at("spawn"));
    d.sun = vec(j.value("sun", Json::array({.4f, 1, .3f})));
    if(j.contains("water")) {
        check(version>=11,"Agua configuravel exige cena v11.");
        const auto &v=j.at("water");SceneWater w;auto &s=w.surface;
        w.enabled=v.at("enabled").get<bool>();s.level=v.at("level");
        check(v.at("center").is_array()&&v.at("center").size()==2&&v.at("size").is_array()&&v.at("size").size()==2,"Limites da agua invalidos.");
        s.center={v.at("center")[0].get<float>(),v.at("center")[1].get<float>()};
        s.size={v.at("size")[0].get<float>(),v.at("size")[1].get<float>()};
        s.floatDepth=v.at("float_depth");s.wadeSpeed=v.at("wade_speed");s.swimSpeed=v.at("swim_speed");s.fastSwimSpeed=v.at("fast_swim_speed");
        const auto color=[](const Json &a){check(a.is_array()&&a.size()==3,"Cor da agua invalida.");for(const auto &c:a)check(c.is_number_integer()&&c>=0&&c<=255,"Canal de cor da agua invalido.");return Color{a[0].get<unsigned char>(),a[1].get<unsigned char>(),a[2].get<unsigned char>(),255};};
        w.shallow=color(v.at("shallow"));w.deep=color(v.at("deep"));w.opacity=v.at("opacity");w.waves=v.at("waves");w.waveSpeed=v.at("wave_speed");w.foam=v.at("foam");
        w.validate();d.water=w;
    }
    if (j.contains("terrain")) {
        check(version >= 10, "Terreno editavel exige cena v10.");
        const auto &v = j.at("terrain");
        check(v.at("cells").is_number_integer(), "Grade do terreno deve ser inteira.");
        auto t = SceneTerrain::flat(int(jsonInteger(v.at("cells"),4,128,"Grade invalida.")),v.at("spacing").get<float>());
        t.origin = vec(v.at("origin"));
        check(v.at("heights").is_array() && v.at("heights").size()==t.heights.size() &&
              v.at("colors").is_array() && v.at("colors").size()==t.colors.size(), "Amostras do terreno invalidas.");
        for(std::size_t i=0;i<t.heights.size();++i) {
            t.heights[i]=v.at("heights").at(i).get<float>();
            t.colors[i]=vec(v.at("colors").at(i));
        }
        t.validate(); d.terrain=std::move(t);
    }
    if (j.contains("character")) {
        check(version >= 7, "Personagem editavel exige cena v7.");
        const auto &c = j.at("character");
        CharacterSettings s;
        s.model = resolve(base, c.at("model").get<std::string>());
        s.height = c.at("height");
        s.yaw = c.at("yaw");
        s.groundOffset = c.at("ground_offset");
        s.transition = c.at("transition");
        s.walkSpeed = c.at("walk_speed");
        s.runSpeed = c.at("run_speed");
        s.footIK = c.at("foot_ik");
        s.jumpTakeoff = c.at("jump_takeoff");
        s.jumpApex = c.at("jump_apex");
        s.jumpLanding = c.at("jump_landing");
        const auto &states = c.at("states");
        check(states.is_array() && states.size() == characterStateCount, "Estados de personagem invalidos.");
        for (int n = 0; n < characterStateCount; ++n)
            s.states[n] = {states[n].at("clip"), states[n].at("rate")};
        d.character = s;
    }
    if (j.contains("lighting")) {
        check(version >= 6, "Iluminacao exige cena v6.");
        const auto &l = j.at("lighting");
        const auto color = [&](const char *key) {
            const auto &c = l.at(key);
            check(c.is_array() && c.size() == 3, "Cor de luz invalida.");
            for (const auto &v : c)
                check((jsonInteger(v,0,255,"Canal de cor invalido."), true),
                      "Cor de luz invalida.");
            return Color{c[0], c[1], c[2], 255};
        };
        d.lighting =
            SceneLighting{l.at("sun_enabled"),     color("sun_color"),        color("ambient_color"),
                          l.at("sun_intensity"),   l.at("ambient_intensity"), int(jsonInteger(l.at("shadow_quality"),0,3,"Qualidade da sombra invalida.")),
                          l.at("shadow_distance"), l.at("shadow_bias"),       l.at("shadow_normal_bias"),
                          l.at("shadow_strength")};
    }
    const auto bg = j.at("background");
    check(bg.is_array() && bg.size() == 3, "Cor de fundo invalida.");
    for (const auto &c : bg)
        check((jsonInteger(c,0,255,"Canal de cor invalido."), true),
              "Cor de fundo fora do intervalo.");
    d.background = {bg[0].get<unsigned char>(), bg[1].get<unsigned char>(), bg[2].get<unsigned char>(), 255};
    check(j.at("assets").is_array() && j.at("objects").is_array(), "Listas de cena invalidas.");
    for (const auto &a : j.at("assets"))
        d.assets.push_back({a.at("id"),
                            resolve(base, a.at("file").get<std::string>()),
                            {vec(a.at("min")), vec(a.at("max"))}});
    for (const auto &o : j.at("objects"))
        d.objects.push_back(readObject(o, version, base));
    if (j.contains("materials")) {
        check(version >= 5 && j.at("materials").is_array(), "Materiais exigem cena v5 ou posterior.");
        for (const auto &m : j.at("materials"))
            d.materials.push_back({m.at("id"), m.at("name"), readSurface(m.at("values"), base, version)});
    }
    if (j.value("type", std::string{}) == "first-engine-prefab") {
        d.prefabId = j.at("prefab_id").get<std::string>();
        check(!d.prefabId.empty(), "Prefab sem identificador.");
    }
    if (j.contains("prefabs")) {
        check(version >= 4 && j.at("prefabs").is_array(), "Vinculos de prefab exigem cena v4/v5.");
        for (const auto &p : j.at("prefabs")) {
            PrefabInstance instance;
            instance.file = resolve(base, p.at("file").get<std::string>());
            instance.resource = p.at("resource");
            instance.root = p.at("root");
            instance.revision = p.at("revision");
            check(p.at("bindings").is_array(), "Vinculos de objeto invalidos.");
            for (const auto &binding : p.at("bindings"))
                instance.bindings.push_back(
                    {binding.at("object"), readObject(binding.at("base"), version, base)});
            d.prefabs.push_back(std::move(instance));
        }
    }
    d.deleted = j.value("deleted", std::vector<std::string>{});
    d.validate();
    verifySceneJsonCoverage(j,Json::parse(d.serialize(file)),file.u8string());
    return d;
}
std::string SceneDocument::serialize(const std::filesystem::path &file) const {
    validate();
    const auto path = std::filesystem::absolute(file), base = path.parent_path();
    Json j{{"version", prefabs.empty() ? 3 : 4},
           {"name", name},
           {"source", portablePath(source, base)},
           {"blender_file", portablePath(blender, base)},
           {"spawn", vec(spawn)},
           {"sun", vec(sun)},
           {"background", {background.r, background.g, background.b}},
           {"assets", Json::array()},
           {"objects", Json::array()},
           {"deleted", deleted}};
    const bool materialBases = std::any_of(prefabs.begin(), prefabs.end(), [](const auto &p) {
        return std::any_of(p.bindings.begin(), p.bindings.end(),
                           [](const auto &b) { return b.base.materialOverride; });
    });
    if (!materials.empty() || materialBases ||
        std::any_of(objects.begin(), objects.end(), [](const auto &o) { return o.materialOverride; })) {
        j["version"] = 5;
        j["materials"] = Json::array();
        for (const auto &m : materials)
            j["materials"].push_back(
                {{"id", m.id}, {"name", m.name}, {"values", writeSurface(m.values, base)}});
    }
    for (const auto &a : assets)
        j["assets"].push_back({{"id", a.id},
                               {"file", portablePath(a.file, base)},
                               {"min", vec(a.bounds.min)},
                               {"max", vec(a.bounds.max)}});
    const auto hasLight = [](const SceneObject &o) { return o.pointLight.has_value() || o.lightOverride; };
    bool lightBases = false;
    for (const auto &p : prefabs)
        for (const auto &b : p.bindings)
            lightBases |= hasLight(b.base);
    if (lighting || lightBases || std::any_of(objects.begin(), objects.end(), hasLight))
        j["version"] = 6;
    if (lighting) {
        const auto &l = *lighting;
        j["lighting"] = {{"sun_enabled", l.sunEnabled},
                         {"sun_color", {l.sunColor.r, l.sunColor.g, l.sunColor.b}},
                         {"ambient_color", {l.ambientColor.r, l.ambientColor.g, l.ambientColor.b}},
                         {"sun_intensity", l.sunIntensity},
                         {"ambient_intensity", l.ambientIntensity},
                         {"shadow_quality", l.shadowQuality},
                         {"shadow_distance", l.shadowDistance},
                         {"shadow_bias", l.shadowBias},
                         {"shadow_normal_bias", l.shadowNormalBias},
                         {"shadow_strength", l.shadowStrength}};
    }
    for (const auto &o : objects)
        j["objects"].push_back(writeObject(o, base));
    if (character) {
        j["version"] = 7;
        const auto &s = *character;
        Json states = Json::array();
        for (const auto &b : s.states)
            states.push_back({{"clip", b.clip}, {"rate", b.rate}});
        j["character"] = {{"model", portablePath(s.model, base)},
                          {"height", s.height},
                          {"yaw", s.yaw},
                          {"ground_offset", s.groundOffset},
                          {"transition", s.transition},
                          {"walk_speed", s.walkSpeed},
                          {"run_speed", s.runSpeed},
                          {"foot_ik", s.footIK},
                          {"jump_takeoff", s.jumpTakeoff},
                          {"jump_apex", s.jumpApex},
                          {"jump_landing", s.jumpLanding},
                          {"states", states}};
    }
    if (!prefabId.empty()) {
        j["type"] = "first-engine-prefab";
        j["prefab_id"] = prefabId;
    }
    if (!prefabs.empty()) {
        j["prefabs"] = Json::array();
        for (const auto &instance : prefabs) {
            Json links = Json::array();
            for (const auto &binding : instance.bindings)
                links.push_back({{"object", binding.object}, {"base", writeObject(binding.base, base)}});
            j["prefabs"].push_back({{"file", portablePath(instance.file, base)},
                                    {"resource", instance.resource},
                                    {"root", instance.root},
                                    {"revision", instance.revision},
                                    {"bindings", links}});
        }
    }
    const auto modern = [](const SceneObject &o) {
        return o.collision && o.boxCollider.shape != ColliderShape::WorldBox;
    };
    bool v8 = std::any_of(objects.begin(), objects.end(), modern);
    for (const auto &instance : prefabs)
        for (const auto &binding : instance.bindings)
            v8 |= modern(binding.base);
    if (v8)
        j["version"] = 8;
    const auto hasPhysics = [](const SceneObject &o) {
        return o.rigidBody.has_value() || o.bodyOverride ||
               (o.collision && (o.boxCollider.sensor || o.boxCollider.filter.layer != 0 ||
                                o.boxCollider.filter.mask != 255));
    };
    bool v9 = std::any_of(objects.begin(), objects.end(), hasPhysics);
    for (const auto &instance : prefabs)
        for (const auto &b : instance.bindings)
            v9 |= hasPhysics(b.base);
    if (v9)
        j["version"] = 9;
    if (terrain) {
        j["version"]=10;
        Json colors=Json::array();
        for(const auto &c:terrain->colors)colors.push_back(vec(c));
        j["terrain"]={{"cells",terrain->cells},{"spacing",terrain->spacing},{"origin",vec(terrain->origin)},
                      {"heights",terrain->heights},{"colors",std::move(colors)}};
    }
    if(water) {
        j["version"]=11;const auto &w=*water;const auto &s=w.surface;
        j["water"]={{"enabled",w.enabled},{"level",s.level},{"center",{s.center.x,s.center.y}},{"size",{s.size.x,s.size.y}},
                    {"float_depth",s.floatDepth},{"wade_speed",s.wadeSpeed},{"swim_speed",s.swimSpeed},{"fast_swim_speed",s.fastSwimSpeed},
                    {"shallow",{w.shallow.r,w.shallow.g,w.shallow.b}},{"deep",{w.deep.r,w.deep.g,w.deep.b}},
                    {"opacity",w.opacity},{"waves",w.waves},{"wave_speed",w.waveSpeed},{"foam",w.foam}};
    }
    const auto hasAudio=[](const SceneObject &o){return o.audioSource.has_value()||o.audioOverride||(o.collision&&o.boxCollider.surface!=FootSurface::Stone);};
    bool audioBases=false;for(const auto &p:prefabs)for(const auto &b:p.bindings)audioBases|=hasAudio(b.base);
    if(audio||audioBases||std::any_of(objects.begin(),objects.end(),hasAudio))j["version"]=12;
    const auto hasBehavior=[](const SceneObject &o){return o.behavior.has_value()||o.behaviorOverride;};
    bool behaviorBases=false;for(const auto &p:prefabs)for(const auto &b:p.bindings)behaviorBases|=hasBehavior(b.base);
    if(behaviorBases||std::any_of(objects.begin(),objects.end(),hasBehavior))j["version"]=13;
    const auto hasTravel=[](const SceneObject &o){if(o.entryPoint||o.entryOverride)return true;if(o.behavior)for(const auto &r:o.behavior->rules)for(const auto &a:r.actions)if(a.type==BehaviorActionType::ChangeScene||!a.scene.empty()||!a.entry.empty())return true;return false;};
    bool travelBases=false;for(const auto &p:prefabs)for(const auto &b:p.bindings)travelBases|=hasTravel(b.base);
    if(travelBases||std::any_of(objects.begin(),objects.end(),hasTravel))j["version"]=14;
    const auto hasCollectible=[](const SceneObject &o){return o.collectible.has_value()||o.collectibleOverride;};
    bool collectibleBases=false;for(const auto &p:prefabs)for(const auto &b:p.bindings)collectibleBases|=hasCollectible(b.base);
    if(collectibleBases||std::any_of(objects.begin(),objects.end(),hasCollectible))j["version"]=15;
    if(audio) {
        Json cues=Json::array();for(const auto &c:audio->cues)cues.push_back({{"file",portablePath(c.file,base)},{"volume",c.volume}});
        j["audio"]={{"master",audio->master},{"terrain_surface",int(audio->terrainSurface)},{"cues",cues},{"groups",{{"environment",audio->groups[0]},{"steps",audio->groups[1]},{"interactions",audio->groups[2]}}}};
    }
    if(interface){j["version"]=19;j["interface"]=interfaceJson(*interface);}
    if (usesDetailMaps(*this)) j["version"] = std::max(j.value("version",1),17);
    auto text = j.dump(2) + '\n';
    check(text.size() <= maxFileBytes,
          "A cena excede 16 MiB. Reduza os objetos ou divida o conteudo em cenas "
          "menores. "
          "A edicao em memoria e os arquivos anteriores foram preservados.");
    return text;
}
void SceneDocument::save(const std::filesystem::path &file) const {
    atomicWriteText(file,serialize(file),maxFileBytes);
}
SceneDocument SceneDocument::reimport(const SceneDocument &incoming) const {
    incoming.validate();
    SceneDocument catalogue;
    catalogue.materials = materials;
    auto remapped = incoming;
    mergeMaterials(catalogue, remapped);
    SceneDocument result = std::move(remapped);
    result.materials = std::move(catalogue.materials);
    result.source = source;
    result.name = name;
    result.spawn = spawn;
    result.sun = sun;
    result.background = background;
    result.lighting = lighting;
    result.character = character;
    result.terrain = terrain;
    result.water = water;
    result.audio = audio;
    result.interface = interface;
    result.deleted = deleted;
    result.prefabs = prefabs;
    for (auto &object : result.objects) {
        const auto old =
            std::find_if(objects.begin(), objects.end(), [&](const auto &o) { return o.id == object.id; });
        if (old == objects.end())
            continue;
        object.editorHidden = old->editorHidden;
        object.editorLocked = old->editorLocked;
        if (old->parentOverride) {
            object.parent = old->parent;
            object.parentOverride = true;
            object.position = old->position;
            object.rotation = old->rotation;
            object.scale = old->scale;
        }
        if (old->transformOverride) {
            object.position = old->position;
            object.rotation = old->rotation;
            object.scale = old->scale;
            object.transformOverride = true;
        }
        if (old->collisionOverride) {
            object.collision = old->collision;
            object.boxCollider = old->boxCollider;
            object.collisionOverride = true;
        }
        if (old->nameOverride) {
            object.name = old->name;
            object.nameOverride = true;
        }
        if (old->assetOverride) {
            object.asset = old->asset;
            object.modelEnabled = old->modelEnabled;
            object.assetOverride = true;
        }
        if (old->materialOverride) {
            object.materials = old->materials;
            object.materialOverride = true;
        }
        if (old->bodyOverride) {
            object.rigidBody = old->rigidBody;
            object.bodyOverride = true;
        }
        if (old->lightOverride) {
            object.pointLight = old->pointLight;
            object.lightOverride = true;
        }
        if(old->audioOverride){object.audioSource=old->audioSource;object.audioOverride=true;}
        if(old->behaviorOverride){object.behavior=old->behavior;object.behaviorOverride=true;}
        if(old->collectibleOverride){object.collectible=old->collectible;object.collectibleOverride=true;}
        if(old->entryOverride){object.entryPoint=old->entryPoint;object.entryOverride=true;}
        object.group = object.asset.empty() && !object.collision && !object.pointLight && !object.audioSource && !object.behavior && !object.entryPoint && !object.collectible;
    }
    for (const auto &old : objects) {
        if (old.local && std::none_of(result.objects.begin(), result.objects.end(),
                                      [&](const auto &o) { return o.id == old.id; }))
            result.objects.push_back(old);
    }
    result.objects.erase(std::remove_if(result.objects.begin(), result.objects.end(),
                                        [&](const auto &o) {
                                            return std::find(deleted.begin(), deleted.end(), o.id) !=
                                                   deleted.end();
                                        }),
                         result.objects.end());
    for (const auto &old : assets)
        if (!result.asset(old.id))
            result.assets.push_back(old);
    // If a source parent disappears, keep its transform as an empty local node.
    // Locally parented children retain their pose instead of silently jumping.
    std::unordered_set<std::string> present;
    for (const auto &o : result.objects)
        present.insert(o.id);
    for (std::size_t i = 0; i < result.objects.size(); ++i) {
        const auto parent = result.objects[i].parent;
        if (parent.empty() || present.count(parent))
            continue;
        const auto old =
            std::find_if(objects.begin(), objects.end(), [&](const auto &o) { return o.id == parent; });
        check(old != objects.end(), "Pai ausente durante a reimportacao.");
        auto proxy = *old;
        proxy.group = true;
        proxy.asset.clear();
        proxy.materials.clear();
        proxy.collision = false;
        proxy.pointLight.reset();
        proxy.audioSource.reset();
        proxy.behavior.reset();
        proxy.behaviorOverride=false;
        proxy.collectible.reset();proxy.collectibleOverride=false;
        proxy.entryPoint=false;proxy.entryOverride=false;
        proxy.rigidBody.reset();
        proxy.local = true;
        proxy.parentOverride = true;
        auto proxyName = old->name;
        if (proxyName.size() > 400) {
            std::size_t length = 400;
            while (length && (static_cast<unsigned char>(proxyName[length]) & 0xc0) == 0x80)
                --length;
            proxyName.resize(length);
        }
        proxy.name = "Pai preservado: " + proxyName;
        result.objects.push_back(proxy);
        present.insert(parent);
        result.deleted.erase(std::remove(result.deleted.begin(), result.deleted.end(), parent),
                             result.deleted.end());
    }
    result.validate();
    return result;
}
Scene sceneCollisions(const SceneDocument &document, bool buildWorld) {
    document.validate();
    Scene scene;
    const SceneGraph graph(document);
    for (std::size_t i = 0; i < document.objects.size(); ++i) {
        const auto &object = document.objects[i];
        if (!object.boxCollider.sensor)
            if (const auto bounds = localColliderBounds(document, object))
                scene.solids.push_back({matrixBounds(graph.world(i), *bounds), GRAY, false, false});
    }
    if (buildWorld) scene.collisionWorld = buildCollisionWorld(document);
    return scene;
}
Matrix objectMatrix(const SceneObject &o) {
    return MatrixMultiply(
        MatrixMultiply(MatrixScale(o.scale.x, o.scale.y, o.scale.z), QuaternionToMatrix(o.rotation)),
        MatrixTranslate(o.position.x, o.position.y, o.position.z));
}
BoundingBox objectBounds(const SceneObject &o, const BoundingBox &b) {
    return matrixBounds(objectMatrix(o), b);
}
} // namespace engine
