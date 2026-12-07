#pragma once
#include "raylib.h"
#include <array>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
namespace engine {
struct SceneDocument;
struct SceneObject;
class CollisionWorld;
enum class BehaviorEvent { Interact, Enter, Exit };
enum class BehaviorCondition { Always, On, Off };
enum class BehaviorActionType {
  ToggleLight,
  LightOn,
  LightOff,
  PlaySound,
  StopSound,
  ToggleState,
  StateOn,
  StateOff,
  ChangeScene
};
struct BehaviorAction {
  BehaviorActionType type = BehaviorActionType::ToggleLight;
  std::string target; // empty means the event's owner; never an object name
  std::filesystem::path scene{};
  std::string entry{}; // destination object's stable ID, empty = default spawn
};
struct BehaviorRule {
  bool enabled = true;
  BehaviorEvent event = BehaviorEvent::Interact;
  BehaviorCondition condition = BehaviorCondition::Always;
  std::vector<BehaviorAction> actions;
  std::string requiredItem{};
};
struct BehaviorOptions {
  bool enabled = true, interactable = true, initialState = false, once = false;
  bool playerOnly = true;
  std::string prompt = "Interagir";
  float reach = 3, cooldown = .2f;
  std::vector<BehaviorRule> rules;
};
const char *behaviorEventName(BehaviorEvent event);
const char *behaviorActionName(BehaviorActionType type);
void validateBehaviors(
    const SceneDocument &scene); // structure; drafts may have missing targets
std::vector<std::string> behaviorProblems(const SceneDocument &scene,
                                          const std::string &object = {});
void preflightBehaviors(
    const SceneDocument &scene); // required by Play and export
bool sameBehavior(const std::optional<BehaviorOptions> &a,
                  const std::optional<BehaviorOptions> &b);
void remapBehavior(SceneObject &object,
                   const std::unordered_map<std::string, std::string> &ids,
                   bool requireInternal = false);
// No recursive dispatch, scripts, file access or authoring mutation. Event
// conditions all see the state captured before this event's first action.
class BehaviorRuntime {
public:
  struct State {
    bool on = false, used = false;
    std::array<double, 3> ready{};
  };
  struct Snapshot {
    std::map<std::string, State> states;
    double time = 0;
  };
  struct Trace {
    std::string source, target, result;
    BehaviorEvent event;
    size_t rule; // One-based authoring order
    BehaviorCondition condition;
    bool before;
    BehaviorActionType action;
  };
  const std::deque<Trace>& traces() const { return traces_; }
  Snapshot snapshot() const { return {states_, time_}; }
  void restoreSnapshot(const Snapshot &snapshot, const SceneDocument &scene);
  using SoundAction = std::function<void(const std::string &, bool)>;
  using TravelAction = std::function<bool(const BehaviorAction &)>;
  void reset(const SceneDocument &scene);
  void beginFrame(float dt);
  bool dispatch(SceneDocument &scene, const std::string &source,
                BehaviorEvent event, const std::string &actor = "@player",
                const SoundAction &sound = {}, const TravelAction &travel = {},
                const std::function<bool(const std::string &)> &hasItem = {});
  void restoreFrom(const BehaviorRuntime &previous, const SceneDocument &scene);
  bool state(const std::string &id) const;
  std::string focus(const SceneDocument &scene, Camera3D camera, Vector3 eye,
                    const CollisionWorld *physics) const;
  const std::vector<std::string> &log() const { return log_; }

private:
  std::map<std::string, State> states_;
  std::deque<Trace> traces_;
  std::vector<std::string> log_;
  double time_ = 0;
  int events_ = 0, actions_ = 0;
  void record(std::string message);
};
} // namespace engine
