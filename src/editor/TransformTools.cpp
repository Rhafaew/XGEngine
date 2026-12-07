#include "editor/TransformTools.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/TransformComparison.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
namespace editor {
namespace {
bool finite(Vector3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
engine::SceneObject &find(engine::SceneDocument &scene, const std::string &id) {
    const auto it =
        std::find_if(scene.objects.begin(), scene.objects.end(), [&](const auto &o) { return o.id == id; });
    if (it == scene.objects.end())
        throw std::runtime_error("Selecione um objeto valido.");
    return *it;
}
void validate(const engine::SceneObject &o) {
    if (!finite(o.position) || Vector3Length(o.position) >= 100000 || !finite(o.scale) ||
        std::min({o.scale.x, o.scale.y, o.scale.z}) < .001f || Vector3Length(o.scale) >= 10000 ||
        !std::isfinite(QuaternionLength(o.rotation)) || std::abs(QuaternionLength(o.rotation) - 1) > .001f)
        throw std::runtime_error("Transformacao fora dos limites da cena.");
}
void editable(const engine::SceneObject &o) {
    if (o.editorLocked || o.editorHidden)
        throw std::runtime_error("Mostre e desbloqueie o objeto antes de modificar sua geometria.");
}
} // namespace
std::array<float, 16> gizmoMatrix(Matrix m) {
    const auto a = MatrixToFloatV(m);
    std::array<float, 16> result{};
    std::copy(a.v, a.v + 16, result.begin());
    return result;
}
Matrix engineMatrix(const std::array<float, 16> &a) {
    return {a[0], a[4], a[8],  a[12], a[1], a[5], a[9],  a[13],
            a[2], a[6], a[10], a[14], a[3], a[7], a[11], a[15]};
}
bool sameTransform(const engine::SceneObject &a, const engine::SceneObject &b) {
    return Vector3Distance(a.position, b.position) < .00001f && Vector3Distance(a.scale, b.scale) < .00001f &&
           engine::sameRotation(a.rotation, b.rotation);
}
bool applyTransform(engine::SceneObject &object, Matrix matrix, TransformMode mode) {
    editable(object);
    const auto values = gizmoMatrix(matrix);
    for (const auto v : values)
        if (!std::isfinite(v))
            throw std::runtime_error("Matriz de transformacao invalida.");
    Vector3 position{}, scale{};
    Quaternion rotation{};
    MatrixDecompose(matrix, &position, &rotation, &scale);
    if (std::min({scale.x, scale.y, scale.z}) <= 0)
        throw std::runtime_error("A escala deve permanecer positiva.");
    auto next = object;
    switch (mode) {
    case TransformMode::Move:
        next.position = position;
        break;
    case TransformMode::Rotate:
        next.rotation = QuaternionNormalize(rotation);
        break;
    case TransformMode::Scale:
        next.scale = {std::max(.001f, scale.x), std::max(.001f, scale.y), std::max(.001f, scale.z)};
        break;
    }
    validate(next);
    if (sameTransform(object, next))
        return false;
    next.transformOverride = true;
    object = next;
    return true;
}
bool alignToGrid(engine::SceneObject &object, float step) {
    editable(object);
    if (!std::isfinite(step) || step < .001f || step > 1000)
        throw std::runtime_error("Passo da grade invalido.");
    auto next = object;
    next.position = {std::round(object.position.x / step) * step, std::round(object.position.y / step) * step,
                     std::round(object.position.z / step) * step};
    validate(next);
    if (sameTransform(object, next))
        return false;
    next.transformOverride = true;
    object = next;
    return true;
}
bool dropToGround(engine::SceneDocument &scene, const std::string &id) {
    // Keep references to an existing object valid, as the original single-object API did.
    auto next = scene;
    const bool changed = dropSelectionToGround(next, {id});
    if (changed)
        find(scene, id) = find(next, id);
    return changed;
}
void TransformDrag::begin(const engine::SceneDocument &scene, const std::string &id) {
    begin(scene, std::vector<std::string>{id}, false);
}
void TransformDrag::begin(const engine::SceneDocument &scene, const std::vector<std::string> &ids,
                          bool localAxes) {
    if (active() || !selectionEditable(scene, ids))
        throw std::runtime_error("Selecione subarvores visiveis e desbloqueadas para transformar.");
    const engine::SceneGraph graph(scene);
    pivot_ = current_ = selectionMatrix(scene, ids, localAxes);
    before_ = scene;
    ids_ = graph.roots(ids);
    single_ = ids.size() == 1;
    for (const auto &id : ids_)
        indexes_.push_back(graph.index(id));
}
bool TransformDrag::apply(engine::SceneDocument &scene, Matrix matrix, TransformMode mode,
                          float rotationSnap) {
    if (!active())
        throw std::runtime_error("Arrasto de transformacao nao iniciado.");
    if (!selectionEditable(scene, ids_))
        throw std::runtime_error("A subarvore possui objetos protegidos ou ausentes.");
    for (const auto value : gizmoMatrix(matrix))
        if (!std::isfinite(value))
            throw std::runtime_error("Matriz invalida.");
    Vector3 center{}, oldScale{}, position{}, scale{};
    Quaternion orientation{}, rotation{};
    MatrixDecompose(pivot_, &center, &orientation, &oldScale);
    MatrixDecompose(matrix, &position, &rotation, &scale);
    if (std::min({scale.x, scale.y, scale.z}) <= 0)
        throw std::runtime_error("A escala deve permanecer positiva.");
    auto delta = QuaternionNormalize(QuaternionMultiply(rotation, QuaternionInvert(orientation)));
    if (mode == TransformMode::Rotate && rotationSnap != 0) {
        if (!std::isfinite(rotationSnap) || rotationSnap < 1 || rotationSnap > 180)
            throw std::runtime_error("Incremento de rotacao invalido.");
        Vector3 axis{};
        float angle{};
        QuaternionToAxisAngle(delta, &axis, &angle);
        const auto increment = rotationSnap * DEG2RAD;
        delta = QuaternionFromAxisAngle(axis, std::round(angle / increment) * increment);
    }
    const Vector3 ratios{scale.x / oldScale.x, scale.y / oldScale.y, scale.z / oldScale.z};
    float factor = ratios.x;
    if (std::abs(ratios.y - 1) > std::abs(factor - 1))
        factor = ratios.y;
    if (std::abs(ratios.z - 1) > std::abs(factor - 1))
        factor = ratios.z;
    const engine::SceneGraph graph(*before_);
    auto next = scene;
    bool changed = false;
    for (const auto index : indexes_) {
        const auto &original = before_->objects[index];
        if (index >= next.objects.size() || next.objects[index].id != original.id ||
            next.objects[index].parent != original.parent)
            throw std::runtime_error("A estrutura da cena mudou durante o gesto.");
        auto candidate = original;
        if (mode == TransformMode::Scale && single_) {
            candidate.scale = Vector3Multiply(original.scale, ratios);
            validate(candidate);
        } else {
            auto world = graph.world(index);
            if (mode == TransformMode::Move) {
                const auto move = Vector3Subtract(position, center);
                world.m12 += move.x;
                world.m13 += move.y;
                world.m14 += move.z;
            } else {
                const auto operation = mode == TransformMode::Rotate ? QuaternionToMatrix(delta)
                                                                     : MatrixScale(factor, factor, factor);
                world = MatrixMultiply(
                    MatrixMultiply(MatrixMultiply(world, MatrixTranslate(-center.x, -center.y, -center.z)),
                                   operation),
                    MatrixTranslate(center.x, center.y, center.z));
            }
            const auto local = MatrixMultiply(world, MatrixInvert(graph.parentWorld(original.id)));
            if (!engine::decomposeTransform(local, candidate))
                throw std::runtime_error(
                    "Transformacao exige cisalhamento. Use escala uniforme no pai ou propriedades Locais.");
            if (mode == TransformMode::Move) {
                candidate.rotation = original.rotation;
                candidate.scale = original.scale;
            }
            if (mode == TransformMode::Rotate && original.parent.empty())
                candidate.scale = original.scale;
            if (mode == TransformMode::Rotate && single_)
                candidate.position = original.position;
        }
        candidate.transformOverride = original.transformOverride || !sameTransform(original, candidate);
        changed |= !sameTransform(next.objects[index], candidate);
        next.objects[index] = candidate;
    }
    next.validate();
    // Geometry changes do not replace the object vector: existing inspector/widget
    // references remain valid. Commit only after every candidate has validated.
    for (const auto index : indexes_) {
        auto &target = scene.objects[index];
        const auto &candidate = next.objects[index];
        target.position = candidate.position;
        target.rotation = candidate.rotation;
        target.scale = candidate.scale;
        target.transformOverride = candidate.transformOverride;
    }
    engine::SceneObject pivot;
    pivot.position = mode == TransformMode::Move ? position : center;
    pivot.rotation = mode == TransformMode::Rotate ? QuaternionMultiply(delta, orientation) : orientation;
    pivot.scale =
        mode == TransformMode::Scale ? (single_ ? scale : Vector3{factor, factor, factor}) : oldScale;
    current_ = engine::objectMatrix(pivot);
    return changed;
}
std::optional<engine::SceneDocument> TransformDrag::finish(engine::SceneDocument &scene, bool cancel) {
    if (!active())
        return {};
    bool changed = false;
    for (const auto index : indexes_) {
        if (index >= scene.objects.size() || scene.objects[index].id != before_->objects[index].id) {
            cancel = true;
            break;
        }
        changed |= !sameTransform(before_->objects[index], scene.objects[index]);
    }
    auto original = std::move(before_);
    before_.reset();
    ids_.clear();
    indexes_.clear();
    if (cancel || !changed) {
        scene = std::move(*original);
        return {};
    }
    return original;
}
bool alignSelectionToGrid(engine::SceneDocument &scene, const std::vector<std::string> &ids, float step) {
    auto pivot = engine::SceneObject{};
    MatrixDecompose(selectionMatrix(scene, ids, false), &pivot.position, &pivot.rotation, &pivot.scale);
    alignToGrid(pivot, step);
    TransformDrag drag;
    drag.begin(scene, ids, false);
    drag.apply(scene, engine::objectMatrix(pivot), TransformMode::Move);
    return drag.finish(scene, false).has_value();
}
bool dropSelectionToGround(engine::SceneDocument &scene, const std::vector<std::string> &ids) {
    if (!selectionEditable(scene, ids))
        throw std::runtime_error("Selecao protegida ou invalida.");
    const engine::SceneGraph graph(scene);
    const auto affected = graph.subtree(ids);
    const std::unordered_set<std::string> selected(affected.begin(), affected.end());
    std::vector<BoundingBox> supports;
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
        const auto &o = scene.objects[i];
        if (!selected.count(o.id) && !graph.hidden(i))
            if (const auto box = engine::localColliderBounds(scene, o))
                supports.push_back(engine::matrixBounds(graph.world(i), *box));
    }
    std::shared_ptr<const engine::CollisionWorld> exactSupports;
    if (std::any_of(scene.objects.begin(), scene.objects.end(), [&](const auto &o) {
            return !selected.count(o.id) && o.collision && o.boxCollider.enabled &&
                   o.boxCollider.shape != engine::ColliderShape::WorldBox;
        })) {
        auto filtered = scene;
        for (std::size_t i = 0; i < filtered.objects.size(); ++i)
            if (selected.count(filtered.objects[i].id) || graph.hidden(i))
                filtered.objects[i].collision = false;
        exactSupports = engine::buildCollisionWorld(filtered);
    }
    float distance = -INFINITY;
    std::vector<BoundingBox> moving;
    for (const auto &id : affected) {
        const auto i = graph.index(id);
        const auto &o = scene.objects[i];
        if (const auto box = engine::localEditorBounds(scene, o))
            moving.push_back(engine::matrixBounds(graph.world(i), *box));
    }
    if (moving.empty())
        for (const auto &id : graph.roots(ids))
            moving.push_back(graph.bounds(graph.index(id)));
    for (const auto &bounds : moving) {
        float highest = -INFINITY;
        if (exactSupports) {
            const auto hit = exactSupports->sweepBox(bounds, {0, -200000, 0});
            if (hit.hit && hit.normal.y > .1f)
                highest = bounds.min.y - hit.distance;
        }
        for (const auto &b : supports)
            if (!exactSupports && b.max.x > bounds.min.x + .0001f && b.min.x < bounds.max.x - .0001f &&
                b.max.z > bounds.min.z + .0001f && b.min.z < bounds.max.z - .0001f &&
                b.max.y <= bounds.min.y + .02f)
                highest = std::max(highest, b.max.y);
        if (!std::isfinite(highest) && bounds.min.y >= -.02f)
            highest = 0;
        if (std::isfinite(highest))
            distance = std::max(distance, highest - bounds.min.y);
    }
    if (!std::isfinite(distance))
        throw std::runtime_error("Nenhum apoio abaixo do conjunto.");
    engine::SceneObject pivot;
    MatrixDecompose(selectionMatrix(scene, ids, false), &pivot.position, &pivot.rotation, &pivot.scale);
    pivot.position.y += distance;
    TransformDrag drag;
    drag.begin(scene, ids, false);
    drag.apply(scene, engine::objectMatrix(pivot), TransformMode::Move);
    return drag.finish(scene, false).has_value();
}
} // namespace editor
