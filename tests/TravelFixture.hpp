#pragma once
#include "engine/ProjectDocument.hpp"
#include <filesystem>
struct TravelFixture {
  engine::ProjectDocument project;
  std::filesystem::path beach, forest;
  engine::SceneDocument a, b;
};
inline engine::SceneObject travelEntry(const std::string &id,
                                       Vector3 position = {0, 0, 4}) {
  engine::SceneObject o;
  o.id = id;
  o.name = id;
  o.local = true;
  o.entryPoint = true;
  o.position = position;
  return o;
}
inline engine::SceneObject
travelPortal(const std::string &id, const std::string &asset,
             const std::filesystem::path &destination,
             const std::string &entry) {
  engine::SceneObject o;
  o.id = id;
  o.name = id;
  o.local = true;
  o.asset = asset;
  o.position = {0, 1.25f, 1.5f};
  o.scale = {1.8f, .7f, .4f};
  o.behavior.emplace();
  o.behavior->prompt = "Viajar";
  o.behavior->rules = {
      {true,
       engine::BehaviorEvent::Interact,
       engine::BehaviorCondition::Always,
       {{engine::BehaviorActionType::ChangeScene, {}, destination, entry}}}};
  return o;
}
inline TravelFixture makeTravelFixture(const std::filesystem::path &folder) {
  using namespace engine;
  TravelFixture f;
  f.project = createProject(folder, "Praia e Floresta");
  f.beach = f.project.startScene;
  f.forest =
      std::filesystem::absolute(folder / "Scenes/sub/Floresta.scene.json");
  f.a = SceneDocument::load(f.beach);
  f.b = f.a;
  f.a.name = "Praia";
  f.b.name = "Floresta";
  f.a.objects.push_back(travelEntry("praia-entry"));
  f.b.objects.push_back(travelEntry("forest-entry"));
  f.a.objects.push_back(travelPortal("praia-portal", f.a.assets.front().id,
                                     f.forest, "forest-entry"));
  f.b.objects.push_back(travelPortal("forest-portal", f.b.assets.front().id,
                                     f.beach, "praia-entry"));
  SceneObject light;
  light.id = "lamp";
  light.name = "Lampada";
  light.pointLight.emplace();
  light.pointLight->enabled = false;
  f.a.objects.push_back(light);
  f.a.objects.back().behavior.emplace();
  f.a.objects.back().behavior->interactable = false;
  f.a.save(f.beach);
  f.b.save(f.forest);
  return f;
}
