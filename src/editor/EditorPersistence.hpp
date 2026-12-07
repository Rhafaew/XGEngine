#pragma once
#include "engine/ProjectDocument.hpp"
#include <memory>
#include <optional>
namespace editor {
bool sameEditorPath(const std::filesystem::path &a, const std::filesystem::path &b);
struct FileRevision {
    bool exists = false;
    std::string hash;
    bool operator==(const FileRevision &other) const { return exists == other.exists && hash == other.hash; }
    bool operator!=(const FileRevision &other) const { return !(*this == other); }
};
FileRevision textRevision(const std::string &text);
FileRevision fileRevision(const std::filesystem::path &file);
// Short exclusive lock for one publication/update. Does not prevent opening a
// project in another editor; stale revisions must still be checked before writing.
class FileLock {
  public:
    explicit FileLock(const std::filesystem::path &file);
    ~FileLock();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
void validateSceneDestination(const std::filesystem::path &target, const engine::SceneDocument &scene,
                              const engine::ProjectDocument *project = nullptr,
                              const std::filesystem::path &recoveryRoot = {});
void requireRevision(const std::filesystem::path &file, const FileRevision &expected);
struct OpenedScene {
    engine::SceneDocument scene;
    std::filesystem::path target;
    FileRevision revision;
};
struct OpenedProject {
    engine::ProjectDocument project;
    FileRevision revision;
};
OpenedScene readSceneForEditing(const std::filesystem::path &file);
OpenedProject readProjectForEditing(const std::filesystem::path &file);

struct PreparedScene {
    engine::SceneDocument scene;
    FileRevision revision;
};
// Stage, reopen and fingerprint before a save/rename can publish any files.
PreparedScene prepareSceneFile(const engine::SceneDocument &scene, const std::filesystem::path &stage);
struct SavedDocuments {
    engine::SceneDocument scene;
    FileRevision sceneRevision, projectRevision;
};
// Prepares both documents, keeps originals as backups and rolls back a failed
// publication. Resources copied for Save As are private to this attempt.
SavedDocuments saveDocuments(const engine::SceneDocument &scene, const std::filesystem::path &target,
                             const engine::ProjectDocument *project, bool portable,
                             const FileRevision &expectedScene,
                             const std::optional<FileRevision> &expectedProject = {});
} // namespace editor
