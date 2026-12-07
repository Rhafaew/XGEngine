#pragma once
#include "engine/Scene.hpp"
#include <optional>
#include <string>
#include <vector>
namespace engine {
struct SceneDocument;
struct SceneObject;
struct CollectibleOptions {
  bool enabled = true;
  std::string name = "Item";
  ItemKind kind = ItemKind::Module;
  Color color{205, 183, 128, 255};
  float reach = 2.5f;
  std::string definition{}; // Shared gameplay identity, independent of the placed unit.
};
bool sameCollectible(const std::optional<CollectibleOptions> &a,
                     const std::optional<CollectibleOptions> &b);
void validateCollectibles(const SceneDocument &scene);
std::vector<std::string> collectibleProblems(const SceneDocument &scene,
                                             const std::string &object = {});
void preflightCollectibles(const SceneDocument &scene);
// World distance from camera to the hit, with range from the player's eye and
// occlusion on both sight lines. Shared by E behaviors and pickups.
std::optional<float> interactionDistance(const SceneDocument &scene,
                                         const SceneObject &object,
                                         Matrix world, Camera3D camera,
                                         Vector3 eye, float reach,
                                         const CollisionWorld *physics);
std::string collectibleFocus(const SceneDocument &scene, Camera3D camera,
                             Vector3 eye, const CollisionWorld *physics,
                             float *distance = nullptr);
} // namespace engine
