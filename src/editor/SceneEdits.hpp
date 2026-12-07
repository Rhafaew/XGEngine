#pragma once
#include "editor/ObjectSelection.hpp"
#include <deque>
#include <memory>

namespace editor {
enum class ObjectAction { Duplicate, Delete, Hide, Show, Lock, Unlock, ShowAll, UnlockAll };

// Only committed document edits enter history. Selection itself is transient.
class SceneEdits {
  public:
    void record(const engine::SceneDocument &before);
    void clear();
    std::size_t undoCount() const { return undo_.size(); }
    std::size_t redoCount() const { return redo_.size(); }
    bool apply(ObjectAction action, engine::SceneDocument &scene, ObjectSelection &selection);

    template <class Prepare>
    bool restore(bool redo, engine::SceneDocument &scene, ObjectSelection &selection, Prepare prepare) {
        auto &from = redo ? redo_ : undo_;
        auto &to = redo ? undo_ : redo_;
        if (from.empty())
            return false;
        // A renderer may reject a snapshot (e.g. a missing resource). Keep both
        // stacks and the active scene intact if preparation fails.
        auto nextSelection = selection;
        auto next = from.back().document;
        if (from.back().terrain) next.terrain = *from.back().terrain;
        nextSelection.prune(next);
        to.push_back(snapshot(scene, from.back().terrain));
        try {
            prepare(next);
        } catch (...) {
            to.pop_back();
            throw;
        }
        scene = std::move(next);
        from.pop_back();
        selection = std::move(nextSelection);
        return true;
    }

  private:
    void finishRecord();
    struct Snapshot {
        engine::SceneDocument document;
        std::shared_ptr<const engine::SceneTerrain> terrain;
    };
    static Snapshot snapshot(engine::SceneDocument scene, std::shared_ptr<const engine::SceneTerrain> previous);
    std::deque<Snapshot> undo_, redo_;
};
} // namespace editor
