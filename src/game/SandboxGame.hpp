#pragma once

#include "engine/Application.hpp"
#include "engine/CharacterController.hpp"
#include "engine/Scene.hpp"
#include "engine/PlayerCamera.hpp"
#include "game/InventoryView.hpp"
#include "game/SandboxLevel.hpp"
#include "game/ExplorerAnimator.hpp"
#include "game/ExplorerModel.hpp"
#include "engine/WaterRenderer.hpp"
#include "engine/WorldLighting.hpp"
#include "game/GameMenu.hpp"
#include "game/SaveGame.hpp"

#include <string>
#include <vector>

namespace game {

class SandboxGame final : public engine::Game {
public:
    explicit SandboxGame(bool interactive = true, const std::string& preview = {},
        const std::filesystem::path& savePath = SaveStore::defaultPath());
    ~SandboxGame() override;
    void update(float deltaTime) override;
    void draw() const override;
    bool wantsToQuit() const override { return quitRequested_; }
    bool requestClose() override;

private:
    SandboxLevel level_;
    engine::CharacterController player_;
    Camera3D camera_{};
    engine::PlayerCamera cameraControl_;
    Inventory inventory_;
    InventoryView inventoryView_;
    UiTheme ui_;
    GameMenu menu_;
    LoadMenu loadMenu_;
    SaveDeleteMenu deleteMenu_;
    SaveLibrary saves_;
    std::vector<SaveEntry> saveEntries_;
    std::string activeSave_;
    bool loadMenuOpen_ = false;
    ExplorerAnimator animator_;
    ExplorerModel explorer_;
    engine::WaterRenderer waterRenderer_;
    engine::WorldLighting lighting_;
    Vector3 characterForward_{0, 0, -1};
    bool interactive_ = true;
    bool paused_ = true;
    bool started_ = false;
    bool inventoryOpen_ = false;
    bool quitRequested_ = false;
    bool saveAvailable_ = false;
    bool menuError_ = false;
    bool closeSaveFailed_ = false;
    std::int64_t lastSavedAt_ = 0;
    std::string menuStatus_;
    float elapsed_ = 0.0f;
    float messageTime_ = 0.0f;
    std::string message_;
    int focusedItem_ = -1;
    std::string preview_;

    void restart();
    bool saveSession();
    bool loadSession(const std::string& id);
    void openLoadMenu();
    void activateLoadSelection();
    void openDeleteMenu();
    void activateDeleteSelection();
    void resumeSession();
    void activateMenu(MenuAction action);
    void refreshSave();
    void updateCamera();
    void setPaused(bool paused);
    void setInventoryOpen(bool open);
    void drawWorld() const;
    void drawCharacter(bool shadowPass = false) const;
    void drawHud() const;
    void drawPauseMenu() const;
    void drawLoadMenu() const;
    void drawDeleteMenu() const;
};

} // namespace game
