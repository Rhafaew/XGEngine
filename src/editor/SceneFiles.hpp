#pragma once
#include "engine/ProjectDocument.hpp"
namespace editor {
// Human-readable names are also safe Windows filename components. UTF-8 is preserved.
std::string validSceneName(const std::string &name);
std::filesystem::path namedScenePath(const std::filesystem::path &folder, const std::string &name);
// Rename in the same directory so relative resource links remain valid. Persists
// the current scene and project settings; updates memory only after success.
// Existing destination files (including case-only aliases) are never replaced.
std::filesystem::path renameSceneFile(engine::SceneDocument &scene, const std::filesystem::path &current,
                                      const std::string &name, engine::ProjectDocument *project = nullptr);
} // namespace editor
