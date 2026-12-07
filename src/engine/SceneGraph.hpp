#pragma once
#include "engine/SceneDocument.hpp"
#include <optional>
#include <unordered_map>
namespace engine {
// A validated, parent-first snapshot. Rebuild after modifying local transforms.
class SceneGraph {
  public:
    explicit SceneGraph(const SceneDocument &scene);
    std::size_t index(const std::string &id) const;
    const Matrix &world(const std::string &id) const { return worlds_.at(index(id)); }
    const Matrix &world(std::size_t i) const { return worlds_.at(i); }
    Matrix parentWorld(const std::string &id) const;
    bool hidden(std::size_t i) const { return hidden_.at(i); }
    bool locked(std::size_t i) const { return locked_.at(i); }
    const std::vector<std::size_t> &children(std::size_t i) const { return children_.at(i); }
    const std::vector<std::size_t> &order() const { return order_; }
    int depth(std::size_t i) const { return depths_.at(i); }
    bool descendant(const std::string &child, const std::string &ancestor) const;
    std::vector<std::string> roots(const std::vector<std::string> &ids) const;
    std::vector<std::string> subtree(const std::vector<std::string> &ids) const;
    BoundingBox bounds(std::size_t i, bool visibleOnly = false) const;

  private:
    const SceneDocument &scene_;
    std::unordered_map<std::string, std::size_t> indexes_;
    std::vector<Matrix> worlds_;
    std::vector<int> parents_, depths_;
    std::vector<bool> hidden_, locked_;
    std::vector<std::vector<std::size_t>> children_;
    std::vector<std::size_t> order_;
    std::vector<std::optional<BoundingBox>> bounds_, visibleBounds_;
};
BoundingBox matrixBounds(Matrix matrix, BoundingBox local);
// Returns false for shear, reflection, singularity or non-finite matrices.
bool decomposeTransform(Matrix matrix, SceneObject &result);
void setWorldMatrix(SceneDocument &scene, const std::string &id, Matrix world);
// Atomic topology operations; selection roots avoid applying an ancestor twice.
void reparentObjects(SceneDocument &scene, const std::vector<std::string> &ids, const std::string &parent,
                     bool keepWorld);
std::string groupObjects(SceneDocument &scene, const std::vector<std::string> &ids,
                         const std::string &name = "Grupo");
std::vector<std::string> ungroupObject(SceneDocument &scene, const std::string &id);
} // namespace engine
