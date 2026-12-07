#pragma once
#include "engine/CharacterController.hpp"
#include "engine/PlayerCamera.hpp"
#include "game/Inventory.hpp"
#include <cstdint>
#include <filesystem>
#include <utility>

namespace game {
struct GameSave {
    static constexpr int version = 4;
    engine::CharacterState player;
    engine::PlayerCameraState camera;
    Vector3 forward{0, 0, -1};
    float elapsed = 0;
    std::int64_t savedAt = 0;
    std::vector<std::string> collected;
    std::vector<std::string> slots = std::vector<std::string>(16);
};

bool validateSave(const GameSave& data, const engine::Scene& scene, std::string& error);
bool restoreProgress(const GameSave& data, engine::Scene& scene, Inventory& inventory, std::string& error);

class SaveStore {
public:
    explicit SaveStore(std::filesystem::path path = defaultPath()) : path_(std::move(path)) {}
    static std::filesystem::path defaultPath();
    bool exists() const;
    bool load(GameSave& result, const engine::Scene& scene, std::string& error) const;
    bool save(const GameSave& data, const engine::Scene& scene, std::string& error) const;
    const std::filesystem::path& path() const { return path_; }
private:
    std::filesystem::path path_;
};

struct SaveEntry {
    std::string id, name;
    std::int64_t savedAt = 0;
    float elapsed = 0;
    bool valid = false;
    std::string error;
};

// One persistent slot per game session. The previous single-file save stays
// available as a separate entry; starting another session never replaces it.
class SaveLibrary {
public:
    explicit SaveLibrary(std::filesystem::path legacyPath = SaveStore::defaultPath());
    std::vector<SaveEntry> list(const engine::Scene& scene, std::string& error) const;
    bool load(const std::string& id, GameSave& result, const engine::Scene& scene, std::string& error) const;
    // An empty ID allocates a new slot, and is assigned only after success.
    bool save(std::string& id, const GameSave& data, const engine::Scene& scene, std::string& error) const;
    // Removes only this slot, including corrupt or legacy saves.
    bool remove(const std::string& id, std::string& error) const;
    static std::string name(const std::string& id);
    const std::filesystem::path& directory() const { return directory_; }
private:
    std::filesystem::path legacyPath_, directory_;
    std::filesystem::path pathFor(const std::string& id) const;
};
} // namespace game
