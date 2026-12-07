#include "editor/ModelPlacement.hpp"
#include "raymath.h"
#include <cmath>
namespace editor {
namespace {
bool finite(Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
} // namespace
std::optional<ModelPlacement> placeModel(Ray ray, BoundingBox local, RayCollision hit) {
    if (!finite(ray.position) || !finite(ray.direction) || Vector3Length(ray.direction) < .00001f ||
        !finite(local.min) || !finite(local.max) || local.min.x > local.max.x || local.min.y > local.max.y ||
        local.min.z > local.max.z)
        return {};
    ModelPlacement result;
    result.surface = hit.hit;
    if (hit.hit) {
        if (!std::isfinite(hit.distance) || hit.distance < 0 || hit.distance > 10000 || !finite(hit.point) ||
            !finite(hit.normal) || Vector3Normalize(hit.normal).y < .25f)
            return {};
        result.contact = hit.point;
    } else {
        ray.direction = Vector3Normalize(ray.direction);
        if (std::abs(ray.direction.y) < .00001f)
            return {};
        const float distance = -ray.position.y / ray.direction.y;
        if (distance < 0 || distance > 10000)
            return {};
        result.contact = Vector3Add(ray.position, Vector3Scale(ray.direction, distance));
    }
    result.position = {result.contact.x - (local.min.x + local.max.x) * .5f, result.contact.y - local.min.y,
                       result.contact.z - (local.min.z + local.max.z) * .5f};
    if (!finite(result.position) || Vector3Length(result.position) >= 100000)
        return {};
    return result;
}
} // namespace editor
