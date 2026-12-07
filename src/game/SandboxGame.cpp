#include "game/SandboxGame.hpp"
#include "game/ExplorerModel.hpp"
#include "game/MovementTuning.hpp"

#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <sstream>

namespace game {
namespace {

constexpr Color muted = UiTheme::muted;
constexpr Color accent = UiTheme::gold;

Rectangle menuRow(int index) {
    return {GetScreenWidth() * 0.5f - 216, GetScreenHeight() * 0.5f - 290 + 128 + index * 48.0f, 432, 42};
}
Rectangle loadRow(int index) {
    return {GetScreenWidth() * .5f - 216, GetScreenHeight() * .5f - 290 + 118 + index * 58.0f, 432, 52};
}
Rectangle loadBackRow() {
    return {GetScreenWidth() * .5f - 216, GetScreenHeight() * .5f - 290 + 477, 432, 36};
}
Rectangle deleteSaveButton(int row) {
    const auto bounds = loadRow(row);
    return {bounds.x + bounds.width - 80, bounds.y + 11, 68, 30};
}
Rectangle deleteChoice(bool confirm) {
    return {GetScreenWidth() * .5f - 216 + (confirm ? 226.0f : 0.0f), GetScreenHeight() * .5f + 56, 206, 40};
}
std::string saveDate(std::int64_t savedAt) {
    const auto stamp = static_cast<std::time_t>(savedAt);
    if (const auto* date = std::localtime(&stamp)) {
        char formatted[32]{};
        std::strftime(formatted, sizeof(formatted), "%d/%m/%Y %H:%M", date);
        return formatted;
    }
    return "Data indisponível";
}
std::string playTime(float elapsed) {
    const auto seconds = static_cast<int>(elapsed);
    const auto minutes = seconds / 60;
    if (minutes < 60) return std::to_string(minutes) + "min " + std::to_string(seconds % 60) + "s";
    return std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "min";
}

void menuMessage(const UiTheme& ui, const std::string& message, Vector2 p, Color color) {
    std::istringstream words(message);
    std::string line, word;
    int row = 0;
    while (words >> word) {
        const std::string next = line.empty() ? word : line + " " + word;
        if (ui.measure(next.c_str(), 14) > 432 && !line.empty()) {
            ui.text(line.c_str(), {p.x, p.y + row * 19.0f}, 14, color);
            if (++row == 2) return;
            line = word;
        } else line = next;
    }
    if (!line.empty()) ui.text(line.c_str(), {p.x, p.y + row * 19.0f}, 14, color);
}

} // namespace

SandboxGame::SandboxGame(bool interactive, const std::string& preview, const std::filesystem::path& savePath)
    : player_(explorationMovement()), saves_(savePath), interactive_(interactive), paused_(interactive), preview_(preview) {
    camera_.up = {0.0f, 1.0f, 0.0f};
    camera_.fovy = 70.0f;
    camera_.projection = CAMERA_PERSPECTIVE;
    level_.build();
    restart();
    if (interactive_) refreshSave();
    menu_.open(false, saveAvailable_, !saveEntries_.empty());
    // Cenas reproduziveis para verificar o desenho sem pilotar o personagem.
    if (!interactive_ && !preview_.empty()) {
        const bool jumpSequence = preview_ == "jump-cycle" || preview_ == "run-jump" || preview_ == "jump-coast" ||
            preview_ == "jump-edge" || preview_ == "jump-125" || preview_ == "slope-jump" || preview_ == "short-hop" || preview_ == "air-steer";
        if (preview_ != "menu") cameraControl_.toggleMode();
        if (preview_ == "coast" || preview_ == "shore") {
            const float z = preview_ == "coast" ? 34.0f : 28.0f;
            player_.reset({0, level_.groundHeight(0, z), z});
        }
        if (preview_ == "slope") player_.reset({-15, level_.groundHeight(-15, -12), -12});
        if (preview_ == "slope-jump") {
            player_.reset({-19,level_.groundHeight(-19,-12),-12});
            player_.update({},1.0f/120,level_.scene.solids,level_.scene.terrain.get());
            characterForward_={1,0,0};
            animator_.reset();
            animator_.update(player_.position(),characterForward_,{},player_.grounded(),false,0,level_.scene);
        }
        if (preview_ == "fall") {
            player_.reset(Vector3Add(level_.spawn(),{0,5,0}));
            animator_.reset();
            animator_.update(player_.position(),characterForward_,{},false,false,0,level_.scene);
        }
        if (preview_ == "pivot" || preview_ == "jump-edge" || preview_ == "jump-125") {
            const float z=preview_=="jump-edge"?12.7f:preview_=="jump-125"?14.05f:14.0f;
            const float x=preview_=="jump-125"?13.7f:11.5f;
            player_.reset({x, level_.groundHeight(x, z), z});
            player_.update({}, 1.0f / 120, level_.scene.solids, level_.scene.terrain.get());
            animator_.reset();
            animator_.update(player_.position(), characterForward_, {}, player_.grounded(), false, 0, level_.scene);
        }
        const int warmup = preview_ == "pivot" || jumpSequence || preview_ == "fall" || preview_ == "crouch-cycle" ? 0 :
            (preview_ == "walk" || preview_ == "run" || preview_ == "walk-side" || preview_ == "run-side" ? 30 : 240);
        for (int i = 0; i < warmup; ++i) update(1.0f / 60);
        if (preview_ == "jump") {
            player_.update({{}, false, true}, 1.0f / 120, level_.scene.solids, level_.scene.terrain.get(), &level_.water);
            for (int i = 0; i < 18; ++i) update(1.0f / 60);
        }
        if (preview_ == "character" || preview_ == "crouch" || preview_ == "crouch-cycle") { cameraControl_.rotate({PI / 0.0025f, 10}); cameraControl_.zoom(2); }
        if (preview_ == "walk-side" || preview_ == "run-side" || jumpSequence || preview_ == "fall") {
            cameraControl_.rotate({PI * .65f / .0025f, 10}); cameraControl_.zoom(2);
        }
        if (preview_ == "turn" || preview_ == "slope") cameraControl_.rotate({350, 70});
        if (preview_ == "pivot") { cameraControl_.rotate({400, 130}); cameraControl_.zoom(2); }
        updateCamera();
        if (preview_ == "menu") paused_ = true;
        if (preview_ == "saves" || preview_ == "save-delete") {
            // In-memory fixtures: graphical previews never access personal saves.
            saveEntries_ = {{"partida-000003", "Partida 3", 1794916800, 804, true, {}},
                {"partida-000002", "Partida 2", 1794913200, 123, true, {}},
                {"partida-000001", "Partida 1", 0, 0, false, "Arquivo inválido."}};
            activeSave_ = saveEntries_[0].id;
            loadMenu_.open(static_cast<int>(saveEntries_.size()));
            loadMenuOpen_ = paused_ = true;
            started_ = true;
            if (preview_ == "save-delete") openDeleteMenu();
        }
    }
}

SandboxGame::~SandboxGame() {
    if (interactive_) EnableCursor();
}

void SandboxGame::restart() {
    player_.reset(level_.spawn());
    // Um pequeno passo confirma o apoio no chao antes do primeiro pulo.
    player_.update({}, 1.0f / 120.0f, level_.scene.solids, level_.scene.terrain.get());
    for (auto& item : level_.scene.items) item.collected = false;
    inventory_.clear();
    inventoryView_.reset();
    inventoryOpen_ = false;
    cameraControl_.resetOrientation();
    characterForward_ = cameraControl_.horizontalForward();
    animator_.reset();
    animator_.update(player_.position(), characterForward_, {}, player_.grounded(), false, 0, level_.scene);
    elapsed_ = 0.0f;
    focusedItem_ = -1;
    messageTime_ = 0.0f;
    updateCamera();
}

void SandboxGame::refreshSave() {
    std::string error;
    saveEntries_ = saves_.list(level_.scene, error);
    const auto latest = std::find_if(saveEntries_.begin(), saveEntries_.end(), [](const auto& entry) { return entry.valid; });
    saveAvailable_ = latest != saveEntries_.end();
    const auto active = std::find_if(saveEntries_.begin(), saveEntries_.end(), [&](const auto& entry) {
        return entry.id == activeSave_ && entry.valid;
    });
    lastSavedAt_ = active != saveEntries_.end() ? active->savedAt : (saveAvailable_ ? latest->savedAt : 0);
    if (!saveAvailable_ && !saveEntries_.empty() && error.empty()) error = saveEntries_.front().error;
    if (!error.empty()) { menuStatus_ = error; menuError_ = true; }
    menu_.refresh(started_, saveAvailable_, !saveEntries_.empty());
}

bool SandboxGame::saveSession() {
    if (!started_) return true;
    GameSave data;
    data.player = player_.state();
    data.camera = cameraControl_.state();
    data.forward = characterForward_;
    data.elapsed = elapsed_;
    data.savedAt = static_cast<std::int64_t>(std::time(nullptr));
    for (const auto& item : level_.scene.items) if (item.collected) data.collected.push_back(item.id);
    for (std::size_t i = 0; i < inventory_.capacity(); ++i)
        if (inventory_.slot(i)) data.slots[i] = inventory_.slot(i)->id;
    menuError_ = !saves_.save(activeSave_, data, level_.scene, menuStatus_);
    if (menuError_) return false;
    menuStatus_ = SaveLibrary::name(activeSave_) + " salva neste ponto.";
    closeSaveFailed_ = false;
    refreshSave();
    return true;
}

bool SandboxGame::loadSession(const std::string& id) {
    GameSave data;
    if (!saves_.load(id, data, level_.scene, menuStatus_)) {
        menuError_ = true;
        return false;
    }
    // Switching sessions preserves the one being left. Reloading the active
    // slot intentionally restores its recorded state without overwriting it.
    if (started_ && activeSave_ != id && !saveSession()) return false;
    if (!restoreProgress(data, level_.scene, inventory_, menuStatus_)) { menuError_ = true; return false; }
    player_.restore(data.player);
    cameraControl_.restore(data.camera);
    characterForward_ = data.forward;
    elapsed_ = data.elapsed;
    focusedItem_ = -1;
    inventoryView_.reset();
    animator_.reset();
    animator_.update(player_.position(), characterForward_, {0, player_.verticalVelocity(), 0}, player_.grounded(),
        player_.waterState() == engine::WaterState::Swimming, 0, level_.scene, player_.crouchAmount());
    updateCamera();
    saveAvailable_ = true;
    activeSave_ = id;
    lastSavedAt_ = data.savedAt;
    message_ = SaveLibrary::name(id) + " carregada.";
    messageTime_ = 3;
    menuStatus_.clear();
    menuError_ = false;
    closeSaveFailed_ = false;
    loadMenuOpen_ = false;
    setPaused(false);
    return true;
}

void SandboxGame::resumeSession() {
    if (!started_) {
        if (saveAvailable_) {
            const auto latest = std::find_if(saveEntries_.begin(), saveEntries_.end(), [](const auto& entry) { return entry.valid; });
            if (latest != saveEntries_.end()) loadSession(latest->id);
        }
        return;
    }
    setPaused(false);
}

void SandboxGame::openLoadMenu() {
    deleteMenu_.close();
    menuStatus_.clear();
    menuError_ = false;
    refreshSave();
    loadMenu_.open(static_cast<int>(saveEntries_.size()));
    loadMenuOpen_ = true;
}

void SandboxGame::openDeleteMenu() {
    if (loadMenu_.backSelected()) return;
    const auto& entry = saveEntries_[loadMenu_.selected()];
    deleteMenu_.open(entry.id, entry.name, started_ && entry.id == activeSave_);
    menuStatus_.clear(); menuError_ = false;
}

void SandboxGame::activateDeleteSelection() {
    if (!deleteMenu_.isOpen()) return;
    if (!deleteMenu_.confirmSelected()) {
        deleteMenu_.close();
        menuStatus_.clear(); menuError_ = false;
        return;
    }
    const auto id = deleteMenu_.id(), name = deleteMenu_.name();
    if (!saves_.remove(id, menuStatus_)) { menuError_ = true; return; }
    // End the removed session without autosaving it. Closing the application
    // or switching slots must never resurrect a deliberately deleted game.
    if (id == activeSave_) {
        started_ = false;
        activeSave_.clear();
        closeSaveFailed_ = false;
        restart();
    }
    const int previous = loadMenu_.selected();
    deleteMenu_.close();
    refreshSave();
    loadMenu_.open(static_cast<int>(saveEntries_.size()));
    loadMenu_.select(std::min(previous, static_cast<int>(saveEntries_.size())));
    menuStatus_ = name + " excluída.";
    menuError_ = false;
}

void SandboxGame::activateLoadSelection() {
    if (loadMenu_.backSelected()) {
        loadMenuOpen_ = false;
        menuStatus_.clear(); menuError_ = false;
        return;
    }
    // Copy the ID: saving the outgoing session refreshes and reorders entries.
    const auto id = saveEntries_[loadMenu_.selected()].id;
    loadSession(id);
}

void SandboxGame::activateMenu(MenuAction action) {
    if (!menu_.enabled(action)) return;
    switch (action) {
    case MenuAction::NewGame:
        if (started_ && !saveSession()) break;
        restart();
        activeSave_.clear();
        started_ = true;
        menuStatus_.clear();
        menuError_ = false;
        closeSaveFailed_ = false;
        if (!saveSession()) break;
        setPaused(false);
        break;
    case MenuAction::Continue: resumeSession(); break;
    case MenuAction::Load: openLoadMenu(); break;
    case MenuAction::Save: saveSession(); break;
    case MenuAction::Camera:
        cameraControl_.toggleMode();
        updateCamera();
        menuStatus_.clear();
        menuError_ = false;
        break;
    case MenuAction::Quit: quitRequested_ = closeSaveFailed_ || requestClose(); break;
    case MenuAction::Count: break;
    }
}

bool SandboxGame::requestClose() {
    if (!interactive_ || !started_ || saveSession()) return true;
    closeSaveFailed_ = true;
    setPaused(true);
    menu_.select(static_cast<int>(MenuAction::Quit));
    return false;
}

void SandboxGame::setPaused(bool paused) {
    paused_ = paused;
    if (paused) inventoryOpen_ = false;
    if (paused) {
        loadMenuOpen_ = false;
        deleteMenu_.close();
        EnableCursor();
        menu_.open(started_, saveAvailable_, !saveEntries_.empty());
    } else {
        started_ = true;
        menuStatus_.clear();
        menuError_ = false;
        DisableCursor();
        GetMouseDelta();
    }
}

void SandboxGame::setInventoryOpen(bool open) {
    inventoryOpen_ = open;
    inventoryView_.reset();
    if (open) EnableCursor();
    else DisableCursor();
    GetMouseDelta();
}

void SandboxGame::updateCamera() {
    camera_ = cameraControl_.view(player_.eyePosition(), level_.scene.solids, level_.scene.terrain.get());
}

void SandboxGame::update(float deltaTime) {
    std::array<bool, 512> pressed{};
    const auto keyPressed = [&pressed](int key) { return pressed[key]; };
    if (interactive_) {
        // A fila preserva toques curtos mesmo quando pressionar e soltar
        // chegam na mesma consulta de eventos (ex.: um frame mais demorado).
        for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed())
            if (key > 0 && key < static_cast<int>(pressed.size())) pressed[key] = true;
        if (!IsWindowFocused() && !paused_) setPaused(true);
        if (inventoryOpen_) {
            if (keyPressed(KEY_TAB) || keyPressed(KEY_ESCAPE)) setInventoryOpen(false);
            else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) inventoryView_.click(GetMousePosition(), inventory_);
            return;
        }
        if (paused_ && deleteMenu_.isOpen()) {
            if (!IsWindowFocused()) return;
            if (keyPressed(KEY_ESCAPE)) {
                deleteMenu_.close(); menuStatus_.clear(); menuError_ = false; return;
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                for (bool confirm : {false, true}) if (CheckCollisionPointRec(GetMousePosition(), deleteChoice(confirm))) {
                    deleteMenu_.select(confirm); activateDeleteSelection(); return;
                }
            }
            const int direction = (keyPressed(KEY_RIGHT) || keyPressed(KEY_DOWN) ? 1 : 0) -
                (keyPressed(KEY_LEFT) || keyPressed(KEY_UP) ? 1 : 0);
            deleteMenu_.move(direction);
            if (keyPressed(KEY_ENTER) || keyPressed(KEY_KP_ENTER)) activateDeleteSelection();
            return;
        }
        if (keyPressed(KEY_ESCAPE) && IsWindowFocused()) {
            if (paused_ && loadMenuOpen_) { loadMenuOpen_ = false; menuStatus_.clear(); menuError_ = false; }
            else if (paused_) resumeSession();
            else setPaused(true);
            return;
        }
        if (paused_) {
            if (!IsWindowFocused()) return;
            const bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            const Vector2 mouse = GetMousePosition();
            if (loadMenuOpen_) {
                if (clicked) {
                    if (CheckCollisionPointRec(mouse, loadBackRow())) {
                        loadMenu_.select(static_cast<int>(saveEntries_.size())); activateLoadSelection(); return;
                    }
                    for (int row = 0; row < LoadMenu::visibleRows; ++row) {
                        const int index = loadMenu_.firstVisible() + row;
                        if (index < static_cast<int>(saveEntries_.size()) && CheckCollisionPointRec(mouse, loadRow(row))) {
                            loadMenu_.select(index);
                            if (CheckCollisionPointRec(mouse, deleteSaveButton(row))) openDeleteMenu();
                            else activateLoadSelection();
                            return;
                        }
                    }
                }
                int direction = (keyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN) ? 1 : 0) -
                    (keyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP) ? 1 : 0);
                const float wheel = GetMouseWheelMove();
                if (wheel != 0) direction = wheel > 0 ? -1 : 1;
                if (direction) { loadMenu_.move(direction); menuStatus_.clear(); menuError_ = false; }
                if (keyPressed(KEY_DELETE)) openDeleteMenu();
                else if (keyPressed(KEY_ENTER) || keyPressed(KEY_KP_ENTER)) activateLoadSelection();
                return;
            }
            // O ponteiro pode realcar uma linha, mas so o clique troca a
            // selecao. Assim movimentos do mouse nao desfazem as setas.
            if (clicked) for (int i = 0; i < GameMenu::size; ++i) {
                if (CheckCollisionPointRec(mouse, menuRow(i))) {
                    if (menu_.select(i) && clicked) { activateMenu(menu_.selected()); return; }
                    break;
                }
            }
            if (keyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP)) menu_.move(-1);
            if (keyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN)) menu_.move(1);
            if (keyPressed(KEY_ENTER) || keyPressed(KEY_KP_ENTER)) activateMenu(menu_.selected());
            return;
        }
        if (keyPressed(KEY_TAB)) {
            setInventoryOpen(true);
            return;
        }
        if (keyPressed(KEY_C)) cameraControl_.toggleMode();
        cameraControl_.rotate(GetMouseDelta());
        cameraControl_.zoom(GetMouseWheelMove());
    }

    engine::MovementInput input{};
    if (!interactive_ && preview_ == "crouch-cycle") {
        input.crouch = (elapsed_ >= .5f && elapsed_ < 1.7f) || (elapsed_ >= 2.2f && elapsed_ < 2.35f) || (elapsed_ >= 2.55f && elapsed_ < 2.75f);
    }
    if (!interactive_ && preview_=="jump-125") {
        input.jumpPressed=elapsed_<.1f && elapsed_+deltaTime>=.1f;
        input.sprint=true;
        if (!player_.grounded() || player_.position().y<1.2f) input.direction={0,0,-1};
    }
    if (!interactive_ && preview_=="slope-jump") {
        input.jumpPressed=elapsed_<.3f && elapsed_+deltaTime>=.3f;
        input.direction={1,0,0};
        input.sprint=elapsed_<.3f;
    }
    if (!interactive_ && preview_=="jump-edge") {
        input.jumpPressed=elapsed_<.3f && elapsed_+deltaTime>=.3f;
        if (!player_.grounded() || player_.position().y<.9f) input.direction={0,0,-1};
    }
    if (!interactive_ && (preview_ == "jump-cycle" || preview_ == "run-jump" || preview_ == "jump-coast" || preview_ == "short-hop" || preview_ == "air-steer")) {
        input.jumpPressed = elapsed_ < .3f && elapsed_ + deltaTime >= .3f;
        if (preview_ == "short-hop") input.jumpReleased = elapsed_ < .36f && elapsed_ + deltaTime >= .36f;
        if (preview_ == "air-steer") {
            input.sprint = true;
            if (!player_.grounded() || elapsed_ < .4f)
                input.direction = elapsed_ < .5f ? Vector3{0,0,-1} : elapsed_ < .7f ? Vector3{1,0,0} : Vector3{0,0,1};
        }
        if (preview_ == "run-jump" || (preview_ == "jump-coast" && elapsed_ < .3f)) {
            input.direction = {0, 0, -1}; input.sprint = true;
        }
    }
    if (!interactive_ && (preview_ == "crouch" || preview_ == "crouch-walk")) {
        input.crouch = true;
        if (preview_ == "crouch-walk") input.direction = {0, 0, -1};
    }
    if (!interactive_ && (preview_ == "walk" || preview_ == "run" || preview_ == "walk-side" || preview_ == "run-side")) {
        input.direction = {0, 0, -1};
        input.sprint = preview_ == "run" || preview_ == "run-side";
    }
    if (!interactive_ && (preview_ == "turn" || preview_ == "slope")) {
        input.direction = {std::sin(elapsed_ * 2.6f), 0, std::cos(elapsed_ * 2.6f)};
        input.sprint = true;
    }
    if (!interactive_ && preview_ == "pivot") {
        const float t = std::fmod(elapsed_, 2.6f);
        input.direction = t < .5f ? Vector3{0,0,-1} : t < .9f ? Vector3{-1,0,0} :
            t < 1.3f ? Vector3{0,0,-1} : t < 1.7f ? Vector3{1,0,0} :
            t < 2.1f ? Vector3{0,0,1} : Vector3{-1,0,-1};
    }
    if (interactive_) {
        const Vector3 forward = cameraControl_.horizontalForward();
        const Vector3 right = cameraControl_.horizontalRight();
        const float ahead = static_cast<float>(IsKeyDown(KEY_W)) - static_cast<float>(IsKeyDown(KEY_S));
        const float sideways = static_cast<float>(IsKeyDown(KEY_D)) - static_cast<float>(IsKeyDown(KEY_A));
        input.direction = Vector3Add(Vector3Scale(forward, ahead), Vector3Scale(right, sideways));
        input.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        input.jumpPressed = keyPressed(KEY_SPACE);
        input.jumpReleased = IsKeyReleased(KEY_SPACE);
        input.swimUp = IsKeyDown(KEY_SPACE);
        input.crouch = IsKeyDown(KEY_LEFT_CONTROL);
    }
    const Vector3 previousPosition = player_.position();
    player_.update(input, deltaTime, level_.scene.solids, level_.scene.terrain.get(), &level_.water);
    const Vector3 moved = Vector3Subtract(player_.position(), previousPosition);
    const float horizontalDistance = std::sqrt(moved.x * moved.x + moved.z * moved.z);
    if (horizontalDistance > 0.0001f) {
        const float yaw = std::atan2(characterForward_.x, characterForward_.z);
        const float target = std::atan2(moved.x, moved.z);
        const float next = yaw + std::remainder(target - yaw, 2 * PI) * (1 - std::exp(-12 * deltaTime));
        characterForward_ = {std::sin(next), 0, std::cos(next)};
    }
    Vector3 velocity = deltaTime > 0 ? Vector3Scale(moved, 1 / deltaTime) : Vector3{};
    velocity.y = player_.verticalVelocity();
    animator_.update(player_.position(), characterForward_, velocity, player_.grounded(),
        player_.waterState() == engine::WaterState::Swimming, deltaTime, level_.scene, player_.crouchAmount());
    if (player_.position().y < -10.0f) restart();
    updateCamera();

    const Ray sight{camera_.position, Vector3Normalize(Vector3Subtract(camera_.target, camera_.position))};
    focusedItem_ = level_.scene.findReachableCollectible(sight, player_.eyePosition(), 3.0f);
    if (interactive_ && keyPressed(KEY_E) && focusedItem_ >= 0) {
        if (inventory_.collect(level_.scene, focusedItem_)) {
            message_ = level_.scene.items[focusedItem_].name + " guardado no inventario";
            focusedItem_ = -1;
        } else {
            message_ = "Inventario cheio. O item continua no cenario.";
        }
        messageTime_ = 2.5f;
    }
    messageTime_ = std::max(0.0f, messageTime_ - deltaTime);
    elapsed_ += deltaTime;
}

