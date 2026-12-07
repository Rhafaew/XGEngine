#include "game/GameMenu.hpp"
#include <algorithm>

namespace game {
bool GameMenu::enabled(MenuAction action) const {
    switch (action) {
    case MenuAction::Continue: return started_ || saved_;
    case MenuAction::Load: return hasEntries_;
    case MenuAction::Save: return started_;
    case MenuAction::Count: return false;
    default: return true;
    }
}
void GameMenu::refresh(bool started, bool saved, bool hasEntries) {
    started_ = started;
    saved_ = saved;
    hasEntries_ = saved || hasEntries;
    if (!enabled(selected())) selected_ = 0;
}
void GameMenu::open(bool started, bool saved, bool hasEntries) {
    refresh(started, saved, hasEntries);
    selected_ = enabled(MenuAction::Continue) ? static_cast<int>(MenuAction::Continue) : 0;
}
bool GameMenu::select(int index) {
    if (index < 0 || index >= size || !enabled(static_cast<MenuAction>(index))) return false;
    selected_ = index;
    return true;
}
void GameMenu::move(int direction) {
    if (direction == 0) return;
    for (int i = 0; i < size; ++i) {
        selected_ = (selected_ + (direction > 0 ? 1 : -1) + size) % size;
        if (enabled(selected())) return;
    }
}
void LoadMenu::open(int count) {
    count_ = std::max(0, count);
    selected_ = first_ = 0;
}
bool LoadMenu::select(int index) {
    if (index < 0 || index > count_) return false;
    selected_ = index;
    if (!backSelected()) {
        if (selected_ < first_) first_ = selected_;
        if (selected_ >= first_ + visibleRows) first_ = selected_ - visibleRows + 1;
    }
    return true;
}
void LoadMenu::move(int direction) {
    if (direction != 0) select((selected_ + (direction > 0 ? 1 : -1) + count_ + 1) % (count_ + 1));
}
} // namespace game
