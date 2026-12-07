#pragma once
#include "raylib.h"
#include <cstdint>
#include <vector>
namespace engine {
// Scene-owned height grid in world metres. No GPU or simulation state.
struct SceneTerrain {
  int cells = 64;
  float spacing = .5f;
  Vector3 origin{-16, 0, -16};
  std::vector<float> heights;
  std::vector<Vector3>
      colors; // linear blend data in 0..1, quantized only on GPU upload
  static SceneTerrain flat(int cells = 64, float spacing = .5f);
  void validate() const;
  Vector3 vertex(int x, int z) const;
  Vector3 normal(int x, int z) const;
  std::uint64_t signature(bool paint = true) const;
  RayCollision raycast(Ray ray, float distance = 10000) const;
};
enum class TerrainBrush { Raise, Lower, Smooth, Paint };
float terrainBrushWeight(Vector3 vertex, Vector3 center, float radius);
// dt is seconds; height strength is m/s, painting/smoothing strength is 1/s.
bool brushTerrain(SceneTerrain &terrain, Vector3 center, TerrainBrush mode,
                  float radius, float strength, float dt, Color paint);
} // namespace engine
