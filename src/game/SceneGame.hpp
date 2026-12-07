#pragma once
#include "engine/Application.hpp"
#include "game/SceneProgress.hpp"
#include "game/SceneSession.hpp"
#include "game/SceneTravel.hpp"
namespace game {
class SceneGame final : public engine::Game {
public:
  SceneGame(const std::filesystem::path &path, bool interactive,
            const std::filesystem::path &root = {},
            const engine::ProjectDocument *project = nullptr,
            const std::filesystem::path &savesRoot = {});
  ~SceneGame() override;
  void update(float dt) override;
  void draw() const override;
  void togglePhysicsDebug() { session_.togglePhysicsDebug(); }
  bool wantsToQuit() const override { return quit_; }
  const SceneSession &session() const { return session_; }
  void exportPerformance(const std::filesystem::path &file) const { history_.exportCsv(file); }
  const SceneProgress &progress() const { return progress_; }
  void frameMeasured(engine::FrameSample sample) override { history_.record(sample); }

private:
  engine::FrameHistory history_;
  bool performanceOpen_=false;
  engine::SceneDocument document_;
  engine::SceneRenderer renderer_;
  SceneSession session_;
  SceneTravel travel_;
  SceneProgress progress_;
  std::filesystem::path initial_, root_;
  int lookWarmup_ = 3;
  bool interactive_ = true, paused_ = false, quit_ = false, audioPanel_ = false;
};
} // namespace game