void SandboxGame::drawCharacter(bool shadowPass) const {
    // Quando uma parede aproxima muito a camera, esconder o modelo evita ver seu interior.
    if (!shadowPass && (!cameraControl_.thirdPerson() || Vector3Distance(camera_.position, player_.eyePosition()) < 0.85f)) return;
    explorer_.draw(shadowPass ? lighting_.depthShader() : lighting_.characterShader());
}

void SandboxGame::drawWorld() const {
    explorer_.update(animator_.pose()); // One deformation; shared by both passes.
    lighting_.beginShadowPass();
    level_.drawTerrain(lighting_.depthShader());
    level_.scene.draw();
    level_.drawDecorations(lighting_.depthShader());
    drawCharacter(true); // Also casts a shadow in first person.
    lighting_.endShadowPass();

    ClearBackground({175, 202, 204, 255});
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {141, 183, 202, 255}, {218, 226, 199, 255});
    const auto sun = engine::WorldLighting::sunDirection();
    if (Vector3DotProduct(sun, Vector3Subtract(camera_.target, camera_.position)) > 0) {
        const auto screen = GetWorldToScreen(Vector3Add(camera_.position, Vector3Scale(sun, 200)), camera_);
        DrawCircleGradient(screen, GetScreenHeight() * 0.13f, {255, 241, 206, 100}, {255, 241, 206, 0});
        DrawCircleV(screen, GetScreenHeight() * 0.012f, {255, 244, 213, 240});
    }
    lighting_.prepare(lighting_.terrainShader(), camera_.position);
    lighting_.prepare(lighting_.surfaceShader(), camera_.position);
    lighting_.prepare(lighting_.characterShader(), camera_.position);
    BeginMode3D(camera_);
    level_.drawTerrain(lighting_.terrainShader());
    BeginShaderMode(lighting_.surfaceShader());
    level_.scene.draw(focusedItem_);
    level_.drawDecorations(lighting_.surfaceShader());
    drawCharacter();
    EndShaderMode();
    waterRenderer_.draw(*level_.scene.terrain, level_.water, camera_, elapsed_, player_.position(),
        player_.waterState() != engine::WaterState::Dry, lighting_);
    EndMode3D();
    lighting_.finish();
    if (camera_.position.y < level_.water.level - 0.04f)
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {21, 96, 113, 105});

    const Vector3 direction = Vector3Subtract(camera_.target, camera_.position);
    for (const auto& landmark : level_.landmarks) {
        const Vector3 labelPosition = landmark.position;
        if (Vector3DotProduct(direction, Vector3Subtract(labelPosition, camera_.position)) <= 0.0f ||
            Vector3Distance(camera_.position, labelPosition) > 16.0f) continue;
        const Vector3 toLabel = Vector3Subtract(labelPosition, camera_.position);
        const float distance = Vector3Length(toLabel);
        bool occluded = false;
        const auto groundHit = level_.scene.terrain->raycast({camera_.position, Vector3Scale(toLabel, 1.0f / distance)}, distance - 0.1f);
        if (groundHit.hit) continue;
        for (const auto& solid : level_.scene.solids) {
            const auto hit = GetRayCollisionBox({camera_.position, Vector3Scale(toLabel, 1.0f / distance)}, solid.bounds);
            if (hit.hit && hit.distance >= 0 && hit.distance < distance - 0.1f) { occluded = true; break; }
        }
        if (occluded) continue;
        const Vector2 screen = GetWorldToScreen(labelPosition, camera_);
        if (screen.y < 100 || screen.y > GetScreenHeight() - 100) continue;
        const float textWidth = ui_.measure(landmark.label.c_str(), 12);
        DrawLineEx({screen.x - 10, screen.y - 5}, {screen.x + 10, screen.y - 5}, 1, Fade(accent, 0.65f));
        ui_.text(landmark.label.c_str(), {screen.x - textWidth * 0.5f, screen.y}, 12, Fade(UiTheme::paper, 0.75f));
    }
}

