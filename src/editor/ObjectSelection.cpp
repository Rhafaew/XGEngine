#include "editor/ObjectSelection.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/Prefab.hpp"
#include "raymath.h"
#include <algorithm>
#include <stdexcept>
#include <unordered_set>
namespace editor {
namespace {
const engine::SceneObject *find(const engine::SceneDocument &scene, const std::string &id) {
    const auto it =
        std::find_if(scene.objects.begin(), scene.objects.end(), [&](const auto &o) { return o.id == id; });
    return it == scene.objects.end() ? nullptr : &*it;
}
void requireEditable(const engine::SceneDocument &scene, const std::vector<std::string> &ids) {
    if (!selectionEditable(scene, ids))
        throw std::runtime_error("Selecione objetos visiveis e desbloqueados para editar o conjunto.");
}
} // namespace
const std::string &ObjectSelection::active() const {
    static const std::string empty;
    return ids_.empty() ? empty : ids_.back();
}
bool ObjectSelection::contains(const std::string &id) const { return members_.count(id) != 0; }
void ObjectSelection::clear() {
    ids_.clear();
    members_.clear();
    anchor_.clear();
}
void ObjectSelection::setOnly(const std::string &id) {
    clear();
    if (!id.empty()) {
        ids_.push_back(id);
        members_.insert(id);
        anchor_ = id;
    }
}
void ObjectSelection::set(const std::vector<std::string> &ids) {
    clear();
    for (const auto &id : ids)
        if (!id.empty() && members_.insert(id).second)
            ids_.push_back(id);
    anchor_ = active();
}
void ObjectSelection::click(const engine::SceneDocument &scene, const std::string &id, bool toggle,
                            bool range, const std::vector<std::string> *visibleOrder) {
    if (id.empty()) {
        if (!toggle && !range)
            clear();
        return;
    }
    if (!find(scene, id))
        return;
    if (range && visibleOrder) {
        const auto first = std::find(visibleOrder->begin(), visibleOrder->end(), anchor_);
        const auto last = std::find(visibleOrder->begin(), visibleOrder->end(), id);
        if (first != visibleOrder->end() && last != visibleOrder->end()) {
            if (!toggle) {
                ids_.clear();
                members_.clear();
            }
            for (auto it = std::min(first, last); it <= std::max(first, last); ++it)
                if (members_.insert(*it).second)
                    ids_.push_back(*it);
            ids_.erase(std::remove(ids_.begin(), ids_.end(), id), ids_.end());
            ids_.push_back(id);
            return;
        }
        // A collapsed branch can hide the old anchor. Do not select invisible
        // rows by falling back to the serialization order in that case.
        click(scene, id, toggle, false, nullptr);
        return;
    }
    const auto anchor = std::find_if(scene.objects.begin(), scene.objects.end(),
                                     [&](const auto &o) { return o.id == anchor_; });
    const auto target =
        std::find_if(scene.objects.begin(), scene.objects.end(), [&](const auto &o) { return o.id == id; });
    if (range && anchor != scene.objects.end()) {
        if (!toggle) {
            ids_.clear();
            members_.clear();
        }
        const auto first = std::min(anchor, target), last = std::max(anchor, target);
        for (auto it = first; it <= last; ++it)
            if (members_.insert(it->id).second)
                ids_.push_back(it->id);
        ids_.erase(std::remove(ids_.begin(), ids_.end(), id), ids_.end());
        ids_.push_back(id); // Clicked item remains active, also for a backwards range.
    } else if (toggle) {
        if (contains(id)) {
            ids_.erase(std::remove(ids_.begin(), ids_.end(), id), ids_.end());
            members_.erase(id);
        } else {
            ids_.push_back(id);
            members_.insert(id);
        }
        anchor_ = id;
    } else
        setOnly(id);
}
void ObjectSelection::selectAll(const engine::SceneDocument &scene) {
    clear();
    const engine::SceneGraph graph(scene);
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
        const auto &o = scene.objects[i];
        if (!graph.hidden(i) && !graph.locked(i)) {
            ids_.push_back(o.id);
            members_.insert(o.id);
        }
    }
    anchor_ = active();
}
void ObjectSelection::prune(const engine::SceneDocument &scene) {
    std::unordered_set<std::string> existing;
    for (const auto &o : scene.objects)
        existing.insert(o.id);
    ids_.erase(std::remove_if(ids_.begin(), ids_.end(),
                              [&](const auto &id) {
                                  if (existing.count(id))
                                      return false;
                                  members_.erase(id);
                                  return true;
                              }),
               ids_.end());
    if (!existing.count(anchor_))
        anchor_.clear();
}
bool selectionEditable(const engine::SceneDocument &scene, const std::vector<std::string> &ids) {
    if (ids.empty())
        return false;
    std::unordered_set<std::string> requested(ids.begin(), ids.end());
    if (requested.size() != ids.size())
        return false;
    try {
        const engine::SceneGraph graph(scene);
        for (const auto &id : graph.subtree(ids)) {
            const auto i = graph.index(id);
            if (graph.hidden(i) || graph.locked(i))
                return false;
        }
        return true;
    } catch (const std::exception &) {
        return false;
    }
}
std::optional<BoundingBox> selectionBounds(const engine::SceneDocument &scene,
                                           const std::vector<std::string> &ids, bool visibleOnly) {
    std::optional<BoundingBox> result;
    const engine::SceneGraph graph(scene);
    std::unordered_set<std::string> selected(ids.begin(), ids.end());
    for (const auto &o : scene.objects) {
        if (!selected.count(o.id) || (visibleOnly && graph.hidden(graph.index(o.id))))
            continue;
        const auto box = graph.bounds(graph.index(o.id), visibleOnly);
        if (!result)
            result = box;
        else {
            result->min = Vector3Min(result->min, box.min);
            result->max = Vector3Max(result->max, box.max);
        }
    }
    return result;
}
Matrix selectionMatrix(const engine::SceneDocument &scene, const std::vector<std::string> &ids,
                       bool localAxes) {
    if (ids.empty() || !find(scene, ids.back()))
        throw std::runtime_error("Selecao invalida.");
    const engine::SceneGraph graph(scene);
    engine::SceneObject active;
    MatrixDecompose(graph.world(ids.back()), &active.position, &active.rotation, &active.scale);
    active.rotation = QuaternionNormalize(active.rotation);
    if (ids.size() == 1)
        return engine::objectMatrix(active);
    const auto bounds = selectionBounds(scene, ids);
    if (!bounds)
        throw std::runtime_error("Selecao sem limites validos.");
    const auto center = Vector3Scale(Vector3Add(bounds->min, bounds->max), .5f);
    return MatrixMultiply(localAxes ? QuaternionToMatrix(active.rotation) : MatrixIdentity(),
                          MatrixTranslate(center.x, center.y, center.z));
}
std::vector<std::string> duplicateObjects(engine::SceneDocument &scene, const std::vector<std::string> &ids) {
    requireEditable(scene, ids);
    const engine::SceneGraph graph(scene);
    const auto affected = graph.subtree(ids), roots = graph.roots(ids);
    auto next = scene;
    std::vector<std::string> copies;
    std::unordered_map<std::string, std::string> mapping;
    for (const auto &id : affected)
        mapping[id] = engine::newSceneId();
    for (const auto &id : affected) {
        auto copy = scene.objects[graph.index(id)];
        engine::remapBehavior(copy,mapping);
        copy.id = mapping.at(id);
        if (mapping.count(copy.parent))
            copy.parent = mapping.at(copy.parent);
        copy.parentOverride = true;
        if (copy.name.size() + 6 < 512)
            copy.name += " copia";
        copy.local = true;
        copy.transformOverride = true;
        if (std::find(ids.begin(), ids.end(), id) != ids.end())
            copies.push_back(copy.id);
        next.objects.push_back(copy);
    }
    for (const auto &p : scene.prefabs)
        if (mapping.count(p.root)) {
            auto copy = p;
            copy.root = mapping.at(p.root);
            for (auto &binding : copy.bindings) {
                if (mapping.count(binding.object))
                    binding.object = mapping.at(binding.object);
                else
                    binding.object = engine::newSceneId(); // preserve the local-deletion slot
            }
            next.prefabs.push_back(std::move(copy));
        }
    const engine::SceneGraph copiesGraph(next);
    for (const auto &id : roots) {
        const auto world = graph.world(id);
        auto &copy = next.objects[copiesGraph.index(mapping.at(id))];
        copy.position =
            Vector3Transform({world.m12 + 1, world.m13, world.m14}, MatrixInvert(graph.parentWorld(id)));
    }
    next.validate();
    scene = std::move(next);
    return copies;
}
bool deleteObjects(engine::SceneDocument &scene, const std::vector<std::string> &ids) {
    requireEditable(scene, ids);
    auto next = scene;
    const auto affected = engine::SceneGraph(scene).subtree(ids);
    const std::unordered_set<std::string> selected(affected.begin(), affected.end());
    for (const auto &o : next.objects)
        if (selected.count(o.id) && !o.local)
            next.deleted.push_back(o.id);
    next.objects.erase(std::remove_if(next.objects.begin(), next.objects.end(),
                                      [&](const auto &o) { return selected.count(o.id) != 0; }),
                       next.objects.end());
    engine::prunePrefabLinks(next);
    next.validate();
    scene = std::move(next);
    return true;
}
bool setObjectFlags(engine::SceneDocument &scene, const std::vector<std::string> &ids, bool hidden,
                    bool value) {
    const std::unordered_set<std::string> selected(ids.begin(), ids.end());
    bool changed = false;
    for (auto &o : scene.objects)
        if (selected.count(o.id)) {
            auto &flag = hidden ? o.editorHidden : o.editorLocked;
            if (flag != value) {
                flag = value;
                changed = true;
            }
        }
    return changed;
}
} // namespace editor
