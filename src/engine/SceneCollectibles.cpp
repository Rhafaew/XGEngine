#include "engine/SceneCollectibles.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace engine {
bool sameCollectible(const std::optional<CollectibleOptions> &a,
                     const std::optional<CollectibleOptions> &b) {
  if (bool(a) != bool(b))
    return false;
  if (!a)
    return true;
  return a->enabled == b->enabled && a->name == b->name && a->kind == b->kind &&
         a->definition == b->definition && a->reach == b->reach && a->color.r == b->color.r &&
         a->color.g == b->color.g && a->color.b == b->color.b &&
         a->color.a == b->color.a;
}
void validateCollectibles(const SceneDocument &scene) {
  int count = 0;
  for (const auto &o : scene.objects)
    if (o.collectible) {
      const auto &c = *o.collectible;
      if (++count > 1024)
        throw std::runtime_error("Limite de 1024 coletaveis por cena.");
      if (c.definition.size()>96 || c.definition.find_first_of("\r\n\t") != std::string::npos || c.definition.find('\0')!=std::string::npos || c.name.empty() || c.name.size() > 96 ||
          c.name.find_first_of("\r\n\t") != std::string::npos ||
          c.name.find('\0') != std::string::npos ||
          std::all_of(c.name.begin(), c.name.end(),
                      [](unsigned char v) { return v == ' '; }) ||
          int(c.kind) < 0 || int(c.kind) > 4 || !std::isfinite(c.reach) ||
          c.reach < .5f || c.reach > 6)
        throw std::runtime_error("Coletavel: nome de 1-96 bytes, tipo "
                                 "conhecido e alcance de 0,5-6 m exigidos.");
    }
}
std::vector<std::string> collectibleProblems(const SceneDocument &scene,
                                             const std::string &object) {
  std::vector<std::string> out;
  const SceneGraph graph(scene);
  for (const auto &o : scene.objects)
    if ((object.empty() || o.id == object) && o.collectible &&
        o.collectible->enabled) {
      bool visual = false;
      for (const auto &id : graph.subtree({o.id})) {
        const auto &child = scene.objects[graph.index(id)];
        visual |= !child.asset.empty() && child.modelEnabled;
        if (id != o.id && child.collectible && child.collectible->enabled)
          out.push_back(
              o.name +
              ": coletaveis ativos nao podem conter outros coletaveis ativos.");
      }
      if (!visual)
        out.push_back(o.name + ": adicione um Modelo ativo no item ou em um "
                               "filho, ou desative Coletavel.");
    }
  return out;
}
void preflightCollectibles(const SceneDocument &scene) {
  validateCollectibles(scene);
  const auto errors = collectibleProblems(scene);
  if (!errors.empty())
    throw std::runtime_error("Coletavel: " + errors.front());
}
std::optional<float> interactionDistance(const SceneDocument &scene,
                                         const SceneObject &o, Matrix world,
                                         Camera3D camera, Vector3 eye,
                                         float reachLimit,
                                         const CollisionWorld *physics) {
  const auto bounds = localEditorBounds(scene, o);
  if (!bounds)
    return {};
  const auto direction =
      Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  if (Vector3Length(direction) < .5f)
    return {};
  const Ray ray{camera.position, direction};
  const auto inverse = MatrixInvert(world);
  const auto origin = Vector3Transform(ray.position, inverse);
  const auto end =
      Vector3Transform(Vector3Add(ray.position, direction), inverse);
  const auto hit = GetRayCollisionBox(
      {origin, Vector3Normalize(Vector3Subtract(end, origin))}, *bounds);
  if (!hit.hit)
    return {};
  const auto point = Vector3Transform(hit.point, world);
  const float distance = Vector3Distance(ray.position, point),
              reach = Vector3Distance(eye, point);
  if (reach > reachLimit)
    return {};
  if (physics) {
    const auto obstacle = physics->raycast(ray, distance);
    if (obstacle.hit && obstacle.distance + .08f < distance)
      return {};
    if (reach > .01f) {
      const auto obstruction = physics->raycast(
          {eye, Vector3Normalize(Vector3Subtract(point, eye))}, reach);
      if (obstruction.hit && obstruction.distance + .08f < reach)
        return {};
    }
  }
  return distance;
}
std::string collectibleFocus(const SceneDocument &scene, Camera3D camera,
                             Vector3 eye, const CollisionWorld *physics,
                             float *distance) {
  if (distance)
    *distance = 100000;
  if (std::none_of(scene.objects.begin(), scene.objects.end(),
                   [](const auto &o) {
                     return o.collectible && o.collectible->enabled;
                   }))
    return {};
  const SceneGraph graph(scene);
  float nearest = 100000;
  std::string result;
  for (const auto &o : scene.objects)
    if (o.collectible && o.collectible->enabled) {
      // A composed pickup uses its visible/collider children, not an empty
      // parent's arbitrary origin. All these parts belong to the same unit.
      for (const auto &id : graph.subtree({o.id})) {
        const auto &part = scene.objects[graph.index(id)];
        if (part.asset.empty() || !part.modelEnabled)
          continue;
        const auto hit =
            interactionDistance(scene, part, graph.world(id), camera, eye,
                                o.collectible->reach, physics);
        if (hit && *hit < nearest) {
          nearest = *hit;
          result = o.id;
        }
      }
    }
  if (distance)
    *distance = nearest;
  return result;
}
} // namespace engine
