#pragma once
#include "engine/SceneResources.hpp"
#include <optional>
namespace editor {
enum class ResourceKind {
  Folder,
  Scene,
  BlenderScene,
  Model,
  Project,
  BlenderSource,
  Json,
  Prefab,
  Texture,
  Character,
  Sound
};
enum class ResourceFilter {
  All,
  Scenes,
  Models,
  Prefabs,
  Textures,
  Characters,
  Sounds
};
struct ProjectEntry {
  std::filesystem::path relative;
  ResourceKind kind = ResourceKind::Json;
  std::uintmax_t bytes = 0;
  std::string error;
};
struct ResourceDetails {
  std::string name, error;
  std::vector<engine::SceneResource> dependencies;
  std::size_t objects = 0, assets = 0, missing = 0;
};
const char *resourceKindName(ResourceKind kind);
bool opensScene(ResourceKind kind);
// Read-only, bounded catalogue. Paths stored in it are relative to one root;
// scans never follow symlinks or hidden directories and never load GPU
// resources.
class ProjectBrowser {
public:
  void setRoot(const std::filesystem::path &root);
  void refresh(std::size_t limit = 20000);
  bool enter(const std::filesystem::path &relative);
  bool up();
  void home() { folder_.clear(); }
  const std::filesystem::path &root() const { return root_; }
  const std::filesystem::path &folder() const { return folder_; }
  const std::string &warning() const { return warning_; }
  const std::vector<ProjectEntry> &entries() const { return entries_; }
  const ProjectEntry *find(const std::filesystem::path &relative) const;
  // Search spans the whole project; an empty search lists the current folder.
  std::vector<const ProjectEntry *> visible(const std::string &search,
                                            ResourceFilter filter) const;
  ResourceDetails details(const ProjectEntry &entry) const;

private:
  std::filesystem::path root_, folder_;
  std::vector<ProjectEntry> entries_;
  std::string warning_;
};
} // namespace editor
