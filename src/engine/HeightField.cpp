#include "engine/HeightField.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace engine {
HeightField::HeightField(int columns, int rows, float spacing, Vector2 origin)
    : columns_(columns), rows_(rows), spacing_(spacing), origin_(origin) {
    if (columns < 1 || rows < 1 || spacing <= 0) throw std::invalid_argument("Dimensoes de terreno invalidas.");
    heights_.resize(static_cast<std::size_t>(columns + 1) * (rows + 1));
}
float HeightField::sample(int x, int z) const {
    if (x < 0 || x > columns_ || z < 0 || z > rows_) throw std::out_of_range("Amostra fora do terreno.");
    return heights_.at(static_cast<std::size_t>(z) * (columns_ + 1) + x);
}
void HeightField::setSample(int x, int z, float height) {
    if (!std::isfinite(height)) throw std::invalid_argument("Altura deve ser finita.");
    sample(x, z);
    heights_[static_cast<std::size_t>(z) * (columns_ + 1) + x] = height;
    ++revision_;
}
Vector3 HeightField::vertex(int x, int z) const {
    return {origin_.x + x * spacing_, sample(x, z), origin_.y + z * spacing_};
}
float HeightField::heightAt(float x, float z) const {
    const float gx = std::clamp((x - origin_.x) / spacing_, 0.0f, static_cast<float>(columns_));
    const float gz = std::clamp((z - origin_.y) / spacing_, 0.0f, static_cast<float>(rows_));
    const int ix = std::min(static_cast<int>(gx), columns_ - 1);
    const int iz = std::min(static_cast<int>(gz), rows_ - 1);
    const float u = gx - ix, v = gz - iz;
    const float a = sample(ix, iz), b = sample(ix + 1, iz);
    const float c = sample(ix, iz + 1), d = sample(ix + 1, iz + 1);
    // Mesma diagonal dos triangulos desenhados, sem aproximacao bilinear.
    if (u + v <= 1) return a + (b - a) * u + (c - a) * v;
    return d + (c - d) * (1 - u) + (b - d) * (1 - v);
}
Vector3 HeightField::normalAt(float x, float z) const {
    const float dx = (heightAt(x + spacing_, z) - heightAt(x - spacing_, z)) / (2 * spacing_);
    const float dz = (heightAt(x, z + spacing_) - heightAt(x, z - spacing_)) / (2 * spacing_);
    return Vector3Normalize({-dx, 1, -dz});
}
RayCollision HeightField::raycast(Ray ray, float maxDistance, float clearance) const {
    RayCollision miss{};
    if (maxDistance < 0 || Vector3LengthSqr(ray.direction) < 0.000001f) return miss;
    ray.direction = Vector3Normalize(ray.direction);
    float enter = 0, leave = maxDistance;
    const auto clip = [&](float p, float d, float min, float max) {
        if (std::abs(d) < 0.000001f) return p >= min && p <= max;
        float near = (min - p) / d, far = (max - p) / d;
        if (near > far) std::swap(near, far);
        enter = std::max(enter, near);
        leave = std::min(leave, far);
        return enter <= leave;
    };
    if (!clip(ray.position.x, ray.direction.x, origin_.x, origin_.x + columns_ * spacing_) ||
        !clip(ray.position.z, ray.direction.z, origin_.y, origin_.y + rows_ * spacing_)) return miss;
    const Vector3 initial = Vector3Add(ray.position, Vector3Scale(ray.direction, enter));
    if (initial.y <= heightAt(initial.x, initial.z) + clearance)
        return {true, enter, initial, normalAt(initial.x, initial.z)};
    // DDA: visita somente as celulas cruzadas pelo raio, testando seus triangulos.
    const Vector3 start = Vector3Add(ray.position, Vector3Scale(ray.direction, std::min(leave, enter + 0.00001f)));
    int ix = std::clamp(static_cast<int>(std::floor((start.x - origin_.x) / spacing_)), 0, columns_ - 1);
    int iz = std::clamp(static_cast<int>(std::floor((start.z - origin_.y) / spacing_)), 0, rows_ - 1);
    const int sx = ray.direction.x >= 0 ? 1 : -1, sz = ray.direction.z >= 0 ? 1 : -1;
    const float inf = std::numeric_limits<float>::infinity();
    const float dx = std::abs(ray.direction.x) < 0.000001f ? inf : spacing_ / std::abs(ray.direction.x);
    const float dz = std::abs(ray.direction.z) < 0.000001f ? inf : spacing_ / std::abs(ray.direction.z);
    float tx = std::isinf(dx) ? inf : (origin_.x + (ix + (sx > 0 ? 1 : 0)) * spacing_ - ray.position.x) / ray.direction.x;
    float tz = std::isinf(dz) ? inf : (origin_.y + (iz + (sz > 0 ? 1 : 0)) * spacing_ - ray.position.z) / ray.direction.z;
    while (ix >= 0 && ix < columns_ && iz >= 0 && iz < rows_ && enter <= leave + 0.00001f) {
        const Vector3 lift{0, clearance, 0};
        const Vector3 a = Vector3Add(vertex(ix, iz), lift), b = Vector3Add(vertex(ix + 1, iz), lift);
        const Vector3 c = Vector3Add(vertex(ix, iz + 1), lift), d = Vector3Add(vertex(ix + 1, iz + 1), lift);
        const float cellExit = std::min({tx, tz, leave});
        RayCollision closest{};
        closest.distance = inf;
        for (const auto hit : {GetRayCollisionTriangle(ray, a, c, b), GetRayCollisionTriangle(ray, b, c, d)}) {
            if (hit.hit && hit.distance >= enter - 0.0001f && hit.distance <= cellExit + 0.0001f && hit.distance < closest.distance) closest = hit;
        }
        if (closest.hit) return closest;
        if (cellExit >= leave) break;
        const bool crossX = tx <= tz, crossZ = tz <= tx;
        enter = cellExit;
        if (crossX) { ix += sx; tx += dx; }
        if (crossZ) { iz += sz; tz += dz; }
    }
    return miss;
}
} // namespace engine
