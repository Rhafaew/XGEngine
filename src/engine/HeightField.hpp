#pragma once
#include "raylib.h"
#include <cstdint>
#include <vector>

namespace engine {
// Dados compartilhados pela malha e pela fisica, independentes da GPU.
class HeightField {
public:
    HeightField(int columns, int rows, float spacing, Vector2 origin);
    int columns() const { return columns_; }
    int rows() const { return rows_; }
    float spacing() const { return spacing_; }
    Vector2 origin() const { return origin_; }
    std::uint64_t revision() const { return revision_; }
    Vector3 vertex(int x, int z) const;
    float sample(int x, int z) const;
    void setSample(int x, int z, float height);
    float heightAt(float x, float z) const;
    Vector3 normalAt(float x, float z) const;
    RayCollision raycast(Ray ray, float maxDistance, float clearance = 0.0f) const;
private:
    int columns_, rows_;
    float spacing_;
    Vector2 origin_;
    std::vector<float> heights_;
    std::uint64_t revision_ = 0;
};
} // namespace engine
