#pragma once
#include "engine/SceneDocument.hpp"
#include <optional>
#include <unordered_set>
namespace editor {
class ObjectSelection {
  public:
    const std::vector<std::string> &ids() const { return ids_; }
    const std::string &active() const;
    bool contains(const std::string &id) const;
    std::size_t size() const { return ids_.size(); }
    void clear();
    void setOnly(const std::string &id);
    void set(const std::vector<std::string> &ids);
    void click(const engine::SceneDocument &scene, const std::string &id, bool toggle, bool range = false,
               const std::vector<std::string> *visibleOrder = nullptr);
    void selectAll(const engine::SceneDocument &scene);
    void prune(const engine::SceneDocument &scene);

  private:
    std::vector<std::string> ids_;
    std::unordered_set<std::string> members_;
    std::string anchor_;
};
bool selectionEditable(const engine::SceneDocument &scene, const std::vector<std::string> &ids);
std::optional<BoundingBox> selectionBounds(const engine::SceneDocument &scene,
                                           const std::vector<std::string> &ids, bool visibleOnly = false);
// Single object uses its original TRS. Groups use the center of their world bounds.
Matrix selectionMatrix(const engine::SceneDocument &scene, const std::vector<std::string> &ids,
                       bool localAxes);
std::vector<std::string> duplicateObjects(engine::SceneDocument &scene, const std::vector<std::string> &ids);
bool deleteObjects(engine::SceneDocument &scene, const std::vector<std::string> &ids);
// Selection flags and show/unlock-all are editable even when geometry is protected.
bool setObjectFlags(engine::SceneDocument &scene, const std::vector<std::string> &ids, bool hidden,
                    bool value);
} // namespace editor
