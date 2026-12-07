#pragma once
#include <string>

namespace game {
enum class MenuAction { NewGame, Continue, Load, Save, Camera, Quit, Count };

// Navegacao independente da janela: teclado e mouse compartilham o seletor.
class GameMenu {
public:
    static constexpr int size = static_cast<int>(MenuAction::Count);
    void refresh(bool started, bool saved, bool hasEntries = false);
    void open(bool started, bool saved, bool hasEntries = false);
    void move(int direction);
    bool select(int index);
    bool enabled(MenuAction action) const;
    int selectedIndex() const { return selected_; }
    MenuAction selected() const { return static_cast<MenuAction>(selected_); }
private:
    bool started_ = false, saved_ = false, hasEntries_ = false;
    int selected_ = 0;
};

class LoadMenu {
public:
    static constexpr int visibleRows = 5;
    void open(int count);
    void move(int direction);
    bool select(int index);
    int selected() const { return selected_; }
    int firstVisible() const { return first_; }
    bool backSelected() const { return selected_ == count_; }
private:
    int count_ = 0, selected_ = 0, first_ = 0;
};

// Capture the target when opening; list navigation cannot change which save
// is being confirmed. Cancel is always the default, including after reopening.
class SaveDeleteMenu {
public:
    void open(const std::string& id, const std::string& name, bool activeSession) {
        id_ = id; name_ = name; activeSession_ = activeSession; confirmed_ = false;
    }
    void close() { id_.clear(); name_.clear(); confirmed_ = false; activeSession_ = false; }
    bool isOpen() const { return !id_.empty(); }
    void select(bool confirm) { if (isOpen()) confirmed_ = confirm; }
    void move(int direction) { if (isOpen() && direction) confirmed_ = !confirmed_; }
    bool confirmSelected() const { return confirmed_; }
    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    bool activeSession() const { return activeSession_; }
private:
    std::string id_, name_;
    bool confirmed_ = false, activeSession_ = false;
};
} // namespace game
