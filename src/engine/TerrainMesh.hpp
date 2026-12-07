#pragma once
#include "engine/HeightField.hpp"

namespace engine {
class TerrainMesh {
public:
    TerrainMesh() = default;
    ~TerrainMesh();
    TerrainMesh(const TerrainMesh&) = delete;
    TerrainMesh& operator=(const TerrainMesh&) = delete;
    void draw(const HeightField& terrain, Shader shader) const;
private:
    mutable Model model_{};
    mutable std::uint64_t revision_ = ~std::uint64_t{0};
    mutable const HeightField* source_ = nullptr;
    void rebuild(const HeightField& terrain) const;
};
} // namespace engine
