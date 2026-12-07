#pragma once

#include "game/Inventory.hpp"
#include "game/UiTheme.hpp"
#include "engine/GameInterface.hpp"

namespace game {

class InventoryView {
public:
  void reset() {
    selectedSlot_ = -1;
    movingSlot_ = -1;
    keyboard_ = false;
  }
  void click(Vector2 mouse, Inventory &inventory, Vector2 size = {}, const engine::GameInterface *style = nullptr);
  void clickSlot(int slot, Inventory &inventory);
  void key(int dx, int dy, bool enter, Inventory &inventory);
  int selectedSlot() const { return selectedSlot_; }
  int movingSlot() const { return movingSlot_; }
  void draw(const Inventory &inventory, const UiTheme &ui, Vector2 size = {},
            Vector2 mouse = {-100000, -100000}, const engine::GameInterface *style = nullptr) const;

private:
  int selectedSlot_ = -1;
  int movingSlot_ = -1;
  bool keyboard_ = false;
};

} // namespace game
