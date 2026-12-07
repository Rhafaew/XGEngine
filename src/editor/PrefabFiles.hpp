#pragma once
#include "editor/EditorPersistence.hpp"
#include <functional>
namespace editor {
using PrefabInspector = std::function<BoundingBox(const std::filesystem::path &)>;
std::filesystem::path createPrefabFile(const std::filesystem::path &projectRoot,
                                       const engine::SceneDocument &prefab, const std::string &name,
                                       const PrefabInspector &inspect = {});
FileRevision publishPrefabFile(const std::filesystem::path &projectRoot, const std::filesystem::path &file,
                               const engine::SceneDocument &prefab, const FileRevision &expected,
                               const PrefabInspector &inspect = {});
} // namespace editor
