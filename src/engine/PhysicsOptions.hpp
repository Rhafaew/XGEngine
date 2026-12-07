#pragma once
#include "raylib.h"
namespace engine {
struct SceneDocument;
struct SceneObject;
constexpr int collisionLayerCount = 8;
constexpr int playerCollisionLayer = 2;
struct CollisionFilter {
    int layer = 0, mask = 255;
};
struct RigidBodyOptions {
    bool enabled = true, lockRotation = false;
    float mass = 1, gravityScale = 1, friction = .6f, restitution = 0;
    float linearDamping = .05f, angularDamping = .05f;
    Vector3 velocity{}; // initial world-space metres/second; never simulation state
};
const char *collisionLayerName(int layer);
bool filtersInteract(CollisionFilter a, CollisionFilter b);
bool sameRigidBody(const SceneObject &a, const SceneObject &b);
void validatePhysics(const SceneDocument &document);
} // namespace engine
