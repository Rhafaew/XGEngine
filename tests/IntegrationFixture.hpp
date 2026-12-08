#pragma once
#include "CollectibleFixture.hpp"
#include "engine/SceneResources.hpp"
inline void makeTestHud(engine::GameInterface &ui) {
  ui.hud.clear();
  for (const auto &[id,text] : {std::pair<const char*,const char*>("scene", "{scene} | {camera}"),
                                {"help", "{key:forward} mover | {key:jump} pular"},
                                {"status", "{key:inventory} bolsa | {key:interact} usar"}}) {
    engine::HudElement h; h.id=id; h.text=text; h.offset={24,24};
    ui.hud.push_back(std::move(h));
  }
}
// Test data entered through the editor's document model. No user project is modified.
inline TravelFixture integratedScenes(const engine::ProjectDocument &project) {
  namespace fs = std::filesystem;
  using namespace engine;
  TravelFixture f;
  f.project = project;
  f.beach = project.startScene;
  f.forest = project.file.parent_path() / "Scenes/Floresta.scene.json";
  f.a = SceneDocument::load(f.beach);
  f.a.name = "Praia";
  f.a.source.clear(); f.a.blender.clear();
  f.a.lighting.emplace();
  f.a.interface.emplace();
  makeTestHud(*f.a.interface);
  f.a.interface->menuTitle = "Exploracao integrada";
  f.a.interface->inventoryTitle = "Bolsa de teste";
  f.a.interface->hud[0].text = "{scene} | {camera}";
  const auto demo = fs::path(__FILE__).parent_path().parent_path() / "assets/engine-demo";
  const auto sample = SceneDocument::load(demo / "Scenes/Praia.scene.json");
  f.a.character = sample.character;
  f.a.audio = sample.audio;
  f.a.audio->groups = {.5f,.75f,.625f};
  for (const auto &o : sample.objects)
    if (o.audioSource && o.audioSource->autoPlay) f.a.objects.push_back(o);
  auto &hint = f.a.interface->hud.at(2);
  hint.text = "{key:inventory} Inventario | {key:interact} Interagir | F8 Partidas";
  hint.anchor = UiAnchor::BottomRight;
  hint.offset = {-24,-52};
  f.a.audio->master = .25f;
  f.a.audio->cues[int(AudioCue::Jump)] = {demo / "Resources/Click.wav", .1f};
  f.a.materials.push_back({"integration-cloth", "Tecido de teste",
                          {WHITE, demo / "Resources/Tecido.png", {1,1}, .85f, 0}});
  SceneObject body;
  body.id = "integration-body"; body.name = "Caixa dinamica"; body.local = true;
  body.asset = f.a.assets.front().id; body.position = {4,4,0};
  body.collision = true; body.boxCollider.fitModel = false;
  body.boxCollider.shape = ColliderShape::OrientedBox;
  body.rigidBody.emplace(); body.materials.push_back({0,"integration-cloth",{}});
  f.a.objects.push_back(body);
  f.a.terrain = SceneTerrain::flat(8, 1);
  f.a.terrain->origin = {12,0,12}; f.a.terrain->heights[40] = .5f;
  f.a.water.emplace(); f.a.water->surface.center = {-12,-12};
  f.a.water->surface.size = {8,8}; f.a.water->surface.level = -.5f;
  SceneObject lamp; lamp.id = "lamp"; lamp.name = "Luz de teste";
  lamp.local = true; lamp.position = {0,3,0}; lamp.pointLight.emplace();
  lamp.pointLight->enabled = false;
  f.a.objects.push_back(lamp);
  // Copy the external sample resources once; both scenes then share local files.
  copySceneResources(f.a, project.file.parent_path() / "Assets/Integration");
  f.b = f.a; f.b.name = "Floresta";
  f.a.objects.push_back(travelEntry("praia-entry"));
  f.b.objects.push_back(travelEntry("forest-entry"));
  auto portal = travelPortal("praia-portal", f.a.assets.front().id, f.forest, "forest-entry");
  portal.behavior->rules.front().requiredItem = "chave_porto";
  portal.behavior->rules.front().actions.insert(portal.behavior->rules.front().actions.begin(),
      {{BehaviorActionType::StateOn,{}}, {BehaviorActionType::LightOn,"lamp"}});
  f.a.objects.push_back(portal);
  f.b.objects.push_back(travelPortal("forest-portal",f.b.assets.front().id,f.beach,"praia-entry"));
  f.a.objects.push_back(pickupObject(f.a,"pickup",{.65f,1.25f,2}));
  f.a.objects.back().collectible->name = "Chave do porto";
  f.a.objects.back().collectible->definition = "chave_porto";
  f.b.objects.push_back(pickupObject(f.b,"pickup",{.65f,1.25f,2}));
  f.a.validate(); f.b.validate();
  return f;
}
