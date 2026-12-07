#pragma once
#include "editor/EditorPersistence.hpp"
#include "engine/SceneResources.hpp"
#include <functional>
#include <set>

namespace engine {
class SceneRenderer;
}
namespace editor {
struct RepairUse {
    std::string pointer, label, expectedModelId;
    int maxSlot = -1;
};
struct RepairRow {
    std::filesystem::path document, file;
    FileRevision revision;
    engine::ResourceType type;
    std::vector<RepairUse> uses;
    bool missing = false;
    bool catalogue = false;
    bool blenderSource = false;
};
struct RepairIndex {
    std::filesystem::path project;
    std::vector<RepairRow> rows;
    std::vector<std::string> warnings;
};
RepairIndex scanRepairResources(const std::filesystem::path &manifest);

struct Replacement {
    std::filesystem::path source, destination;
    std::string hash, description;
    BoundingBox bounds{};
    int slots = 0;
};
// Model inspection uses the graphics thread. Other types use their runtime decoders.
Replacement inspectReplacement(const RepairRow &, const std::filesystem::path &source,
                               const std::filesystem::path &root, engine::SceneRenderer &);
using AcceptRepair = std::function<void(engine::SceneDocument)>;
// An open document uses its normal undo/save flow. Offline repairs atomically publish
// only the selected JSON fields, preserving older formats and unrelated fields.
void applyRepair(const RepairRow &, const std::set<std::string> &selected, const Replacement &,
                 const std::filesystem::path &root, const AcceptRepair &accept = {});
} // namespace editor
