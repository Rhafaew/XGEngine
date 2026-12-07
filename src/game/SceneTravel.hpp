#pragma once
#include "game/SceneSession.hpp"
#include <future>
namespace game {
// Shared by editor Play and packaged runtime. Scene authorship never changes.
// Only a successful staged load replaces session/renderer/current location.
class SceneTravel {
public:
  struct Timings {
    double readMs=0, graphicsMs=0, collisionMs=0, sessionMs=0, totalMs=0;
  };
  const Timings &lastTransition() const { return timings_; }
  void begin(const engine::SceneDocument &initial,
             const std::filesystem::path &file,
             const std::filesystem::path &root);
  void queue(const engine::BehaviorAction &action);
  bool process(SceneSession &session, bool graphics = true);
  bool go(SceneSession &session, const engine::BehaviorAction &destination,
          bool graphics = true);
  void clear();
  const std::string &error() const { return error_; }
  const std::filesystem::path &current() const { return current_; }
  engine::SceneRenderer *renderer() const { return renderer_.get(); }
  bool loading() const { return pending_.has_value(); }
  void drawHud(int width, int height) const;
  std::map<std::filesystem::path, SceneVisit>
  visits(const SceneSession &session) const;
  std::string sceneKey(const std::filesystem::path &file) const;
  void sceneNames(std::map<std::filesystem::path, std::string> names) {
    names_ = std::move(names);
  }
  void restart(SceneSession &session, const engine::SceneDocument &document,
               const std::filesystem::path &file, bool graphics = true);
  void restore(SceneSession &session, const engine::SceneDocument &document,
               const std::filesystem::path &file,
               std::map<std::filesystem::path, SceneVisit> visits,
               const PlayerProgress &progress, bool graphics = true);

private:
  struct Destination {
    std::filesystem::path target;
    engine::SceneDocument document;
    engine::SceneArrival arrival;
    engine::Scene collisions;
    SceneSession::PreparedMedia media;
    Timings timings;
  };
  static Destination prepare(const engine::BehaviorAction &action, const std::filesystem::path &root);
  bool advance(SceneSession &session, bool graphics, bool synchronous);
  void discard();
  std::future<Destination> worker_;
  std::optional<Destination> destination_;
  std::unique_ptr<engine::SceneRenderer> candidate_;
  std::chrono::steady_clock::time_point started_;
  Timings timings_;
  std::filesystem::path current_, root_;
  std::map<std::filesystem::path, SceneVisit> visits_;
  std::unique_ptr<engine::SceneRenderer> renderer_;
  std::string error_;
  std::optional<engine::BehaviorAction> pending_;
  std::map<std::filesystem::path, std::string> names_;
};
} // namespace game
