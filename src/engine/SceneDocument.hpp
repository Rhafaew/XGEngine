#pragma once
#include "engine/CharacterResource.hpp"
#include "engine/GameInterface.hpp"
#include "engine/PhysicsOptions.hpp"
#include "engine/Scene.hpp"
#include "engine/SceneAudio.hpp"
#include "engine/SceneBehavior.hpp"
#include "engine/SceneCollectibles.hpp"
#include "engine/SceneTerrain.hpp"
#include "engine/SceneWater.hpp"
#include "raylib.h"
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace engine {
struct SceneAsset {
  std::string id;
  std::filesystem::path file;
  BoundingBox bounds{};
};
// Authoring options, never mutated by the running SceneSession.
enum class ColliderShape { WorldBox, OrientedBox, StaticMesh };
struct BoxColliderOptions {
  bool enabled = true, fitModel = true;
  Vector3 center{},
      size{1, 1, 1}; // local metres, before object/parent transforms
  ColliderShape shape =
      ColliderShape::WorldBox; // legacy scenes retain their bounds
  bool sensor = false;
  CollisionFilter filter{};
  FootSurface surface = FootSurface::Stone;
};
struct MaterialValues {
  Color color{255, 255, 255, 255};
  std::filesystem::path texture;
  Vector2 tiling{1, 1};
  float roughness = .8f, metallic = 0;
  std::filesystem::path normalMap, ormMap;
};
struct SceneMaterial {
  std::string id, name;
  MaterialValues values;
};
struct MaterialBinding {
  int slot = 0;
  std::string material;
  std::optional<MaterialValues> overrideValues;
};
struct PointLightOptions {
  bool enabled = true;
  Color color{255, 224, 180, 255};
  float intensity = 2,
        range =
            8; // artistic units; range in world metres, independent of scale
};
struct SceneLighting {
  bool sunEnabled = true;
  Color sunColor{255, 255, 255, 255}, ambientColor{255, 255, 255, 255};
  float sunIntensity = .65f, ambientIntensity = .42f;
  int shadowQuality = 2; // 0 off; 1 1024; 2 2048; 3 4096
  float shadowDistance = 60, shadowBias = .0005f, shadowNormalBias = .02f,
        shadowStrength = .85f;
};
struct SceneObject {
  std::string id, name, asset;
  Vector3 position{}, scale{1, 1, 1};
  Quaternion rotation{0, 0, 0, 1};
  bool collision = false, transformOverride = false, assetOverride = false,
       collisionOverride = false, nameOverride = false, local = false;
  // Authoring metadata only: runtime visibility/collision is unaffected.
  bool editorHidden = false, editorLocked = false;
  std::string parent{};
  bool group = false, parentOverride = false;
  // Legacy member names remain the canonical presence flags: nonempty asset =
  // Model component, collision = BoxCollider component. JSON v3 stores each
  // component once, with its own properties; no parallel simulation state.
  bool modelEnabled = true;
  BoxColliderOptions boxCollider{};
  std::vector<MaterialBinding> materials;
  bool materialOverride = false;
  std::optional<PointLightOptions> pointLight;
  bool lightOverride = false;
  std::optional<RigidBodyOptions> rigidBody;
  bool bodyOverride = false;
  std::optional<AudioSourceOptions> audioSource;
  bool audioOverride = false;
  std::optional<BehaviorOptions> behavior;
  bool behaviorOverride = false;
  bool entryPoint = false, entryOverride = false;
  std::optional<CollectibleOptions> collectible;
  bool collectibleOverride = false;
};
struct PrefabBinding {
  std::string
      object; // scene instance ID (may be absent after a local deletion)
  SceneObject
      base; // immutable last-source values, with source node IDs/parents
};
struct PrefabInstance {
  std::filesystem::path file;
  std::string resource, root, revision;
  std::vector<PrefabBinding> bindings;
};
struct SceneDocument {
  static constexpr std::size_t maxFileBytes = 16 * 1024 * 1024;
  std::string name = "Cena sem titulo";
  std::filesystem::path source, blender;
  Vector3 spawn{0, 0, 4}, sun{.4f, 1, .3f};
  Color background{158, 187, 202, 255};
  std::optional<SceneLighting>
      lighting; // absent preserves legacy lighting, without shadows
  std::optional<CharacterSettings>
      character; // player visual/animation configuration; simulation is
                 // separate
  std::optional<SceneTerrain>
      terrain; // world-space height grid owned by this scene
  std::optional<SceneWater> water;
  std::optional<SceneAudioSettings> audio;
  std::optional<GameInterface> interface;
  std::vector<SceneAsset> assets;
  std::vector<SceneMaterial> materials;
  std::vector<SceneObject> objects;
  std::vector<std::string> deleted;
  std::string prefabId; // nonempty only for a reusable template document
  std::vector<PrefabInstance>
      prefabs; // authoring only; runtime exports flatten these links
  const SceneAsset *asset(const std::string &id) const;
  const SceneMaterial *material(const std::string &id) const;
  void validate() const;
  static SceneDocument load(const std::filesystem::path &file);
  // Parse an unwrapped scene; file remains the base for relative resource paths.
  static SceneDocument parse(const std::string &text, const std::filesystem::path &file);
  // The output path determines relative references. Checks the byte budget
  // before any file is created/replaced; also usable to preflight editor
  // commands.
  std::string serialize(const std::filesystem::path &file) const;
  void save(const std::filesystem::path &file) const;
  // Only explicitly overridden fields survive; other fields follow the source.
  SceneDocument reimport(const SceneDocument &incoming) const;
};
Scene sceneCollisions(const SceneDocument &document, bool buildWorld = true);
std::string newSceneId();
Matrix objectMatrix(const SceneObject &object);
BoundingBox objectBounds(const SceneObject &object, const BoundingBox &local);
} // namespace engine