void SandboxGame::drawHud() const {
    const int width = GetScreenWidth(), height = GetScreenHeight();
    DrawRectangleGradientV(0, 0, width, 140, {17, 30, 23, 130}, {17, 30, 23, 0});
    DrawRectangleGradientV(0, height - 100, width, 100, {17, 30, 23, 0}, {17, 30, 23, 100});
    DrawLineEx({32, 34}, {60, 34}, 2, accent);
    ui_.text("Vale do explorador", {32, 47}, 25, UiTheme::paper, true);
    const Vector3 forward = cameraControl_.horizontalForward();
    const float heading = std::atan2(forward.x, -forward.z);
    const char* directions[] = {"N", "L", "S", "O"};
    DrawLineEx({width * 0.5f - 103, 47}, {width * 0.5f + 103, 47}, 1, Fade(UiTheme::paper, 0.25f));
    DrawPoly({width * 0.5f, 55}, 3, 3, 180, accent);
    for (int i = 0; i < 4; ++i) {
        const float angle = std::remainder(i * PI * 0.5f - heading, 2 * PI);
        if (std::abs(angle) > 1.0f) continue;
        const float x = width * 0.5f + angle * 95;
        ui_.text(directions[i], {x - 5, 26}, 13, UiTheme::paper);
        DrawLineEx({x, 43}, {x, 48}, 1, Fade(accent, 0.7f));
    }
    if (!paused_ && !inventoryOpen_) {
        DrawCircle(width / 2, height / 2, 2, Fade(UiTheme::paper, 0.8f));
        if (focusedItem_ >= 0) {
            DrawCircleLines(width / 2, height / 2, 7, Fade(accent, 0.8f));
            ui_.centered(level_.scene.items[focusedItem_].name.c_str(), height * 0.5f + 31, 22, UiTheme::paper, true);
            ui_.centered("E   Coletar", height * 0.5f + 61, 14, accent);
        }
    }
    ui_.text("Tab   Inventário     Esc   Menu", {32, height - 43.0f}, 14, Fade(UiTheme::paper, 0.75f));
    if (messageTime_ > 0) {
        DrawLineEx({33, height - 93.0f}, {33, height - 70.0f}, 2, accent);
        ui_.text(message_.c_str(), {45, height - 90.0f}, 16);
    }
    if (player_.crouched())
        ui_.centered(interactive_ && !IsKeyDown(KEY_LEFT_CONTROL) ?
            "Teto baixo   ·   Afaste-se do obstáculo para levantar" :
            "Agachado   ·   Solte Ctrl esquerdo para levantar", height - 78.0f, 14, UiTheme::paper);
    else if (player_.waterState() == engine::WaterState::Swimming)
        ui_.centered("Nadando   ·   WASD mover   ·   Shift acelerar   ·   Espaço flutuar", height - 78.0f, 14, UiTheme::paper);
    else if (player_.waterState() == engine::WaterState::Wading)
        ui_.centered("Água rasa   ·   O movimento fica mais lento na água", height - 78.0f, 14, UiTheme::paper);
}

