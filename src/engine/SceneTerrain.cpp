#include "engine/SceneTerrain.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace engine {
SceneTerrain SceneTerrain::flat(int count, float step) {
  if (count < 4 || count > 128 || !std::isfinite(step) || step < .25f ||
      step > 4)
    throw std::runtime_error(
        "Terreno: grade de 4 a 128 celulas; espacamento de 0,25 a 4 m.");
  SceneTerrain t;
  t.cells = count;
  t.spacing = step;
  t.origin = {-count * step / 2, 0, -count * step / 2};
  t.heights.assign((count + 1) * (count + 1), 0);
  t.colors.assign(t.heights.size(), {100 / 255.f, 128 / 255.f, 73 / 255.f});
  return t;
}
void SceneTerrain::validate() const {
  if (cells < 4 || cells > 128 || !std::isfinite(spacing) || spacing < .25f ||
      spacing > 4 || !std::isfinite(origin.x) || !std::isfinite(origin.y) ||
      !std::isfinite(origin.z) || std::abs(origin.x) > 10000 ||
      std::abs(origin.y) > 10000 || std::abs(origin.z) > 10000 ||
      heights.size() != std::size_t((cells + 1) * (cells + 1)) ||
      colors.size() != heights.size())
    throw std::runtime_error(
        "Terreno: grade, origem ou quantidade de amostras invalida.");
  for (std::size_t i = 0; i < heights.size(); ++i)
    if (!std::isfinite(heights[i]) || std::abs(heights[i]) > 100 ||
        !std::isfinite(colors[i].x) || !std::isfinite(colors[i].y) ||
        !std::isfinite(colors[i].z) || colors[i].x < 0 || colors[i].x > 1 ||
        colors[i].y < 0 || colors[i].y > 1 || colors[i].z < 0 ||
        colors[i].z > 1)
      throw std::runtime_error(
          "Terreno: alturas entre -100 e 100 m e cores opacas obrigatorias.");
}
Vector3 SceneTerrain::vertex(int x, int z) const {
  return {origin.x + x * spacing,
          origin.y + heights[std::size_t(z * (cells + 1) + x)],
          origin.z + z * spacing};
}
Vector3 SceneTerrain::normal(int x, int z) const {
  const int l = std::max(0, x - 1), r = std::min(cells, x + 1);
  const int b = std::max(0, z - 1), f = std::min(cells, z + 1);
  const auto dx = Vector3Subtract(vertex(r, z), vertex(l, z));
  const auto dz = Vector3Subtract(vertex(x, f), vertex(x, b));
  return Vector3Normalize(Vector3CrossProduct(dz, dx));
}
std::uint64_t SceneTerrain::signature(bool paint) const {
  std::uint64_t hash = 14695981039346656037ull;
  const auto bytes = [&](const void *ptr, std::size_t count) {
    const auto *p = static_cast<const unsigned char *>(ptr);
    for (std::size_t i = 0; i < count; ++i) {
      hash ^= p[i];
      hash *= 1099511628211ull;
    }
  };
  bytes(&cells, sizeof(cells));
  bytes(&spacing, sizeof(spacing));
  bytes(&origin, sizeof(origin));
  bytes(heights.data(), heights.size() * sizeof(float));
  if (paint)
    bytes(colors.data(), colors.size() * sizeof(Vector3));
  return hash;
}
RayCollision SceneTerrain::raycast(Ray ray, float distance) const {
  RayCollision best{};
  best.distance = distance;
  ray.direction = Vector3Normalize(ray.direction);
  const auto range = std::minmax_element(heights.begin(), heights.end());
  const BoundingBox bounds{{origin.x, origin.y + *range.first - .01f, origin.z},
                           {origin.x + cells * spacing,
                            origin.y + *range.second + .01f,
                            origin.z + cells * spacing}};
  if (!GetRayCollisionBox(ray, bounds).hit)
    return best;
  for (int z = 0; z < cells; ++z)
    for (int x = 0; x < cells; ++x) {
      const auto a = vertex(x, z), b = vertex(x + 1, z), c = vertex(x, z + 1),
                 d = vertex(x + 1, z + 1);
      for (const auto &hit : {GetRayCollisionTriangle(ray, a, c, b),
                              GetRayCollisionTriangle(ray, b, c, d)})
        if (hit.hit && hit.distance <= best.distance)
          best = hit;
    }
  return best;
}
float terrainBrushWeight(Vector3 vertex, Vector3 center, float radius) {
  const float w = std::max(0.f, 1 - std::hypot(vertex.x-center.x,vertex.z-center.z)/radius);
  return w*w*(3-2*w);
}
bool brushTerrain(SceneTerrain &t, Vector3 center, TerrainBrush mode,
                  float radius, float strength, float dt, Color paint) {
  t.validate();
  if (!std::isfinite(center.x) || !std::isfinite(center.z) ||
      !std::isfinite(radius) || radius < .25f || radius > 32 ||
      !std::isfinite(strength) || strength <= 0 || strength > 20 ||
      !std::isfinite(dt) || dt <= 0 || dt > .1f)
    return false;
  const auto before =
      t.heights; // simultaneous smoothing, independent of traversal order
  bool changed = false;
  for (int z = 0; z <= t.cells; ++z)
    for (int x = 0; x <= t.cells; ++x) {
      const auto p = t.vertex(x, z);
      const float w = terrainBrushWeight(p, center, radius);
      if (w <= 0)
        continue;
      const auto i = std::size_t(z * (t.cells + 1) + x);
      if (mode == TerrainBrush::Paint) {
        const auto old = t.colors[i];
        // Exponential blend in floats: stable across frame rates, no per-frame
        // byte rounding.
        const float blend = 1 - std::exp(-strength * dt * w);
        t.colors[i] = Vector3Lerp(
            old, {paint.r / 255.f, paint.g / 255.f, paint.b / 255.f}, blend);
        changed |= Vector3DistanceSqr(old, t.colors[i]) > 0;
      } else {
        float value = before[i];
        if (mode == TerrainBrush::Smooth) {
          float sum = 0;
          int n = 0;
          for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
              const int sx = x + dx, sz = z + dz;
              if (sx >= 0 && sz >= 0 && sx <= t.cells && sz <= t.cells) {
                sum += before[sz * (t.cells + 1) + sx];
                ++n;
              }
            }
          value += (sum / n - value) * (1 - std::exp(-strength * dt * w));
        } else
          value += (mode == TerrainBrush::Lower ? -1 : 1) * strength * dt * w;
        value = std::clamp(value, -100.f, 100.f);
        changed |= value != before[i];
        t.heights[i] = value;
      }
    }
  return changed;
}
} // namespace engine
