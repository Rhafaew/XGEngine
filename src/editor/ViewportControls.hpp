#pragma once
#include "editor/TransformTools.hpp"
#include <optional>
namespace editor {
// ImGui captures an immovable window after clicking its image. That capture
// must not disable a gizmo gesture which already owns the interaction.
bool viewportBlocked(bool textInput, bool itemActive, bool popup, bool transformActive);
struct ViewportInput {
    bool hovered = false, blocked = false, focused = true;
    bool middlePressed = false, middleDown = false, leftDown = false;
    bool shift = false, control = false;
    Vector2 delta{};
    float wheel = 0;
};
enum class CameraView { Front, Right, Top };
// Camera-only state: navigation never changes the scene or its undo history.
class ViewportNavigation {
  public:
    void update(Camera3D &camera, const ViewportInput &input, Vector2 viewportSize);
    void cancel() { gesture_ = Gesture::None; }
    bool active() const { return gesture_ != Gesture::None; }
    void frameBounds(Camera3D &camera, BoundingBox bounds, float aspect);
    void axisView(Camera3D &camera, CameraView view, bool opposite);
    void toggleProjection(Camera3D &camera);

  private:
    enum class Gesture { None, Orbit, Pan, Zoom };
    Gesture gesture_ = Gesture::None;
    float perspectiveFov_ = 55;
    void orthographic(Camera3D &camera);
};
// Shared with the gizmo so rendering, handles and picking agree in both projections.
Matrix editorProjection(const Camera3D &camera, double aspect, double nearPlane, double farPlane);
std::optional<TransformMode> editorToolShortcut(bool move, bool rotate, bool scale, bool modifiers);
} // namespace editor
