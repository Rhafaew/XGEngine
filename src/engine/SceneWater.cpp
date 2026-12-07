#include "engine/SceneWater.hpp"
#include <stdexcept>
namespace engine {
void SceneWater::validate() const {
  const auto valid = [](float v, float a, float b) {
    return std::isfinite(v) && v >= a && v <= b;
  };
  const auto &s = surface;
  if (!s.bounded || !valid(s.level, -10000, 10000) ||
      !valid(s.center.x, -10000, 10000) || !valid(s.center.y, -10000, 10000) ||
      !valid(s.size.x, 1, 2048) || !valid(s.size.y, 1, 2048) ||
      !valid(s.floatDepth, .8f, 1.3f) || !valid(s.wadeSpeed, .25f, 10) ||
      !valid(s.swimSpeed, .25f, 10) ||
      !valid(s.fastSwimSpeed, s.swimSpeed, 15) || !valid(opacity, .1f, 1) ||
      !valid(waves, 0, 3) || !valid(waveSpeed, 0, 4) || !valid(foam, 0, 1) ||
      shallow.a != 255 || deep.a != 255)
    throw std::runtime_error(
        "Agua: nivel, limites, velocidades ou aparencia invalidos.");
}
} // namespace engine
