#include "game/Inventory.hpp"

#include <algorithm>
#include <utility>

namespace game {

std::size_t Inventory::usedSlots() const {
    return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(),
        [](const auto& slot) { return slot.has_value(); }));
}

bool Inventory::hasDefinition(const std::string& definition) const {
    return !definition.empty() && std::any_of(slots_.begin(), slots_.end(), [&](const auto& slot) {
        return slot && slot->definition == definition;
    });
}
bool Inventory::add(const InventoryItem& item) {
    const auto empty = std::find_if(slots_.begin(), slots_.end(), [](const auto& slot) { return !slot; });
    if (empty == slots_.end()) return false;
    *empty = item;
    return true;
}

bool Inventory::move(std::size_t from, std::size_t to) {
    if (from >= capacity() || to >= capacity() || !slots_[from]) return false;
    std::swap(slots_[from], slots_[to]);
    return true;
}

bool Inventory::collect(engine::Scene& scene, int itemIndex) {
    if (itemIndex < 0 || itemIndex >= static_cast<int>(scene.items.size()) || scene.items[itemIndex].collected) return false;
    const auto& item = scene.items[itemIndex];
    if (!add({item.name, item.color, item.kind, item.id})) return false;
    // So remove do mundo depois de garantir espaco. Inventario cheio nao perde itens.
    return scene.collect(itemIndex);
}

void Inventory::clear() {
    for (auto& slot : slots_) slot.reset();
}

bool Inventory::restoreSlots(const std::vector<std::optional<InventoryItem>>& slots) {
    if (slots.size() != capacity()) return false;
    slots_ = slots;
    return true;
}

} // namespace game
