#include "editor/ViewportControls.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
namespace editor {
namespace {
float distance(const Camera3D &camera) {
    return std::max(.05f, Vector3Distance(camera.position, camera.target));
}
Vector3 eyeDirection(const Camera3D &camera) {
    auto offset = Vector3Subtract(camera.position, camera.target);
    return Vector3LengthSqr(offset) > .000001f ? Vector3Normalize(offset) : Vector3{0, 0, 1};
}
void zoom(Camera3D &camera, float amount) {
    const float factor = std::exp(std::clamp(amount, -4.f, 4.f));
    if (camera.projection == CAMERA_ORTHOGRAPHIC)
        camera.fovy = std::clamp(camera.fovy * factor, .02f, 20000.f);
    else
        camera.position =
            Vector3Add(camera.target, Vector3Scale(eyeDirection(camera),
                                                   std::clamp(distance(camera) * factor, .05f, 10000.f)));
}
} // namespace
bool viewportBlocked(bool textInput, bool itemActive, bool popup, bool transformActive) {
    return textInput || popup || (itemActive && !transformActive);
}
void ViewportNavigation::update(Camera3D &camera, const ViewportInput &input, Vector2 size) {
    if (!input.focused || input.blocked || input.leftDown) {
        cancel();
        return;
    }
    if (!input.middleDown)
        cancel();
    // Start only inside the image on a fresh press. Never resume a held button
    // after a modal, text field, gizmo drag or focus loss.
    if (input.middlePressed && input.middleDown && input.hovered) {
        gesture_ = input.shift ? Gesture::Pan : input.control ? Gesture::Zoom : Gesture::Orbit;
        return; // Discard mouse motion from before the button press.
    }
    if (gesture_ == Gesture::Orbit && (input.delta.x || input.delta.y)) {
        const auto offset = eyeDirection(camera);
        const float yaw = std::atan2(offset.x, offset.z) - input.delta.x * .006f;
        const float pitch = std::clamp(std::asin(std::clamp(offset.y, -1.f, 1.f)) + input.delta.y * .006f,
                                       -PI * .5f + .01f, PI * .5f - .01f);
        const Vector3 direction{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                                std::cos(yaw) * std::cos(pitch)};
        camera.position = Vector3Add(camera.target, Vector3Scale(direction, distance(camera)));
        camera.up = {0, 1, 0};
    } else if (gesture_ == Gesture::Pan) {
        const auto forward = Vector3Negate(eyeDirection(camera));
        const auto right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
        const auto up = Vector3Normalize(Vector3CrossProduct(right, forward));
        const float height = camera.projection == CAMERA_ORTHOGRAPHIC
                                 ? camera.fovy
                                 : 2 * distance(camera) * std::tan(camera.fovy * DEG2RAD * .5f);
        const auto shift =
            Vector3Scale(Vector3Add(Vector3Scale(right, -input.delta.x), Vector3Scale(up, input.delta.y)),
                         height / std::max(1.f, size.y));
        camera.position = Vector3Add(camera.position, shift);
        camera.target = Vector3Add(camera.target, shift);
    } else if (gesture_ == Gesture::Zoom)
        zoom(camera, input.delta.y * .01f);
    if (!active() && input.hovered && !input.middleDown && input.wheel)
        zoom(camera, -input.wheel * .16f);
}
void ViewportNavigation::frameBounds(Camera3D &camera, BoundingBox bounds, float aspect) {
    cancel();
    aspect = std::max(.01f, aspect);
    const auto direction = eyeDirection(camera);
    const float radius = std::max(.25f, Vector3Distance(bounds.min, bounds.max) * .5f);
    const float fov = camera.projection == CAMERA_PERSPECTIVE ? camera.fovy : perspectiveFov_;
    const float halfAngle = std::min(fov * DEG2RAD * .5f, std::atan(std::tan(fov * DEG2RAD * .5f) * aspect));
    const float fitDistance = radius * 1.12f / std::sin(halfAngle);
    camera.target = Vector3Scale(Vector3Add(bounds.min, bounds.max), .5f);
    camera.position = Vector3Add(camera.target, Vector3Scale(direction, fitDistance));
    if (camera.projection == CAMERA_ORTHOGRAPHIC)
        camera.fovy = radius * 2 * 1.12f * std::max(1.f, 1 / aspect);
}
void ViewportNavigation::orthographic(Camera3D &camera) {
    if (camera.projection == CAMERA_ORTHOGRAPHIC)
        return;
    perspectiveFov_ = camera.fovy;
    camera.fovy = 2 * distance(camera) * std::tan(perspectiveFov_ * DEG2RAD * .5f);
    camera.projection = CAMERA_ORTHOGRAPHIC;
}
void ViewportNavigation::toggleProjection(Camera3D &camera) {
    cancel();
    if (camera.projection == CAMERA_PERSPECTIVE)
        orthographic(camera);
    else {
        const float fitDistance = camera.fovy / (2 * std::tan(perspectiveFov_ * DEG2RAD * .5f));
        camera.position = Vector3Add(camera.target, Vector3Scale(eyeDirection(camera), fitDistance));
        camera.fovy = perspectiveFov_;
        camera.projection = CAMERA_PERSPECTIVE;
    }
}
void ViewportNavigation::axisView(Camera3D &camera, CameraView view, bool opposite) {
    cancel();
    orthographic(camera);
    Vector3 direction = view == CameraView::Top     ? Vector3{0, 1, 0}
                        : view == CameraView::Right ? Vector3{1, 0, 0}
                                                    : Vector3{0, 0, 1};
    if (opposite)
        direction = Vector3Negate(direction);
    camera.position = Vector3Add(camera.target, Vector3Scale(direction, distance(camera)));
    camera.up = view == CameraView::Top ? Vector3{0, 0, opposite ? 1.f : -1.f} : Vector3{0, 1, 0};
}
Matrix editorProjection(const Camera3D &camera, double aspect, double nearPlane, double farPlane) {
    if (camera.projection == CAMERA_ORTHOGRAPHIC) {
        const double halfHeight = camera.fovy * .5;
        return MatrixOrtho(-halfHeight * aspect, halfHeight * aspect, -halfHeight, halfHeight, nearPlane,
                           farPlane);
    }
    return MatrixPerspective(camera.fovy * DEG2RAD, aspect, nearPlane, farPlane);
}
std::optional<TransformMode> editorToolShortcut(bool move, bool rotate, bool scale, bool modifiers) {
    if (modifiers)
        return {};
    if (move)
        return TransformMode::Move;
    if (rotate)
        return TransformMode::Rotate;
    if (scale)
        return TransformMode::Scale;
    return {};
}
} // namespace editor
