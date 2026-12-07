#pragma once
#include "engine/SceneDocument.hpp"
namespace engine {
class SceneWaterRenderer {
public:
  SceneWaterRenderer() = default;
  SceneWaterRenderer(const SceneWaterRenderer &) = delete;
  SceneWaterRenderer &operator=(const SceneWaterRenderer &) = delete;
  ~SceneWaterRenderer();
  void clear();
  void draw(const SceneDocument &document, Camera3D camera, float time) const;
  void overlay(const SceneDocument &document, Camera3D camera, int width,
               int height) const;

private:
  mutable Shader shader_{};
  mutable Texture2D bed_{};
  mutable std::uint64_t bedKey_ = 0;
};
} // namespace engine
