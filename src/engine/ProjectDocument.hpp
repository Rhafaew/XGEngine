#pragma once
#include "engine/SceneDocument.hpp"
#include "engine/GameControls.hpp"
#include <map>
#include <functional>
namespace engine {
struct ProjectDocument {
    std::string title = "Meu jogo", version = "0.1.0";
    std::filesystem::path file, startScene;
    std::string projectId{};
    // Logical source scene names survive export renaming and package moves.
    std::map<std::string, std::filesystem::path> sceneNames{};
    GameControls controls{};
    std::string identity() const;
    void validate() const;
    void save() const;
    static ProjectDocument load(const std::filesystem::path &file);
};
// Copy a scene and its resources; authoring sources remain external references.
void savePortableScene(const SceneDocument &scene, const std::filesystem::path &target);
ProjectDocument createProject(const std::filesystem::path &folder, const std::string &title);
SceneDocument basicScene(const std::filesystem::path &resourceFolder);
void addBox(SceneDocument &scene, const std::filesystem::path &resourceFolder, bool floor);
bool pathInside(const std::filesystem::path &file, const std::filesystem::path &folder);
// Destination must not exist. Never replaces a previous export or the project.
struct DistributionOptions {
    std::filesystem::path icon;
    // True only for real runtimes; data-only fixtures/legacy exports stay byte-for-byte copies.
    bool windowsMetadata = false;
    std::function<bool()> cancelled;
    std::function<void(float, const std::string &)> progress;
};
void exportProject(const ProjectDocument &project, const std::filesystem::path &runtime,
                   const std::filesystem::path &destination, const DistributionOptions &options = {});
void validateStaticGlb(const std::filesystem::path &file);
} // namespace engine
