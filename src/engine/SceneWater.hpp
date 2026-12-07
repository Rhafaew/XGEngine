#pragma once
#include "engine/WaterSurface.hpp"
namespace engine {
struct SceneWater {
  SceneWater() { surface.bounded = true; }
  bool enabled = true;
  WaterSurface surface;
  Color shallow{69, 147, 136, 255}, deep{22, 76, 97, 255};
  float opacity = .82f, waves = 1, waveSpeed = 1, foam = .6f;
  void validate() const;
};
} // namespace engine
