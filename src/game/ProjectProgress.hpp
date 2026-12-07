#pragma once
#include "engine/ProjectDocument.hpp"
#include "game/SceneTravel.hpp"
namespace game {
struct ProgressScene {
  std::filesystem::path file;
  engine::SceneDocument document;
  std::string signature, legacySignature;
  bool acceptsSignature(const std::string &value) const {
    return value == signature || (!legacySignature.empty() && value == legacySignature);
  }
};
struct ProgressContext {
  std::string projectId, initial;
  std::filesystem::path root;
  std::map<std::string, ProgressScene> scenes;
  std::map<std::filesystem::path, std::string> files;
  void verifyFiles() const;
  static ProgressContext
  create(const engine::SceneDocument &initial,
         const std::filesystem::path &file, const std::filesystem::path &root,
         const engine::ProjectDocument *project = nullptr);
  std::string key(const std::filesystem::path &file) const;
  void bind(SceneSession &session, SceneTravel &travel) const;
};
struct ProjectProgress {
  static constexpr std::size_t maxBytes = 16 * 1024 * 1024;
  std::string projectId, current;
  std::int64_t savedAt = 0;
  PlayerProgress player;
  std::map<std::string, SceneVisit> visits;
  std::map<std::string, std::string> signatures;
};
ProjectProgress captureProgress(const ProgressContext &context,
                                const SceneSession &session,
                                const SceneTravel &travel);
void validateProgress(const ProjectProgress &save,
                      const ProgressContext &context);
void restoreProgress(const ProjectProgress &save,
                     const ProgressContext &context, SceneSession &session,
                     SceneTravel &travel, bool graphics = true);
std::string serializeProgress(const ProjectProgress &save,
                              const ProgressContext &context);
ProjectProgress parseProgress(const std::string &text,
                              const ProgressContext &context);
struct ProgressEntry {
  std::string id, name, scene, error;
  std::int64_t savedAt = 0;
  bool valid = false;
  int items = 0;
};
class ProjectSaveLibrary {
public:
  static std::filesystem::path defaultRoot();
  bool largeLibrary() const;
  ProjectSaveLibrary(std::filesystem::path root, std::string projectId);
  const std::filesystem::path &directory() const { return directory_; }
  std::vector<ProgressEntry> list(const ProgressContext &context) const;
  ProjectProgress load(const std::string &id,
                       const ProgressContext &context) const;
  void save(std::string &id, const ProjectProgress &save,
            const ProgressContext &context) const;
  void remove(const std::string &id) const;

private:
  struct CachedEntry {
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
    std::string context;
    ProgressEntry entry;
  };
  mutable std::mutex cacheMutex_;
  mutable std::map<std::string, CachedEntry> cache_;
  std::filesystem::path root_, directory_;
  void guard() const;
  std::filesystem::path path(const std::string &id) const;
};
} // namespace game
