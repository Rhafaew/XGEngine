#include "engine/SceneGraph.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/Prefab.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
namespace engine {
namespace {
void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
void merge(std::optional<BoundingBox> &target, const std::optional<BoundingBox> &box) {
    if (!box)
        return;
    if (!target)
        target = box;
    else {
        target->min = Vector3Min(target->min, box->min);
        target->max = Vector3Max(target->max, box->max);
    }
}
void requireEditable(const SceneDocument &scene, const SceneGraph &graph,
                     const std::vector<std::string> &ids) {
    check(!ids.empty(), "Selecione objetos para organizar.");
    for (const auto &id : graph.subtree(ids)) {
        const auto i = graph.index(id);
        check(!graph.hidden(i) && !graph.locked(i),
              "A subarvore contem objetos ocultos/bloqueados. Mostre e desbloqueie antes de editar.");
    }
    (void)scene;
}
} // namespace
BoundingBox matrixBounds(Matrix matrix, BoundingBox local) {
    BoundingBox out{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
    for (int i = 0; i < 8; ++i) {
        const auto p = Vector3Transform({i & 1 ? local.max.x : local.min.x, i & 2 ? local.max.y : local.min.y,
                                         i & 4 ? local.max.z : local.min.z},
                                        matrix);
        out.min = Vector3Min(out.min, p);
        out.max = Vector3Max(out.max, p);
    }
    return out;
}
SceneGraph::SceneGraph(const SceneDocument &scene) : scene_(scene) {
    const auto count = scene.objects.size();
    worlds_.resize(count);
    parents_.assign(count, -1);
    depths_.assign(count, 0);
    hidden_.resize(count);
    locked_.resize(count);
    children_.resize(count);
    bounds_.resize(count);
    visibleBounds_.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        check(indexes_.emplace(scene.objects[i].id, i).second, "ID duplicado na hierarquia.");
    for (std::size_t i = 0; i < count; ++i) {
        const auto &o = scene.objects[i];
        if (o.parent.empty())
            order_.push_back(i);
        else {
            const auto found = indexes_.find(o.parent);
            check(found != indexes_.end() && found->second != i,
                  "Pai ausente ou objeto definido como proprio pai.");
            parents_[i] = int(found->second);
            children_[found->second].push_back(i);
        }
    }
    for (std::size_t cursor = 0; cursor < order_.size(); ++cursor) {
        const auto i = order_[cursor];
        const auto &o = scene.objects[i];
        worlds_[i] = objectMatrix(o);
        hidden_[i] = o.editorHidden;
        locked_[i] = o.editorLocked;
        if (parents_[i] >= 0) {
            const auto p = std::size_t(parents_[i]);
            depths_[i] = depths_[p] + 1;
            check(depths_[i] <= 128, "Hierarquia excede 128 niveis.");
            worlds_[i] = MatrixMultiply(worlds_[i], worlds_[p]);
            hidden_[i] = hidden_[i] || hidden_[p];
            locked_[i] = locked_[i] || locked_[p];
        }
        for (const auto value : MatrixToFloatV(worlds_[i]).v)
            check(std::isfinite(value) && std::abs(value) < 1000000,
                  "Transformacao mundial fora dos limites.");
        check(MatrixDeterminant(worlds_[i]) > 1e-12f,
              "Escala acumulada da hierarquia muito pequena ou invalida.");
        if (const auto local = localEditorBounds(scene, o))
            bounds_[i] = matrixBounds(worlds_[i], *local);
        if (!hidden_[i])
            visibleBounds_[i] = bounds_[i];
        order_.insert(order_.end(), children_[i].begin(), children_[i].end());
    }
    check(order_.size() == count, "Ciclo na hierarquia de objetos.");
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto i = *it;
        for (const auto child : children_[i]) {
            merge(bounds_[i], bounds_[child]);
            merge(visibleBounds_[i], visibleBounds_[child]);
        }
    }
}
std::size_t SceneGraph::index(const std::string &id) const {
    const auto it = indexes_.find(id);
    check(it != indexes_.end(), "Objeto ausente na hierarquia.");
    return it->second;
}
Matrix SceneGraph::parentWorld(const std::string &id) const {
    const auto p = parents_[index(id)];
    return p < 0 ? MatrixIdentity() : worlds_[std::size_t(p)];
}
bool SceneGraph::descendant(const std::string &child, const std::string &ancestor) const {
    const auto target = index(ancestor);
    for (int i = int(index(child)); i >= 0; i = parents_[std::size_t(i)])
        if (std::size_t(i) == target)
            return true;
    return false;
}
std::vector<std::string> SceneGraph::roots(const std::vector<std::string> &ids) const {
    const std::unordered_set<std::string> selected(ids.begin(), ids.end());
    std::vector<std::string> result;
    std::unordered_set<std::string> emitted;
    for (const auto &id : ids) {
        const auto i = index(id);
        bool ancestor = false;
        for (int p = parents_[i]; p >= 0; p = parents_[std::size_t(p)])
            if (selected.count(scene_.objects[std::size_t(p)].id)) {
                ancestor = true;
                break;
            }
        if (!ancestor && emitted.insert(id).second)
            result.push_back(id);
    }
    return result;
}
std::vector<std::string> SceneGraph::subtree(const std::vector<std::string> &ids) const {
    std::unordered_set<std::string> selected(ids.begin(), ids.end());
    for (const auto &id : ids)
        index(id);
    std::vector<std::string> result;
    for (const auto i : order_)
        if (selected.count(scene_.objects[i].id) ||
            (parents_[i] >= 0 && selected.count(scene_.objects[std::size_t(parents_[i])].id))) {
            selected.insert(scene_.objects[i].id);
            result.push_back(scene_.objects[i].id);
        }
    return result;
}
BoundingBox SceneGraph::bounds(std::size_t i, bool visibleOnly) const {
    const auto &box = visibleOnly ? visibleBounds_.at(i) : bounds_.at(i);
    if (box)
        return *box;
    const Vector3 p{worlds_.at(i).m12, worlds_.at(i).m13, worlds_.at(i).m14};
    return {Vector3Subtract(p, {.12f, .12f, .12f}), Vector3Add(p, {.12f, .12f, .12f})};
}
bool decomposeTransform(Matrix matrix, SceneObject &result) {
    for (const auto value : MatrixToFloatV(matrix).v)
        if (!std::isfinite(value))
            return false;
    const auto x = Vector3Normalize(Vector3{matrix.m0, matrix.m1, matrix.m2});
    const auto y = Vector3Normalize(Vector3{matrix.m4, matrix.m5, matrix.m6});
    const auto z = Vector3Normalize(Vector3{matrix.m8, matrix.m9, matrix.m10});
    if (std::abs(Vector3DotProduct(x, y)) > 0.0001f || std::abs(Vector3DotProduct(x, z)) > 0.0001f ||
        std::abs(Vector3DotProduct(y, z)) > 0.0001f || MatrixDeterminant(matrix) <= 0)
        return false;
    SceneObject next = result;
    MatrixDecompose(matrix, &next.position, &next.rotation, &next.scale);
    if (!std::isfinite(QuaternionLength(next.rotation)) || Vector3Length(next.position) >= 100000 ||
        std::min({next.scale.x, next.scale.y, next.scale.z}) < .001f || Vector3Length(next.scale) >= 10000)
        return false;
    next.rotation = QuaternionNormalize(next.rotation);
    const auto original = MatrixToFloatV(matrix), rebuilt = MatrixToFloatV(objectMatrix(next));
    for (int i = 0; i < 16; ++i)
        if (std::abs(original.v[i] - rebuilt.v[i]) > .0001f * std::max(1.f, std::abs(original.v[i])))
            return false;
    result = next;
    return true;
}
void setWorldMatrix(SceneDocument &scene, const std::string &id, Matrix world) {
    const SceneGraph graph(scene);
    const auto index = graph.index(id);
    auto &o = scene.objects[index];
    const auto local = MatrixMultiply(world, MatrixInvert(graph.parentWorld(id)));
    auto next = o;
    check(decomposeTransform(local, next), "A operacao exige cisalhamento ou escala fora dos limites. Use "
                                           "escala uniforme no pai ou edite no espaco Local.");
    next.transformOverride = true;
    auto candidate = scene;
    candidate.objects[index] = next;
    candidate.validate(); // A valid local TRS must also keep descendant worlds valid.
    o = next;
}
void reparentObjects(SceneDocument &scene, const std::vector<std::string> &ids, const std::string &parent,
                     bool keepWorld) {
    const SceneGraph graph(scene);
    requireEditable(scene, graph, ids);
    const auto roots = graph.roots(ids);
    if (!parent.empty()) {
        const auto p = graph.index(parent);
        check(!graph.hidden(p) && !graph.locked(p), "O novo pai esta oculto ou bloqueado.");
        for (const auto &id : roots)
            check(!graph.descendant(parent, id), "A troca criaria um ciclo na hierarquia.");
    }
    auto next = scene;
    const auto parentMatrix = parent.empty() ? MatrixIdentity() : graph.world(parent);
    for (const auto &id : roots) {
        auto &o = next.objects[graph.index(id)];
        if (o.parent == parent)
            continue;
        if (keepWorld)
            check(decomposeTransform(MatrixMultiply(graph.world(id), MatrixInvert(parentMatrix)), o),
                  "Nao e possivel manter a forma sem cisalhamento. Use escala uniforme no pai ou desmarque "
                  "Manter transformacao mundial.");
        o.parent = parent;
        o.parentOverride = true;
        o.transformOverride = true;
    }
    next.validate();
    scene = std::move(next);
}
std::string groupObjects(SceneDocument &scene, const std::vector<std::string> &ids, const std::string &name) {
    const SceneGraph graph(scene);
    requireEditable(scene, graph, ids);
    const auto roots = graph.roots(ids);
    std::optional<BoundingBox> bounds;
    for (const auto &id : roots)
        merge(bounds, graph.bounds(graph.index(id)));
    auto parent = scene.objects[graph.index(roots.front())].parent;
    for (const auto &id : roots)
        if (scene.objects[graph.index(id)].parent != parent)
            parent.clear();
    const auto center = Vector3Scale(Vector3Add(bounds->min, bounds->max), .5f);
    SceneObject group;
    group.id = newSceneId();
    group.name = name;
    group.group = true;
    group.local = true;
    group.parent = parent;
    group.parentOverride = true;
    group.position =
        Vector3Transform(center, MatrixInvert(parent.empty() ? MatrixIdentity() : graph.world(parent)));
    auto next = scene;
    next.objects.push_back(group);
    reparentObjects(next, roots, group.id, true);
    next.validate();
    scene = std::move(next);
    return group.id;
}
std::vector<std::string> ungroupObject(SceneDocument &scene, const std::string &id) {
    const SceneGraph graph(scene);
    requireEditable(scene, graph, {id});
    const auto i = graph.index(id);
    check(scene.objects[i].group, "Selecione um grupo para desagrupar.");
    check(!prefabFor(scene, id), "Desvincule o prefab antes de desagrupar seus nos.");
    std::vector<std::string> children;
    for (const auto child : graph.children(i))
        children.push_back(scene.objects[child].id);
    auto next = scene;
    if (!children.empty())
        reparentObjects(next, children, scene.objects[i].parent, true);
    if (!scene.objects[i].local)
        next.deleted.push_back(id);
    next.objects.erase(next.objects.begin() + std::ptrdiff_t(i));
    next.validate();
    scene = std::move(next);
    return children;
}
} // namespace engine
