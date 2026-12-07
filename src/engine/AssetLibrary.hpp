#pragma once
#include "engine/SceneDocument.hpp"
#include <functional>
namespace engine {
struct LibraryModel {
    std::string id, name, hash;
    std::filesystem::path file;
    BoundingBox bounds{};
    std::uintmax_t bytes = 0;
};
struct ModelImport {
    LibraryModel model;
    bool reused = false, restored = false;
};
// Authoring catalogue, separate from scenes. Runtime scenes retain their existing
// IDs and portable paths and do not depend on this manifest.
class AssetLibrary {
  public:
    static AssetLibrary open(const std::filesystem::path &projectRoot);
    const std::vector<LibraryModel> &models() const { return models_; }
    const LibraryModel *findFile(const std::filesystem::path &file) const;
    // The inspector validates a private snapshot (including GPU mesh validation
    // in the editor). No model is published before inspection succeeds.
    ModelImport importModel(const std::filesystem::path &source,
                            const std::function<BoundingBox(const std::filesystem::path &)> &inspect,
                            const std::string &restoreId = {});
    std::filesystem::path manifest() const { return root_ / ".engine/asset-library.json"; }

  private:
    std::filesystem::path root_;
    std::vector<LibraryModel> models_;
    void validate() const;
    void save() const;
};
std::string modelFileHash(const std::filesystem::path &file);
// Reuses the scene's resource record and creates a distinct object for each call.
std::string addLibraryModel(SceneDocument &scene, const LibraryModel &model);
} // namespace engine
