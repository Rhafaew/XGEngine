#pragma once

#include "engine/Scene.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace game {

struct InventoryItem {
    std::string name;
    Color color;
    engine::ItemKind kind = engine::ItemKind::Module;
    std::string id{};
    std::string origin{}; // logical scene, not an absolute installation path
    std::string definition{};
};

class Inventory {
public:
    explicit Inventory(std::size_t capacity = 16) : slots_(capacity) {}
    std::size_t capacity() const { return slots_.size(); }
    std::size_t usedSlots() const;
    const std::optional<InventoryItem>& slot(std::size_t index) const { return slots_.at(index); }
    bool hasDefinition(const std::string& definition) const;
    bool add(const InventoryItem& item);
    bool move(std::size_t from, std::size_t to);
    bool collect(engine::Scene& scene, int itemIndex);
    void clear();
    bool restoreSlots(const std::vector<std::optional<InventoryItem>>& slots);

private:
    // A capacidade pertence ao inventario; uma futura bolsa pode fornecer outro valor.
    // Por enquanto, cada unidade ocupa um slot e nao ha empilhamento.
    std::vector<std::optional<InventoryItem>> slots_;
};

} // namespace game
