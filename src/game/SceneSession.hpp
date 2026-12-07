#pragma once
#include "engine/CharacterController.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/PlayerCamera.hpp"
#include "engine/SceneConnections.hpp"
#include "engine/SceneRenderer.hpp"
#include "game/CharacterPlayer.hpp"
#include "game/ExplorerAnimator.hpp"
#include "game/ExplorerModel.hpp"
#include "game/InventoryView.hpp"
#include "game/MovementTuning.hpp"
#include "engine/GameControls.hpp"
#include <set>
namespace game {
struct SceneVisit {
  engine::BehaviorRuntime behaviors;
  std::map<std::string, bool> lights, loops;
  std::set<std::string> collected;
  std::map<std::string, engine::PhysicsBodyState> bodies;
  float elapsed = 0;
};
struct PlayerProgress {
  engine::CharacterState player;
  engine::PlayerCameraState camera;
  Vector3 forward{0, 0, -1};
  float volume = .7f;
  std::vector<std::optional<InventoryItem>> slots =
      std::vector<std::optional<InventoryItem>>(16);
};
class SceneSession {
public:
  SceneSession();
  engine::GameControls controls;
  struct PreparedMedia {
    engine::AudioBank audio;
    std::string characterHash;
  };
  static PreparedMedia prepareMedia(const engine::SceneDocument &document);
  void reset(const engine::SceneDocument &document,
             const engine::Scene &collisions,
             const engine::SceneArrival *arrival = nullptr,
             const SceneVisit *visit = nullptr,
             const PlayerProgress *progress = nullptr, PreparedMedia *media = nullptr);
  PlayerProgress progress() const;
  void sceneKey(std::string key) { sceneKey_ = std::move(key); }
  void update(float dt, engine::MovementInput input, Vector2 look = {},
              float zoom = 0, bool toggle = false, bool interact = false);
  Camera3D camera() const;
  void draw(Shader shader, bool shadowPass = false) const;
  struct Locomotion {
    Vector3 velocity{};
    bool grounded=false, swimming=false, ik=true;
    int state=0;
    std::string clip;
    float phase=0;
    int clipContacts=0;
    unsigned stepSounds=0; // Cumulative step voices submitted in this scene.
    struct Foot { Vector3 ankle{}; bool contact=false; float horizontalSpeed=-1; };
    std::array<Foot,2> feet{}; // Right, left in both rigs.
  };
  Locomotion locomotion() const;
  float elapsed() const { return elapsed_; }
  engine::WaterState waterState() const { return player_.waterState(); }
  Vector3 position() const { return player_.position(); }
  const engine::SceneDocument &renderDocument() const { return runtime_; }
  const engine::CollisionWorld *physics() const { return physics_.get(); }
  void clear();
  void enableAudio(bool enabled);
  void pauseAudio(bool paused);
  void audioVolume(float value) { audioMixer_.master(value); }
  void soloAudioGroup(std::optional<engine::AudioGroup> group) { audioMixer_.solo(group); }
  float audioVolume() const { return audioMixer_.master(); }
  const std::string &audioError() const { return audioError_; }
  std::size_t audioVoices() const { return audioMixer_.active(); }
  void togglePhysicsDebug() { physicsDebug_ = !physicsDebug_; }
  bool physicsDebug() const { return physicsDebug_; }
  void drawPlayerCollider() const;
  std::size_t audioBytes() const { std::size_t n=0;for(const auto &c:audioBank_)n+=c.second->samples.size()*sizeof(std::int16_t);return n; }
  struct Timings { double loadMs=0, physicsMs=0, animationMs=0, updateMs=0; };
  const Timings &timings() const { return timings_; }
  void drawPhysicsDebug(int width, int height) const;
  void toggleBehaviorDebug();
  void browseBehaviorDebug(int objectStep, int historyStep);
  void drawBehaviorHud(int width, int height) const;
  const engine::BehaviorRuntime &behaviors() const { return behaviors_; }
  const std::string &interactionTarget() const { return interactionTarget_; }
  bool triggerUiBehavior(const std::string &objectId);
  SceneVisit visit() const;
  const Inventory &inventory() const { return inventory_; }
  const engine::GameInterface &interface() const { return runtime_.interface ? *runtime_.interface : engine::defaultInterface(); }
  engine::HudData hudData() const;
  void inventoryKey(int dx, int dy, bool enter) { if(inventoryOpen_)inventoryView_.key(dx,dy,enter,inventory_); }
  bool inventoryOpen() const { return inventoryOpen_; }
  void toggleInventory() {
    inventoryOpen_ = !inventoryOpen_;
    activeUiScreen_.clear();
    if(inventoryOpen_)for(const auto &screen:interface().screens)if(screen.trigger==engine::UiScreenTrigger::Inventory){activeUiScreen_=screen.id;break;}
    inventoryView_.reset();
  }
  void inventoryClick(Vector2 mouse, Vector2 size) {
    if (!inventoryOpen_)return;
    const engine::UiCanvasScreen *screen=nullptr;
    for(const auto &candidate:interface().screens)if(candidate.id==activeUiScreen_){screen=&candidate;break;}
    if(screen){
      for(auto it=screen->elements.rbegin();it!=screen->elements.rend();++it){const auto &e=*it;if(!e.visible||(e.kind!=engine::UiElementKind::Button&&e.kind!=engine::UiElementKind::Slot))continue;const auto r=engine::uiWidgetViewportBounds(e.layout,size);if(!CheckCollisionPointRec(mouse,r))continue;
        if(e.kind==engine::UiElementKind::Slot)inventoryView_.clickSlot(e.slotIndex,inventory_);
        switch(e.action){
        case engine::UiAction::OpenScreen:activeUiScreen_=e.target;break;
        case engine::UiAction::CloseScreen:inventoryOpen_=false;activeUiScreen_.clear();inventoryView_.reset();break;
        case engine::UiAction::TriggerBehavior:triggerUiBehavior(e.target);break;
        case engine::UiAction::Quit:inventoryOpen_=false;activeUiScreen_.clear();break;
        default:break;
        }return;
      }
      return;
    }
    inventoryView_.click(mouse, inventory_, size, &interface());
  }
  void drawInventory(int width, int height, Vector2 mouse) const;
  void rejectTravel();
  engine::PlayerCameraState cameraState() const { return camera_.state(); }
  std::optional<engine::BehaviorAction> takeTravelRequest();

private:
  Timings timings_;
  Inventory inventory_{16};
  std::string sceneKey_;
  std::string activeUiScreen_;
  InventoryView inventoryView_;
  mutable std::unique_ptr<UiTheme> inventoryTheme_;
  bool inventoryOpen_ = false, pickupFocus_ = false;
  std::set<std::string> collected_;
  std::string pickupMessage_;
  float pickupMessageTime_ = 0;
  void collectFocused();
  void refreshSolids();
  std::optional<engine::BehaviorAction> travelRequest_;
  float travelGrace_ = 0;
  std::optional<engine::BehaviorRuntime> travelRollback_;
  bool requestTravel(const engine::BehaviorAction &action);
  engine::BehaviorRuntime behaviors_;
  std::string interactionTarget_;
  bool behaviorDebug_ = false;
  std::string debugSource_;
  size_t debugOffset_=0;
  void triggerBehaviors();
  void behaviorSound(const std::string &id, bool play);
  engine::AudioBank audioBank_;
  engine::AudioMixer audioMixer_;
  std::unique_ptr<engine::AudioOutput> audioOutput_;
  engine::ActionAudio actionAudio_;
  unsigned stepSerial_ = 0;
  std::map<std::string, std::uint64_t> audioSources_;
  std::string audioError_;
  bool audioEnabled_ = false;
  void updateAudio(float dt);
  engine::Scene scene_;
  engine::SceneDocument runtime_;
  std::shared_ptr<engine::CollisionWorld> physics_;
  bool physicsDebug_ = false;
  Vector3 spawn_{}, forward_{0, 0, -1};
  engine::CharacterController player_{explorationMovement()};
  engine::PlayerCamera camera_;
  ExplorerAnimator animator_;
  ExplorerModel model_;
  std::unique_ptr<CharacterPlayer> character_;
  std::string characterHash_;
  mutable bool modelPrepared_ = false;
  Vector3 animationVelocity_{};
  std::array<Vector3,2> previousAnkles_{};
  std::array<bool,2> previousContacts_{};
  float animationDt_=0;
  Vector3 ankle(int side) const;
  bool footContact(int side) const;
  float elapsed_ = 0;
};
} // namespace game
