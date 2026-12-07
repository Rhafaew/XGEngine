#pragma once
#include "raylib.h"
#include <optional>
namespace editor {
struct ModelPlacement {
    Vector3 position{}, contact{};
    bool surface = false;
};
// Upright placement: centre the local footprint on the contact, with its base
// touching an upward-facing surface. Without a hit, intersect the Y=0 plane.
std::optional<ModelPlacement> placeModel(Ray ray, BoundingBox local, RayCollision hit = {});
} // namespace editor
