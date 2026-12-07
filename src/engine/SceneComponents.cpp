#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <stdexcept>
namespace engine {
const std::array<ComponentDescriptor, 9> &componentCatalog() {
    static const std::array<ComponentDescriptor, 9> catalog{
        {{ComponentType::Transform, "Transformacao", true},
         {ComponentType::Model, "Modelo", false},
         {ComponentType::BoxCollider, "Colisao", false},
         {ComponentType::PointLight, "Luz pontual", false},
         {ComponentType::RigidBody, "Corpo fisico", false}, {ComponentType::AudioSource,"Fonte sonora",false},
         {ComponentType::Behavior,"Comportamento",false}, {ComponentType::EntryPoint,"Ponto de entrada",false}, {ComponentType::Collectible,"Coletavel",false}}};
    return catalog;
}
bool hasComponent(const SceneObject &o, ComponentType type) {
    switch (type) {
    case ComponentType::Transform:
        return true;
    case ComponentType::Model:
        return !o.asset.empty();
    case ComponentType::BoxCollider:
        return o.collision;
    case ComponentType::PointLight:
        return o.pointLight.has_value();
    case ComponentType::RigidBody:
        return o.rigidBody.has_value();
    case ComponentType::AudioSource: return o.audioSource.has_value();
    case ComponentType::Behavior: return o.behavior.has_value();
    case ComponentType::EntryPoint: return o.entryPoint;
    case ComponentType::Collectible: return o.collectible.has_value();
    }
    throw std::runtime_error("Tipo de componente desconhecido.");
}
namespace {
std::size_t editableIndex(const SceneDocument &scene, const std::string &id) {
    const SceneGraph graph(scene);
    const auto index = graph.index(id);
    for (const auto &child : graph.subtree({id})) {
        const auto i = graph.index(child);
        if (graph.hidden(i) || graph.locked(i))
            throw std::runtime_error("Mostre e desbloqueie a subarvore antes de editar componentes.");
    }
    return index;
}
} // namespace
void addComponent(SceneDocument &scene, const std::string &id, ComponentType type, const std::string &asset) {
    const auto index = editableIndex(scene, id);
    if (hasComponent(scene.objects[index], type))
        throw std::runtime_error("O objeto ja possui esse componente.");
    auto next = scene;
    auto &o = next.objects[index];
    if (type == ComponentType::Model) {
        if (!next.asset(asset))
            throw std::runtime_error("Escolha um modelo registrado na cena antes de adicionar.");
        o.asset = asset;
        o.modelEnabled = true;
        o.assetOverride = true;
    } else if (type == ComponentType::BoxCollider) {
        o.collision = true;
        o.boxCollider = {};
        o.boxCollider.fitModel = !o.asset.empty();
        o.boxCollider.shape = ColliderShape::OrientedBox;
        o.collisionOverride = true;
    }
    if (type == ComponentType::RigidBody) {
        if (!o.collision || o.boxCollider.sensor || o.boxCollider.shape == ColliderShape::StaticMesh)
            throw std::runtime_error(
                "Corpo fisico exige Colisao por caixa solida. Adicione ou ajuste a colisao primeiro.");
        o.rigidBody.emplace();
        o.bodyOverride = true;
        o.boxCollider.shape = ColliderShape::OrientedBox;
        if (o.boxCollider.filter.layer == 0 && o.boxCollider.filter.mask == 255)
            o.boxCollider.filter.layer = 1;
        o.collisionOverride = true;
    }
    if (type == ComponentType::PointLight) {
        o.pointLight.emplace();
        o.lightOverride = true;
    }
    if(type==ComponentType::AudioSource){o.audioSource.emplace();o.audioOverride=true;}
    if(type==ComponentType::Behavior){o.behavior.emplace();o.behaviorOverride=true;}
    if(type==ComponentType::Collectible){o.collectible.emplace();if(!o.name.empty() && o.name.size()<=96 && o.name.find_first_not_of(' ')!=std::string::npos && o.name.find_first_of("\r\n\t")==std::string::npos && o.name.find('\0')==std::string::npos)o.collectible->name=o.name;o.collectibleOverride=true;}
    if(type==ComponentType::EntryPoint){o.entryPoint=true;o.entryOverride=true;}
    o.group = false;
    next.validate();
    scene.objects[index] = o;
}
void removeComponent(SceneDocument &scene, const std::string &id, ComponentType type) {
    const auto index = editableIndex(scene, id);
    const auto &current = scene.objects[index];
    if (type == ComponentType::Transform)
        throw std::runtime_error("Transformacao e obrigatoria para objetos e hierarquia.");
    if (!hasComponent(current, type))
        throw std::runtime_error("Esse componente nao esta presente.");
    auto next = scene;
    auto &o = next.objects[index];
    if (type == ComponentType::Model) {
        if (o.collision && o.boxCollider.fitModel)
            throw std::runtime_error("A colisao depende do modelo. Desmarque Ajustar "
                                     "ao modelo ou remova a colisao primeiro.");
        o.asset.clear();
        o.materialOverride |= !o.materials.empty();
        o.materials.clear();
        o.modelEnabled = true;
        o.assetOverride = true;
    } else if (type == ComponentType::RigidBody) {
        o.rigidBody.reset();
        o.bodyOverride = true;
    } else if(type==ComponentType::AudioSource){o.audioSource.reset();o.audioOverride=true;
    } else if(type==ComponentType::Collectible){o.collectible.reset();o.collectibleOverride=true;
    } else if(type==ComponentType::EntryPoint) {o.entryPoint=false;o.entryOverride=true;
    } else if (type == ComponentType::Behavior) {
        o.behavior.reset();
        o.behaviorOverride = true;
    } else if (type == ComponentType::PointLight) {
        o.pointLight.reset();
        o.lightOverride = true;
    } else {
        if (o.rigidBody)
            throw std::runtime_error("Remova o Corpo fisico antes da Colisao.");
        o.collision = false;
        o.boxCollider = {};
        o.collisionOverride = true;
    }
    o.group = o.asset.empty() && !o.collision && !o.pointLight && !o.audioSource && !o.behavior && !o.entryPoint && !o.collectible;
    next.validate();
    scene.objects[index] = o;
}
std::optional<BoundingBox> localColliderBounds(const SceneDocument &scene, const SceneObject &o,
                                               bool activeOnly) {
    if (!o.collision || (activeOnly && !o.boxCollider.enabled))
        return {};
    if (o.boxCollider.fitModel) {
        const auto *asset = scene.asset(o.asset);
        if (!asset)
            throw std::runtime_error("Colisao ajustada exige componente Modelo.");
        return asset->bounds;
    }
    const auto half = Vector3Scale(o.boxCollider.size, .5f);
    return BoundingBox{Vector3Subtract(o.boxCollider.center, half), Vector3Add(o.boxCollider.center, half)};
}
std::optional<BoundingBox> localEditorBounds(const SceneDocument &scene, const SceneObject &o) {
    auto result = localColliderBounds(scene, o);
    if (o.modelEnabled) {
        if (const auto *asset = scene.asset(o.asset)) {
            if (result) {
                result->min = Vector3Min(result->min, asset->bounds.min);
                result->max = Vector3Max(result->max, asset->bounds.max);
            } else
                result = asset->bounds;
        }
    }
    if (!result && (o.pointLight || o.audioSource || o.behavior || o.entryPoint || o.collectible))
        result = BoundingBox{{-.2f, -.2f, -.2f}, {.2f, .2f, .2f}};
    return result;
}
} // namespace engine
