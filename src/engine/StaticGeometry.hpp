#pragma once

#include "raylib.h"
#include <vector>

namespace engine {

// CPU-built, world-space geometry uploaded once and reused by both render passes.
class StaticGeometry {
public:
    StaticGeometry() = default;
    ~StaticGeometry();
    StaticGeometry(const StaticGeometry&) = delete;
    StaticGeometry& operator=(const StaticGeometry&) = delete;
    void clear();
    void ellipsoid(Vector3 center, Vector3 radius, Color color, int rings = 12, int sectors = 24);
    void cylinder(Vector3 from, Vector3 to, float bottomRadius, float topRadius, int sides, Color color);
    void box(Vector3 center, Vector3 size, Color color);
    void draw(Shader shader) const;
private:
    struct Vertex { Vector3 position, normal; Color color; };
    std::vector<Vertex> vertices_;
    mutable Model model_{};
    mutable bool dirty_ = true;
    void triangle(Vertex a, Vertex b, Vertex c);
};
} // namespace engine
