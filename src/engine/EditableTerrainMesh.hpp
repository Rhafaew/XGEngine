#pragma once
#include "engine/SceneTerrain.hpp"
namespace engine {
class EditableTerrainMesh {
public:
  EditableTerrainMesh() = default;
  EditableTerrainMesh(const EditableTerrainMesh &) = delete;
  EditableTerrainMesh &operator=(const EditableTerrainMesh &) = delete;
  ~EditableTerrainMesh();
  void clear();
  void draw(const SceneTerrain &terrain, Shader shader, Color tint) const;

private:
  mutable Model model_{};
  mutable std::uint64_t signature_ = 0;
};
} // namespace engine
