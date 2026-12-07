#pragma once
#include "TravelFixture.hpp"
inline engine::SceneObject pickupObject(const engine::SceneDocument &scene,
                                        const std::string &id = "pickup",
                                        Vector3 position = {.65f, 1.25f,
                                                            1.5f}) {
  engine::SceneObject o;
  o.id = id;
  o.name = "Cristal no chao";
  o.local = true;
  o.asset = scene.assets.front().id;
  o.position = position;
  o.scale = {.5f, .5f, .5f};
  o.collectible.emplace();
  o.collectible->name = "Cristal";
  o.collectible->kind = engine::ItemKind::Crystal;
  o.collectible->color = {124, 200, 240, 255};
  o.collectibleOverride = true;
  return o;
}
inline TravelFixture makePickupFixture(const std::filesystem::path &root) {
  auto f = makeTravelFixture(root);
  // Pickup is in front of the portal; next E travels after the item disappears.
  f.a.objects.push_back(pickupObject(f.a, "pickup", {.65f, 1.25f, 2}));
  f.b.objects.push_back(pickupObject(f.b, "pickup", {.65f, 1.25f, 2}));
  f.a.save(f.beach);
  f.b.save(f.forest);
  return f;
}
