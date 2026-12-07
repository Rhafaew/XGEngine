#pragma once
#include "raylib.h"
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace engine {
struct SceneDocument;
struct SceneObject;
struct PhysicsBodyState {
  Vector3 position{}, velocity{}, angularVelocity{};
  Quaternion rotation{0, 0, 0, 1};
  bool dynamic = false, sleeping = false, sensor = false;
};
struct TriggerEvent {
  std::string trigger, other;
  bool entered = false;
  double time = 0;
};
struct TriggerOverlap {
  std::string trigger, other;
};
struct CollisionTriangle {
  Vector3 a, b, c;
};
// CPU-only static collision snapshot. Published as const and shared by scene,
// character, feet and camera. Broad/narrow phases are owned by Jolt, not
// raylib.
class CollisionWorld {
public:
  explicit CollisionWorld(bool simulation = false);
  ~CollisionWorld();
  CollisionWorld(const CollisionWorld &) = delete;
  CollisionWorld &operator=(const CollisionWorld &) = delete;
  void addBox(BoundingBox local, Matrix world, bool oriented,
              const SceneObject *definition = nullptr);
  void addMesh(const std::vector<CollisionTriangle> &triangles,
               const SceneObject *definition = nullptr);
  void finish();
  RayCollision raycast(Ray ray, float distance, float radius = 0) const;
  std::string groundObject(Vector3 feet) const;
  RayCollision sweepBox(BoundingBox bounds, Vector3 displacement) const;
  std::size_t bodyCount() const;
  std::size_t triangleCount() const;
  // Runtime-only, fixed 120 Hz. Authoring snapshots refuse to simulate.
  void step(float dt);
  void updateTriggers(Vector3 playerFeet, float radius, float height);
  void writeTransforms(SceneDocument &runtime) const;
  // Remove runtime pickup parts without resetting the other simulated bodies.
  void removeObjects(const std::vector<std::string> &objects);
  std::optional<PhysicsBodyState> bodyState(const std::string &object) const;
  void restoreBodies(const std::map<std::string, PhysicsBodyState> &states);
  bool applyImpulse(const std::string &object, Vector3 impulse);
  std::size_t dynamicCount() const;
  std::size_t activeCount() const;
  const std::vector<TriggerEvent> &events() const;
  // All transitions from the most recent updateTriggers call. The debug
  // history is capped at 64; gameplay must consume this batch once per step.
  const std::vector<TriggerEvent> &triggerChanges() const;
  const std::vector<TriggerOverlap> &overlaps() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  friend class CapsuleMotor;
};
struct CapsuleMove {
  Vector3 position{}, velocity{};
  bool grounded = false, steep = false;
};
class CapsuleMotor {
public:
  CapsuleMotor(std::shared_ptr<const CollisionWorld> world, Vector3 feet,
               float radius, float height, float crouchHeight, float slope);
  ~CapsuleMotor();
  bool belongsTo(const std::shared_ptr<const CollisionWorld> &world) const;
  bool crouch(bool requested);
  CapsuleMove move(Vector3 velocity, float dt, float stepHeight,
                   bool stickToGround);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
std::shared_ptr<const CollisionWorld>
buildCollisionWorld(const SceneDocument &document);
std::shared_ptr<CollisionWorld>
buildPhysicsWorld(const SceneDocument &document);
} // namespace engine
