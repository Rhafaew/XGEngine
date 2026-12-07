#pragma once
#include "engine/SceneDocument.hpp"
#include <memory>
namespace engine {
enum class ResourceType { Model, Texture, Character, Audio };
struct ResourceReference {
  std::string origin, object;
};
struct SceneResource {
  ResourceType type;
  std::filesystem::path file;
  std::vector<ResourceReference> references;
  bool missing = false;
};
const char *resourceTypeName(ResourceType type);
// One entry per resolved path/type, retaining every referring property.
std::vector<SceneResource> sceneResources(const SceneDocument &scene);
SceneDocument runtimeResourceDocument(SceneDocument scene);
void preflightResources(const SceneDocument &scene);
void copySceneResources(SceneDocument &scene,
                        const std::filesystem::path &folder);
void requireResourceDestination(const std::filesystem::path &file,
                                const std::filesystem::path &root);
// Exclusive import lease; path must already have passed the boundary check.
class ResourceWriteLock {
public:
  explicit ResourceWriteLock(const std::filesystem::path &file);
  ~ResourceWriteLock();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace engine
