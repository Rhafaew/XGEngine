#pragma once
#include "engine/SceneDocument.hpp"
#include <array>
#include <optional>
namespace engine {
enum class ComponentType {
  Transform,
  Model,
  BoxCollider,
  PointLight,
  RigidBody,
  AudioSource,
  Behavior,
  EntryPoint,
  Collectible
};
struct ComponentDescriptor {
  ComponentType type;
  const char *name;
  bool required;
};
const std::array<ComponentDescriptor, 9> &componentCatalog();
bool hasComponent(const SceneObject &object, ComponentType type);
// Transactional authoring operation. Transform is mandatory; a fitted collider
// depends on a model, including a disabled model. Duplicate components refuse.
void addComponent(SceneDocument &scene, const std::string &id,
                  ComponentType type, const std::string &asset = {});
void removeComponent(SceneDocument &scene, const std::string &id,
                     ComponentType type);
std::optional<BoundingBox> localColliderBounds(const SceneDocument &scene,
                                               const SceneObject &object,
                                               bool activeOnly = true);
std::optional<BoundingBox> localEditorBounds(const SceneDocument &scene,
                                             const SceneObject &object);
} // namespace engine