void SandboxGame::drawPauseMenu() const {
    if (loadMenuOpen_) { drawLoadMenu(); return; }
    const int width = GetScreenWidth(), height = GetScreenHeight();
    DrawRectangle(0, 0, width, height, {13, 25, 20, 155});
    const float left = width * 0.5f - 250, top = height * 0.5f - 290;
    ui_.panel({left, top, 500, 580});
    ui_.centered("VALE DO EXPLORADOR", top + 27, 12, accent);
    ui_.centered(started_ ? "Uma pausa no caminho" : "Sua próxima viagem", top + 53, 32, UiTheme::paper, true);
    ui_.centered("O caminho continua de onde você parou.", top + 96, 14, muted);
    const char* labels[]{"Novo jogo", "Continuar", "Carregar jogo", "Salvar jogo", "Câmera", closeSaveFailed_ ? "Sair sem salvar" : "Sair do jogo"};
    const char* descriptions[]{
        "Começa outra partida, mantendo as anteriores na lista de salvamentos.",
        started_ ? "Retoma a partida atual, sem voltar ao último save." : "Retoma a última viagem salva.",
        "Abre a lista para escolher qual partida salva retomar.",
        "Atualiza apenas o salvamento desta partida, neste ponto.",
        "Alterna a câmera. Durante a exploração, use C e o scroll do mouse.",
        closeSaveFailed_ ? "Não foi possível salvar. Ative para sair sem gravar a partida atual." :
            (started_ ? "Salva a partida atual e fecha o jogo." : "Fecha o jogo e preserva a viagem salva.")
    };
    for (int i = 0; i < GameMenu::size; ++i) {
        const auto action = static_cast<MenuAction>(i);
        const auto row = menuRow(i);
        const bool enabled = menu_.enabled(action);
        const bool selected = menu_.selectedIndex() == i;
        if (selected) {
            DrawRectangleRounded(row, 0.12f, 8, {63, 77, 61, 235});
            DrawRectangleRoundedLinesEx(row, 0.12f, 8, 1, Fade(accent, 0.6f));
            DrawRectangleRec({row.x, row.y + 10, 3, row.height - 20}, accent);
            DrawPoly({row.x + 14, row.y + row.height * 0.5f}, 3, 4, 0, accent);
        } else {
            const bool hovered = enabled && CheckCollisionPointRec(GetMousePosition(), row);
            DrawRectangleRounded(row, 0.12f, 8, hovered ? Color{44, 61, 47, 150} : Color{30, 44, 36, 110});
        }
        ui_.text(labels[i], {row.x + 29, row.y + 10}, 20, enabled ? UiTheme::paper : Fade(muted, 0.55f));
        const char* hint = !enabled ? "Indisponível" : (action == MenuAction::Camera ?
            (cameraControl_.thirdPerson() ? "Terceira pessoa" : "Primeira pessoa") : "");
        ui_.text(hint, {row.x + row.width - ui_.measure(hint, 12) - 14, row.y + 14}, 12, enabled ? accent : Fade(muted, 0.55f));
    }
    menuMessage(ui_, menuStatus_.empty() ? descriptions[menu_.selectedIndex()] : menuStatus_,
        {left + 34, top + 431}, menuError_ ? Color{230, 153, 128, 255} : muted);
    std::string saveInfo = "Nenhuma viagem salva neste computador";
    if (saveAvailable_) {
        saveInfo = (started_ && !activeSave_.empty() ? "Save desta partida: " : "Mais recente: ") + saveDate(lastSavedAt_);
    }
    ui_.centered(saveInfo.c_str(), top + 484, 12, Fade(accent, 0.9f));
    DrawLineEx({left + 34, top + 510}, {left + 466, top + 510}, 1, Fade(accent, 0.2f));
    ui_.centered("Setas: selecionar   ·   Enter: ativar   ·   Esc: voltar", top + 529, 14, UiTheme::paper);
    ui_.centered(started_ && !activeSave_.empty() ? SaveLibrary::name(activeSave_).c_str() : "Mouse também disponível", top + 553, 12, muted);
}

