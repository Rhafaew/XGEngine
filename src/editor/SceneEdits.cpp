#include "editor/SceneEdits.hpp"
#include <cstring>

namespace editor {
SceneEdits::Snapshot SceneEdits::snapshot(engine::SceneDocument scene, std::shared_ptr<const engine::SceneTerrain> previous) {
    if (!scene.terrain) return {std::move(scene), {}};
    const auto &t = *scene.terrain;
    // Compare all grid and paint data. A hash match alone cannot guarantee an exact undo.
    if (!previous || previous->cells != t.cells || previous->spacing != t.spacing ||
        previous->origin.x != t.origin.x || previous->origin.y != t.origin.y || previous->origin.z != t.origin.z ||
        previous->heights != t.heights || previous->colors.size() != t.colors.size() ||
        std::memcmp(previous->colors.data(),t.colors.data(),t.colors.size()*sizeof(Vector3)) != 0)
        previous = std::make_shared<const engine::SceneTerrain>(std::move(*scene.terrain));
    scene.terrain.reset();
    return {std::move(scene),std::move(previous)};
}
void SceneEdits::finishRecord() {
    if (undo_.size() > 64)
        undo_.pop_front();
    redo_.clear();
}
void SceneEdits::record(const engine::SceneDocument &before) {
    undo_.push_back(snapshot(before, undo_.empty() ? nullptr : undo_.back().terrain));
    finishRecord();
}
void SceneEdits::clear() {
    undo_.clear();
    redo_.clear();
}
bool SceneEdits::apply(ObjectAction action, engine::SceneDocument &scene, ObjectSelection &selection) {
    selection.prune(scene);
    auto ids = selection.ids();
    if (action == ObjectAction::ShowAll || action == ObjectAction::UnlockAll) {
        ids.clear();
        for (const auto &object : scene.objects)
            ids.push_back(object.id);
    }
    if (ids.empty())
        return false;

    auto candidate = scene;
    auto nextSelection = selection;
    switch (action) {
    case ObjectAction::Duplicate:
        nextSelection.set(duplicateObjects(candidate, ids));
        break;
    case ObjectAction::Delete:
        if (!deleteObjects(candidate, ids))
            return false;
        nextSelection.clear();
        break;
    case ObjectAction::Hide:
    case ObjectAction::Show:
    case ObjectAction::ShowAll:
        if (!setObjectFlags(candidate, ids, true, action == ObjectAction::Hide))
            return false;
        break;
    case ObjectAction::Lock:
    case ObjectAction::Unlock:
    case ObjectAction::UnlockAll:
        if (!setObjectFlags(candidate, ids, false, action == ObjectAction::Lock))
            return false;
        break;
    }
    // Reserve the history entry before replacing authorship.
    undo_.push_back(snapshot(scene, undo_.empty() ? nullptr : undo_.back().terrain));
    finishRecord();
    scene = std::move(candidate);
    selection = std::move(nextSelection);
    return true;
}
} // namespace editor
