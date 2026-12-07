#pragma once
#include "engine/SceneDocument.hpp"
namespace engine {
constexpr int maxPointLights = 16;
void validateLighting(const SceneLighting &lighting);
void validatePointLight(const PointLightOptions &light);
bool samePointLight(const SceneObject &a, const SceneObject &b);
SceneLighting effectiveLighting(const SceneDocument &scene);
int shadowResolution(int quality);
struct ShadowView {
    Camera3D camera{};
    Matrix projection{}, viewProjection{};
};
ShadowView sceneShadowView(Vector3 focus, Vector3 sun, float distance, int resolution);
bool intersectsShadow(const BoundingBox &bounds, Matrix lightVP);
} // namespace engine