void SandboxGame::drawLoadMenu() const {
    const int width = GetScreenWidth(), height = GetScreenHeight();
    const float left = width * .5f - 250, top = height * .5f - 290;
    DrawRectangle(0, 0, width, height, {13, 25, 20, 155});
    ui_.panel({left, top, 500, 580});
    ui_.centered("SALVAMENTOS", top + 27, 12, accent);
    ui_.centered("Carregar partida", top + 53, 32, UiTheme::paper, true);
    ui_.centered("Escolha de onde continuar", top + 96, 14, muted);
    const int count = static_cast<int>(saveEntries_.size());
    for (int row = 0; row < LoadMenu::visibleRows && loadMenu_.firstVisible() + row < count; ++row) {
        const int index = loadMenu_.firstVisible() + row;
        const auto& entry = saveEntries_[index];
        const auto bounds = loadRow(row);
        const bool selected = loadMenu_.selected() == index;
        DrawRectangleRounded(bounds, .12f, 8, selected ? Color{63,77,61,235} : Color{30,44,36,150});
        if (selected) DrawRectangleRoundedLinesEx(bounds, .12f, 8, 1, Fade(accent,.6f));
        const auto title = entry.name + (entry.id == activeSave_ ? "  ·  Atual" : "");
        ui_.text(title.c_str(), {bounds.x + 14, bounds.y + 6}, 19, entry.valid ? UiTheme::paper : muted);
        const auto detail = entry.valid ? saveDate(entry.savedAt) + "   ·   " + playTime(entry.elapsed) : "Arquivo inválido ou incompatível";
        ui_.text(detail.c_str(), {bounds.x + 14, bounds.y + 31}, 12, entry.valid ? muted : Color{230,153,128,255});
        const auto button = deleteSaveButton(row);
        const bool hover = !deleteMenu_.isOpen() && CheckCollisionPointRec(GetMousePosition(), button);
        DrawRectangleRounded(button, .2f, 8, hover ? Color{108,58,44,255} : Color{64,49,39,230});
        ui_.text("Excluir", {button.x + 11, button.y + 8}, 14, {236,177,151,255});
    }
    if (!count) ui_.centered("Nenhuma partida salva", top + 210, 18, muted);
    std::string status = menuStatus_;
    if (status.empty()) status = loadMenu_.backSelected() ? "Volta ao menu sem carregar outra partida." :
        "Restaura posição, câmera, inventário e movimento do ponto salvo.";
    menuMessage(ui_, status, {left + 34, top + 420}, menuError_ ? Color{230,153,128,255} : muted);
    const auto back = loadBackRow();
    DrawRectangleRounded(back, .12f, 8, loadMenu_.backSelected() ? Color{63,77,61,235} : Color{30,44,36,150});
    if (loadMenu_.backSelected()) DrawRectangleRoundedLinesEx(back, .12f, 8, 1, Fade(accent,.6f));
    ui_.text("Voltar", {back.x + 14, back.y + 7}, 18);
    ui_.centered("Setas ou scroll: selecionar   ·   Enter: carregar", top + 529, 13, UiTheme::paper);
    const auto range = count ? std::to_string(loadMenu_.firstVisible() + 1) + "–" +
        std::to_string(std::min(count, loadMenu_.firstVisible() + LoadMenu::visibleRows)) + " de " + std::to_string(count) : "";
    ui_.centered(("Del: excluir   ·   Esc: voltar   ·   " + range).c_str(), top + 553, 12, muted);
    if (deleteMenu_.isOpen()) drawDeleteMenu();
}

