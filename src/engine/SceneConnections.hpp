#pragma once
#include "engine/SceneDocument.hpp"
#include <map>
namespace engine {
struct SceneArrival {
  Vector3 position{};
  float yaw = 3.14159265f;
};
std::filesystem::path sceneConnectionPath(const std::filesystem::path &file,
                                          const std::filesystem::path &root);
SceneArrival sceneArrival(const SceneDocument &scene, const std::string &entry);
using ConnectedScenes = std::map<std::filesystem::path, SceneDocument>;
// A bounded, cycle-safe closure of active references. Initial scene can be an
// unsaved in-memory draft; destinations must already be saved within root.
ConnectedScenes connectedScenes(const SceneDocument &initial,
                                const std::filesystem::path &file,
                                const std::filesystem::path &root);
} // namespace engine
