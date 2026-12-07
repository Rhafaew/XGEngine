#pragma once
#include "game/SceneProgress.hpp"

namespace editor {
// Game-side state for Play. Window focus, cursor capture and input belong to the UI.
class EditorSimulation {
  public:
    void start(const engine::SceneDocument &scene, const std::filesystem::path &sceneFile,
               const engine::ProjectDocument *project, const engine::SceneRenderer &renderer,
               const std::filesystem::path &saves, bool audio);
    void stop();
    void openProgress();
    bool active() const { return active_; }
    game::SceneSession session;
    game::SceneTravel travel;
    game::SceneProgress progress;

  private:
    bool active_ = false;
};
} // namespace editor
