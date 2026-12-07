#pragma once
#include "engine/ProjectDocument.hpp"
#include "editor/EditorPersistence.hpp"
#include <cstdint>
#include <memory>
#include <optional>
namespace editor {
struct RecoverySnapshot {
    engine::SceneDocument scene;
    std::filesystem::path scenePath;
    std::optional<engine::ProjectDocument> project;
    bool needsLocation = false;
    std::int64_t time = 0;
    std::optional<FileRevision> sceneRevision, projectRevision;
};
struct RecoveryEntry {
    std::string id, name, project, error;
    std::filesystem::path scenePath;
    std::int64_t time = 0;
};
struct RecoveryList {
    std::vector<RecoveryEntry> entries;
    std::string warning;
};
// One atomic JSON per editor/document session. Original scenes, manifests and
// assets are never written by this store. The lease is released by the OS on crash.
class RecoveryStore {
  public:
    explicit RecoveryStore(std::filesystem::path root, std::string claim = {});
    ~RecoveryStore();
    void write(const RecoverySnapshot &snapshot);
    RecoverySnapshot read() const;
    void discard();
    const std::string &id() const { return id_; }
    std::filesystem::path file() const;
    static RecoveryList scan(const std::filesystem::path &root);
    static void ignore(const std::filesystem::path &root, const std::string &id);

  private:
    struct Lease;
    std::filesystem::path root_;
    std::string id_;
    std::unique_ptr<Lease> lease_;
    void lock();
};
} // namespace editor
