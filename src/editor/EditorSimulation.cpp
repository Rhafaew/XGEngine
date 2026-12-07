#include "editor/EditorSimulation.hpp"

namespace editor {
void EditorSimulation::start(const engine::SceneDocument &scene, const std::filesystem::path &sceneFile,
                             const engine::ProjectDocument *project, const engine::SceneRenderer &renderer,
                             const std::filesystem::path &saves, bool audio) {
    const auto root = project ? project->file.parent_path() : sceneFile.parent_path();
    auto context = game::ProgressContext::create(scene, sceneFile, root, project);
    try {
        travel.begin(scene, sceneFile, root);
        session.reset(scene, renderer.collisions(scene));
        progress.initialize(std::move(context), saves, session, travel, true);
        session.enableAudio(audio);
        active_ = true;
    } catch (...) {
        stop();
        throw;
    }
}
void EditorSimulation::stop() {
    active_ = false;
    progress.close();
    session.clear();
    travel.clear();
}
void EditorSimulation::openProgress() {
    if (session.inventoryOpen())
        session.toggleInventory();
    if (!progress.visible())
        progress.open(session.interface());
    session.pauseAudio(true);
}
} // namespace editor
