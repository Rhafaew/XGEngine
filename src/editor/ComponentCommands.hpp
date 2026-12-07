#pragma once
#include "engine/Prefab.hpp"
#include "engine/SceneComponents.hpp"
namespace editor {
inline const char *componentAddRestriction(const engine::SceneDocument &scene,const engine::SceneObject &object,
                                           engine::ComponentType type,bool linkedRoot) {
    if(linkedRoot) return "Raiz de prefab vinculada: edite os filhos ou desvincule.";
    if(engine::hasComponent(object,type)) return "O objeto ja possui esse componente.";
    if(type==engine::ComponentType::Model && scene.assets.empty()) return "Adicione um modelo a cena primeiro.";
    if(type==engine::ComponentType::RigidBody && (!object.collision || object.boxCollider.sensor ||
       object.boxCollider.shape==engine::ColliderShape::StaticMesh)) return "Corpo fisico exige colisao por caixa solida.";
    return nullptr;
}
inline void addEditorComponent(engine::SceneDocument &scene,const std::string &id,engine::ComponentType type) {
    engine::addComponent(scene,id,type,scene.assets.empty() ? "" : scene.assets.front().id);
}
}
