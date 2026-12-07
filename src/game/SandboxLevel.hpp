#pragma once

#include "engine/Scene.hpp"
#include "engine/TerrainMesh.hpp"
#include "engine/WaterSurface.hpp"
#include "engine/StaticGeometry.hpp"

namespace game {

struct Tree {
    Vector3 position;
    float height;
    float crownRadius;
};

struct Rock {
    Vector3 position;
    Vector3 size;
};

struct Landmark {
    Vector3 position;
    std::string label;
};

class SandboxLevel {
public:
    engine::Scene scene;
    engine::WaterSurface water;
    std::vector<Tree> trees;
    std::vector<Rock> rocks;
    std::vector<Landmark> landmarks;

    void build();
    float groundHeight(float x, float z) const;
    Vector3 spawn() const { return {0.0f, groundHeight(0.0f, 12.0f), 12.0f}; }
    void drawDecorations(Shader shader) const;
    void drawTerrain(Shader shader) const { terrainMesh_.draw(*scene.terrain, shader); }

private:
    engine::TerrainMesh terrainMesh_;
    mutable engine::StaticGeometry decorations_;
    mutable bool decorationsBuilt_ = false;
    void buildDecorations() const;
    void addBox(Vector3 min, Vector3 max, Color color, bool outlined = true, bool visible = true);
};

} // namespace game
