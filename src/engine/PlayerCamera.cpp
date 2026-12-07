#include "engine/PlayerCamera.hpp"
#include "engine/CollisionWorld.hpp"

#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace engine {

bool PlayerCamera::restore(const PlayerCameraState &state) {
    if (!std::isfinite(state.yaw) || !std::isfinite(state.pitch) || !std::isfinite(state.distance) ||
        std::abs(state.pitch) > 85.0f * DEG2RAD || state.distance < 1.5f || state.distance > 8.0f)
        return false;
    yaw_ = state.yaw;
    pitch_ = state.pitch;
    distance_ = state.distance;
    thirdPerson_ = state.thirdPerson;
    return true;
}

void PlayerCamera::resetOrientation() {
    yaw_ = PI;
    pitch_ = -0.15f;
}

void PlayerCamera::rotate(Vector2 mouseDelta) {
    yaw_ -= mouseDelta.x * 0.0025f;
    pitch_ = std::clamp(pitch_ - mouseDelta.y * 0.0025f, -85.0f * DEG2RAD, 85.0f * DEG2RAD);
}

void PlayerCamera::zoom(float wheelMovement) {
    if (thirdPerson_)
        distance_ = std::clamp(distance_ - wheelMovement * 0.5f, 1.5f, 8.0f);
}

Vector3 PlayerCamera::forward() const {
    const float horizontal = std::cos(pitch_);
    return {std::sin(yaw_) * horizontal, std::sin(pitch_), std::cos(yaw_) * horizontal};
}

Vector3 PlayerCamera::horizontalForward() const { return {std::sin(yaw_), 0.0f, std::cos(yaw_)}; }

Vector3 PlayerCamera::horizontalRight() const { return {-std::cos(yaw_), 0.0f, std::sin(yaw_)}; }

Camera3D PlayerCamera::view(Vector3 eyePosition, const std::vector<Solid> &solids, const HeightField *terrain,
                            const CollisionWorld *world) const {
    Camera3D camera{};
    camera.position = eyePosition;
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 70.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    const Vector3 direction = forward();
    if (thirdPerson_) {
        // Deslocamento de ombro deixa a mira ao lado do modelo do personagem.
        const Vector3 offset =
            Vector3Add(Vector3Scale(direction, -distance_), Vector3Scale(horizontalRight(), 0.65f));
        float safeDistance = Vector3Length(offset);
        const Ray boom{eyePosition, Vector3Normalize(offset)};
        constexpr Vector3 margin{0.18f, 0.18f, 0.18f};
        if (terrain) {
            const auto hit = terrain->raycast(boom, safeDistance, 0.20f);
            if (hit.hit)
                safeDistance = std::max(0.0f, hit.distance - 0.04f);
        }
        if (world) {
            const auto hit = world->raycast(boom, safeDistance, .18f);
            if (hit.hit)
                safeDistance = std::max(0.f, hit.distance - .04f);
        }
        for (const auto &solid : solids) {
            if (world)
                break;
            // Expandir a caixa equivale a reservar espaco para a camera.
            const BoundingBox expanded{Vector3Subtract(solid.bounds.min, margin),
                                       Vector3Add(solid.bounds.max, margin)};
            const auto hit = GetRayCollisionBox(boom, expanded);
            if (hit.hit)
                safeDistance = std::min(safeDistance, std::max(0.0f, hit.distance - 0.04f));
        }
        camera.position = Vector3Add(eyePosition, Vector3Scale(boom.direction, safeDistance));
    }
    camera.target = Vector3Add(camera.position, direction);
    return camera;
}

} // namespace engine
