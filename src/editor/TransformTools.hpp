#pragma once
#include "engine/SceneDocument.hpp"
#include "editor/ObjectSelection.hpp"
#include <array>
#include <optional>
namespace editor {
enum class TransformMode { Move, Rotate, Scale };
std::array<float, 16> gizmoMatrix(Matrix matrix);
Matrix engineMatrix(const std::array<float, 16> &matrix);
bool sameTransform(const engine::SceneObject &a, const engine::SceneObject &b);
// Changes only the selected operation, retaining the other components exactly.
bool applyTransform(engine::SceneObject &object, Matrix matrix, TransformMode mode);
bool alignToGrid(engine::SceneObject &object, float step);
// Sweeps selection bounds against modern static surfaces; legacy supports retain
// their world boxes. Falls back to the editor plane Y=0.
bool dropToGround(engine::SceneDocument &scene, const std::string &id);
bool alignSelectionToGrid(engine::SceneDocument &scene, const std::vector<std::string> &ids, float step);
bool dropSelectionToGround(engine::SceneDocument &scene, const std::vector<std::string> &ids);
class TransformDrag {
  public:
    bool active() const { return before_.has_value(); }
    void begin(const engine::SceneDocument &scene, const std::string &id);
    void begin(const engine::SceneDocument &scene, const std::vector<std::string> &ids, bool localAxes);
    std::optional<Matrix> groupMatrix() const {
        return active() ? std::optional<Matrix>{current_} : std::nullopt;
    }
    bool apply(engine::SceneDocument &scene, Matrix matrix, TransformMode mode, float rotationSnap = 0);
    // A completed drag supplies one undo snapshot; cancelling/no-op restores the original scene.
    std::optional<engine::SceneDocument> finish(engine::SceneDocument &scene, bool cancel);

  private:
    std::optional<engine::SceneDocument> before_;
    bool single_ = true;
    std::vector<std::string> ids_;
    std::vector<std::size_t> indexes_;
    Matrix pivot_{}, current_{};
};
} // namespace editor