void SandboxGame::drawDeleteMenu() const {
    const float left = GetScreenWidth() * .5f - 250, top = GetScreenHeight() * .5f - 150;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {8,17,13,205});
    ui_.panel({left, top, 500, 300});
    ui_.centered("EXCLUIR SALVAMENTO", top + 25, 12, {236,177,151,255});
    ui_.centered(deleteMenu_.name().c_str(), top + 51, 30, UiTheme::paper, true);
    ui_.centered("A exclusão é permanente e não pode ser desfeita.", top + 98, 14, muted);
    if (deleteMenu_.activeSession()) {
        ui_.centered("Esta é a partida aberta. Ela será encerrada", top + 124, 14, UiTheme::paper);
        ui_.centered("sem salvar novamente.", top + 144, 14, UiTheme::paper);
    } else ui_.centered("As outras partidas serão mantidas.", top + 134, 14, muted);
    if (menuError_) menuMessage(ui_, menuStatus_, {left + 34, top + 166}, {230,153,128,255});
    for (bool confirm : {false, true}) {
        const auto button = deleteChoice(confirm);
        const bool selected = deleteMenu_.confirmSelected() == confirm;
        DrawRectangleRounded(button, .15f, 8, selected ? (confirm ? Color{108,58,44,255} : Color{63,77,61,255}) : Color{30,44,36,255});
        if (selected) DrawRectangleRoundedLinesEx(button, .15f, 8, 1, confirm ? Color{236,177,151,255} : accent);
        const char* label = confirm ? "Excluir partida" : "Cancelar";
        ui_.text(label, {button.x + (button.width - ui_.measure(label,18)) * .5f, button.y + 10}, 18);
    }
    ui_.centered("Setas: selecionar   ·   Enter: confirmar   ·   Esc: cancelar", top + 266, 12, muted);
}

void SandboxGame::draw() const {
    drawWorld();
    drawHud();
    if (paused_) drawPauseMenu();
    if (inventoryOpen_) inventoryView_.draw(inventory_, ui_);
}

} // namespace game
