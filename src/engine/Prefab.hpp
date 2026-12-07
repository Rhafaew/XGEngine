#pragma once
#include "engine/SceneDocument.hpp"
namespace engine {
void validatePrefabLinks(const SceneDocument &scene);
const PrefabInstance *prefabFor(const SceneDocument &scene, const std::string &object);
struct PrefabOverrides {
    std::size_t modified = 0, added = 0, removed = 0;
    std::vector<std::string> properties; // changes on the inspected object
};
// Root placement is deliberately excluded: moving an instance is not an override.
PrefabOverrides prefabOverrides(const SceneDocument &scene, const std::string &root,
                                const std::string &inspected = {});
// Fields on a bound object that can be transferred without remapping resource or node IDs.
std::vector<std::string> prefabFieldChanges(const SceneDocument &scene,const std::string &object);
std::string prefabFieldValue(const SceneObject &object,const std::string &field);
void transferPrefabField(SceneDocument &scene,SceneDocument &source,const std::string &object,
                         const std::string &field,bool publish);
// A prefab is a scene-shaped, static template with one identity group root.
SceneDocument makePrefab(const SceneDocument &scene, const std::vector<std::string> &ids,
                         const std::string &name);
SceneDocument loadPrefab(const std::filesystem::path &file);
std::string instantiatePrefab(SceneDocument &scene, const SceneDocument &prefab,
                              const std::filesystem::path &file, Vector3 position = {});
void updatePrefab(SceneDocument &scene, const std::string &root, const SceneDocument &prefab,
                  bool preserveOverrides, const std::string &revision);
// Prune links when deleting roots; missing children stay recorded as local deletions.
void prunePrefabLinks(SceneDocument &scene);
void detachPrefab(SceneDocument &scene, const std::string &root);
// Convert a linked subtree back to a source template, preserving stable source IDs.
SceneDocument prefabFromInstance(const SceneDocument &scene, const std::string &root,
                                 PrefabInstance *published = nullptr);
} // namespace engine
