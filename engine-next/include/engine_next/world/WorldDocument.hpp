#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace nova::world {

using EntityId = std::uint64_t;

struct Vec3 {
    double x{};
    double y{};
    double z{};
};

struct Quaternion {
    double w{1.0};
    double x{};
    double y{};
    double z{};
};

struct Transform {
    Vec3 position{};
    Quaternion rotation{};
    Vec3 scale{1.0, 1.0, 1.0};
};

struct Entity {
    EntityId id{};
    std::string name;
    Transform transform{};
    bool enabled{true};
    std::string materialId;
    std::string proceduralGraphId;
};

struct LoadResult;

class WorldDocument {
public:
    static constexpr std::uint32_t currentVersion = 4;

    explicit WorldDocument(std::string name = "World");
    const std::string& name() const noexcept { return name_; }
    std::uint64_t nextEntityId() const noexcept { return nextEntityId_; }
    const std::vector<Entity>& entities() const noexcept { return entities_; }

    std::optional<EntityId> createEntity(std::string name = "Entity");
    bool removeEntity(EntityId id);
    Entity* findEntity(EntityId id) noexcept;
    const Entity* findEntity(EntityId id) const noexcept;

    std::string serialize() const;
    static LoadResult deserialize(const std::string& text);
    bool save(const std::filesystem::path& path, std::string& error) const;
    static LoadResult load(const std::filesystem::path& path);

private:
    std::string name_;
    std::uint64_t nextEntityId_{1};
    std::vector<Entity> entities_;

    friend struct LoadResult;
};

struct LoadResult {
    std::optional<WorldDocument> world;
    std::string error;
    explicit operator bool() const noexcept { return world.has_value(); }
};

} // namespace nova::world
