#include "engine/Scene.hpp"
#include "engine/CollisionWorld.hpp"

#include "raymath.h"

#include <algorithm>

namespace engine {

BoundingBox Collectible::bounds() const {
    constexpr Vector3 halfSize{0.20f, 0.22f, 0.20f};
    return {Vector3Subtract(position, halfSize), Vector3Add(position, halfSize)};
}

int Scene::findCollectible(Ray ray, float maxDistance) const {
    float closestDistance = maxDistance;
    int closestItem = -1;
    if (terrain) {
        const auto hit = terrain->raycast(ray, maxDistance);
        if (hit.hit)
            closestDistance = hit.distance;
    }

    if (collisionWorld) {
        const auto hit = collisionWorld->raycast(ray, maxDistance);
        if (hit.hit)
            closestDistance = std::min(closestDistance, hit.distance);
    }
    // Uma parede entre a camera e o item deve bloquear a interacao.
    for (const auto &solid : solids) {
        if (collisionWorld)
            break;
        const auto hit = GetRayCollisionBox(ray, solid.bounds);
        if (hit.hit && hit.distance >= 0.0f) {
            closestDistance = std::min(closestDistance, hit.distance);
        }
    }
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items[i].collected)
            continue;
        const auto hit = GetRayCollisionBox(ray, items[i].bounds());
        if (hit.hit && hit.distance >= 0.0f && hit.distance < closestDistance) {
            closestDistance = hit.distance;
            closestItem = i;
        }
    }
    return closestItem;
}

int Scene::findReachableCollectible(Ray sight, Vector3 eyePosition, float reach) const {
    const float cameraOffset = Vector3Distance(sight.position, eyePosition);
    const int item = findCollectible(sight, cameraOffset + reach);
    if (item < 0)
        return -1;
    const auto hit = GetRayCollisionBox(sight, items[item].bounds());
    const Vector3 toItem = Vector3Subtract(hit.point, eyePosition);
    const float distance = Vector3Length(toItem);
    if (distance > reach || distance < 0.00001f)
        return -1;
    const Ray fromPlayer{eyePosition, Vector3Scale(toItem, 1.0f / distance)};
    return findCollectible(fromPlayer, distance + 0.001f) == item ? item : -1;
}

bool Scene::collect(int index) {
    if (index < 0 || index >= static_cast<int>(items.size()) || items[index].collected) {
        return false;
    }
    items[index].collected = true;
    return true;
}

int Scene::collectedCount() const {
    return static_cast<int>(
        std::count_if(items.begin(), items.end(), [](const Collectible &item) { return item.collected; }));
}

void Scene::draw(int highlightedItem) const {
    for (const auto &solid : solids) {
        if (!solid.visible)
            continue;
        const Vector3 size = Vector3Subtract(solid.bounds.max, solid.bounds.min);
        const Vector3 center = Vector3Scale(Vector3Add(solid.bounds.min, solid.bounds.max), 0.5f);
        DrawCubeV(center, size, solid.color);
        if (solid.topColor.a > 0) {
            DrawCubeV({center.x, solid.bounds.max.y - 0.02f, center.z}, {size.x, 0.04f, size.z},
                      solid.topColor);
        }
        if (solid.outlined)
            DrawCubeWiresV(center, size, Fade(BLACK, 0.18f));
    }

    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const auto &item = items[i];
        if (item.collected)
            continue;
        const BoundingBox box = item.bounds();
        switch (item.kind) {
        case ItemKind::Wood:
            DrawCylinderEx(Vector3Add(item.position, {-0.16f, -0.09f, -0.10f}),
                           Vector3Add(item.position, {0.16f, 0.07f, 0.10f}), 0.12f, 0.10f, 24, item.color);
            break;
        case ItemKind::Ore:
            DrawSphereEx(item.position, 0.20f, 12, 20, item.color);
            break;
        case ItemKind::Herb:
            for (int leaf = 0; leaf < 3; ++leaf) {
                const float offset = (leaf - 1) * 0.13f;
                DrawCylinderEx(Vector3Add(item.position, {0.0f, -0.20f, 0.0f}),
                               Vector3Add(item.position, {offset, 0.16f, offset}), 0.06f, 0.0f, 5,
                               item.color);
            }
            break;
        case ItemKind::Crystal:
            DrawCylinderEx(Vector3Add(item.position, {0.0f, -0.19f, 0.0f}),
                           Vector3Add(item.position, {0.0f, 0.21f, 0.0f}), 0.17f, 0.0f, 5, item.color);
            break;
        default:
            DrawCubeV(item.position, Vector3Subtract(box.max, box.min), item.color);
            DrawCubeWiresV(item.position, {0.4f, 0.44f, 0.4f}, Fade(WHITE, 0.7f));
            DrawCubeV(Vector3Add(item.position, {0.0f, 0.20f, 0.0f}), {0.14f, 0.04f, 0.14f}, RAYWHITE);
            break;
        }
        if (i == highlightedItem) {
            DrawSphereWires(item.position, 0.28f, 8, 24, {220, 207, 158, 180});
        }
    }
}

} // namespace engine
