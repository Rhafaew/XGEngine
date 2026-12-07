#include "engine/SceneLighting.hpp"
#include "raymath.h"
#include <cmath>
#include <stdexcept>
namespace engine {
namespace {
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Parametros de iluminacao fora dos limites.");
}
bool range(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }
} // namespace
void validateLighting(const SceneLighting &l) {
    check(range(l.sunIntensity, 0, 8) && range(l.ambientIntensity, 0, 4) && l.shadowQuality >= 0 &&
          l.shadowQuality <= 3 && range(l.shadowDistance, 8, 200) && range(l.shadowBias, .00001f, .01f) &&
          range(l.shadowNormalBias, 0, .2f) && range(l.shadowStrength, 0, 1));
}
void validatePointLight(const PointLightOptions &l) {
    check(range(l.intensity, 0, 16) && range(l.range, .1f, 100));
}
bool samePointLight(const SceneObject &a, const SceneObject &b) {
    if (a.pointLight.has_value() != b.pointLight.has_value())
        return false;
    if (!a.pointLight)
        return true;
    const auto &x = *a.pointLight, &y = *b.pointLight;
    return x.enabled == y.enabled && ColorToInt(x.color) == ColorToInt(y.color) &&
           std::abs(x.intensity - y.intensity) < .00001f && std::abs(x.range - y.range) < .00001f;
}
SceneLighting effectiveLighting(const SceneDocument &s) {
    if (s.lighting)
        return *s.lighting;
    SceneLighting l;
    l.shadowQuality = 0;
    return l;
}
int shadowResolution(int quality) {
    check(quality >= 0 && quality <= 3);
    return quality == 0 ? 0 : 512 << quality;
}
ShadowView sceneShadowView(Vector3 focus, Vector3 sun, float distance, int resolution) {
    check(Vector3Length(sun) > .001f && range(distance, 8, 200) && resolution > 0);
    const auto direction = Vector3Normalize(sun);
    const Vector3 up = std::abs(direction.y) > .98f ? Vector3{0, 0, 1} : Vector3{0, 1, 0};
    const auto right = Vector3Normalize(Vector3CrossProduct(up, direction));
    const auto vertical = Vector3CrossProduct(direction, right);
    const float texel = distance / resolution;
    // Snap on the light's plane to reduce shimmer as the viewing camera moves.
    for (auto axis : {right, vertical}) {
        const auto coordinate = Vector3DotProduct(focus, axis);
        focus = Vector3Add(focus, Vector3Scale(axis, std::round(coordinate / texel) * texel - coordinate));
    }
    ShadowView out;
    out.camera = {Vector3Add(focus, Vector3Scale(direction, distance * 2)), focus, up, distance,
                  CAMERA_ORTHOGRAPHIC};
    out.projection =
        MatrixOrtho(-distance * .5, distance * .5, -distance * .5, distance * .5, .1, distance * 4);
    out.viewProjection = MatrixMultiply(GetCameraMatrix(out.camera), out.projection);
    return out;
}
bool intersectsShadow(const BoundingBox &box, Matrix vp) {
    Vector3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
    for (int n = 0; n < 8; ++n) {
        const auto p = Vector3Transform(
            {n & 1 ? box.max.x : box.min.x, n & 2 ? box.max.y : box.min.y, n & 4 ? box.max.z : box.min.z},
            vp);
        lo = Vector3Min(lo, p);
        hi = Vector3Max(hi, p);
    }
    return lo.x <= 1 && hi.x >= -1 && lo.y <= 1 && hi.y >= -1 && lo.z <= 1 && hi.z >= -1;
}
} // namespace engine
