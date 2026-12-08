#include "engine_next/world/WorldDocument.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <random>
#include <set>
#include <system_error>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace nova::world {
namespace {
using Json = nlohmann::json;
constexpr std::uintmax_t maxDocumentBytes = 64u * 1024u * 1024u;

LoadResult failure(std::string message) { return {std::nullopt, std::move(message)}; }
bool finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool finite(const Quaternion& q) { return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z); }
bool normalized(const Quaternion& q) {
    if (!finite(q)) return false;
    const double lengthSquared = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
    return std::isfinite(lengthSquared) && std::abs(lengthSquared - 1.0) <= 1.0e-4;
}
bool validName(const std::string& name) { return !name.empty(); }

bool exactKeys(const Json& object, std::initializer_list<const char*> expected) {
    if (!object.is_object() || object.size() != expected.size()) return false;
    for (const auto* key : expected) if (!object.contains(key)) return false;
    return true;
}

bool readVec3(const Json& value, Vec3& output) {
    if (!value.is_array() || value.size() != 3) return false;
    for (const auto& n : value) if (!n.is_number()) return false;
    output = {value[0].get<double>(), value[1].get<double>(), value[2].get<double>()};
    return finite(output);
}

std::filesystem::path temporarySibling(const std::filesystem::path& path) {
    static thread_local std::mt19937_64 rng(std::random_device{}());
    return path.parent_path() / (path.filename().string() + ".tmp-" + std::to_string(rng()));
}

bool replaceFile(const std::filesystem::path& source, const std::filesystem::path& destination,
                 std::string& error) {
#ifdef _WIN32
    if (MoveFileExW(source.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    error = "Não foi possível substituir o documento: " + std::system_category().message(GetLastError());
    return false;
#else
    std::error_code ec;
    std::filesystem::rename(source, destination, ec);
    if (!ec) return true;
    error = "Não foi possível substituir o documento: " + ec.message();
    return false;
#endif
}
}

WorldDocument::WorldDocument(std::string name) : name_(std::move(name)) {}

std::optional<EntityId> WorldDocument::createEntity(std::string name) {
    if (!validName(name) || nextEntityId_ == 0 || nextEntityId_ == std::numeric_limits<EntityId>::max())
        return std::nullopt;
    const EntityId id = nextEntityId_++;
    entities_.push_back(Entity{id, std::move(name), {}, true});
    return id;
}

bool WorldDocument::removeEntity(EntityId id) {
    const auto oldSize = entities_.size();
    std::erase_if(entities_, [id](const Entity& entity) { return entity.id == id; });
    return entities_.size() != oldSize;
}

Entity* WorldDocument::findEntity(EntityId id) noexcept {
    const auto it = std::find_if(entities_.begin(), entities_.end(), [id](const Entity& e) { return e.id == id; });
    return it == entities_.end() ? nullptr : &*it;
}

const Entity* WorldDocument::findEntity(EntityId id) const noexcept {
    const auto it = std::find_if(entities_.begin(), entities_.end(), [id](const Entity& e) { return e.id == id; });
    return it == entities_.end() ? nullptr : &*it;
}

std::string WorldDocument::serialize() const {
    Json entities = Json::array();
    for (const auto& entity : entities_) {
        entities.push_back({
            {"id", entity.id}, {"name", entity.name}, {"enabled", entity.enabled}, {"material_id", entity.materialId},
            {"procedural_graph_id", entity.proceduralGraphId},
            {"transform", {
                {"position", {entity.transform.position.x, entity.transform.position.y, entity.transform.position.z}},
                {"rotation_quaternion", {entity.transform.rotation.w, entity.transform.rotation.x, entity.transform.rotation.y, entity.transform.rotation.z}},
                {"scale", {entity.transform.scale.x, entity.transform.scale.y, entity.transform.scale.z}}
            }}
        });
    }
    return Json{{"format", "NovaWorld"}, {"version", currentVersion}, {"name", name_},
                {"next_entity_id", nextEntityId_}, {"entities", std::move(entities)}}.dump(2) + "\n";
}

LoadResult WorldDocument::deserialize(const std::string& text) {
    bool duplicateKey = false;
    std::vector<std::set<std::string>> objectKeys;
    Json document;
    try {
        document = Json::parse(text, [&duplicateKey, &objectKeys](int, Json::parse_event_t event, Json& parsed) {
            if (event == Json::parse_event_t::object_start) objectKeys.emplace_back();
            else if (event == Json::parse_event_t::key) {
                if (objectKeys.empty() || !objectKeys.back().insert(parsed.get<std::string>()).second)
                    duplicateKey = true;
            } else if (event == Json::parse_event_t::object_end && !objectKeys.empty()) objectKeys.pop_back();
            return true;
        });
    } catch (const std::exception& e) {
        return failure(std::string("JSON inválido: ") + e.what());
    }
    if (duplicateKey) return failure("Documento contém chaves JSON duplicadas.");
    if (!exactKeys(document, {"format", "version", "name", "next_entity_id", "entities"}) ||
        !document["format"].is_string() || document["format"] != "NovaWorld" ||
        !document["version"].is_number_unsigned() ||
        (document["version"] != 2 && document["version"] != 3 && document["version"] != currentVersion) ||
        !document["name"].is_string() || !document["next_entity_id"].is_number_unsigned() ||
        !document["entities"].is_array())
        return failure("Formato, versão ou campos do documento não são compatíveis.");

    WorldDocument world(document["name"].get<std::string>());
    if (!validName(world.name_)) return failure("Nome do mundo vazio.");
    world.nextEntityId_ = document["next_entity_id"].get<std::uint64_t>();
    if (world.nextEntityId_ == 0) return failure("Próximo ID de entidade inválido.");

    std::set<EntityId> ids;
    EntityId maxId = 0;
    const auto documentVersion = document["version"].get<std::uint32_t>();
    for (const auto& source : document["entities"]) {
        const bool entityKeysValid = documentVersion == 2
            ? exactKeys(source, {"id", "name", "enabled", "transform"})
            : documentVersion == 3
                ? exactKeys(source, {"id", "name", "enabled", "material_id", "transform"})
                : exactKeys(source, {"id", "name", "enabled", "material_id", "procedural_graph_id", "transform"});
        if (!entityKeysValid ||
            !source["id"].is_number_unsigned() || !source["name"].is_string() ||
            !source["enabled"].is_boolean() || !exactKeys(source["transform"], {"position", "rotation_quaternion", "scale"}))
            return failure("Entidade contém campos ausentes ou inválidos.");
        Entity entity;
        entity.id = source["id"].get<EntityId>();
        entity.name = source["name"].get<std::string>();
        entity.enabled = source["enabled"].get<bool>();
        if (documentVersion >= 3) {
            if (!source["material_id"].is_string()) return failure("Referência de material inválida.");
            entity.materialId = source["material_id"].get<std::string>();
        }
        if (documentVersion >= 4) {
            if (!source["procedural_graph_id"].is_string()) return failure("Referência de graph procedural inválida.");
            entity.proceduralGraphId = source["procedural_graph_id"].get<std::string>();
        }
        if (entity.id == 0 || !ids.insert(entity.id).second || !validName(entity.name) ||
            !readVec3(source["transform"]["position"], entity.transform.position) ||
            !source["transform"]["rotation_quaternion"].is_array() || source["transform"]["rotation_quaternion"].size() != 4 ||
            !std::all_of(source["transform"]["rotation_quaternion"].begin(), source["transform"]["rotation_quaternion"].end(),
                         [](const Json& n) { return n.is_number(); }) ||
            !readVec3(source["transform"]["scale"], entity.transform.scale))
            return failure("ID duplicado ou transformação/nome de entidade inválidos.");
        const auto& rotation = source["transform"]["rotation_quaternion"];
        entity.transform.rotation = {rotation[0].get<double>(), rotation[1].get<double>(),
                                     rotation[2].get<double>(), rotation[3].get<double>()};
        if (!normalized(entity.transform.rotation)) return failure("Orientação quaternion inválida ou não normalizada.");
        maxId = std::max(maxId, entity.id);
        world.entities_.push_back(std::move(entity));
    }
    if (world.nextEntityId_ <= maxId || world.nextEntityId_ == std::numeric_limits<EntityId>::max())
        return failure("Próximo ID não é maior que todos os IDs salvos.");
    return {std::move(world), {}};
}

bool WorldDocument::save(const std::filesystem::path& path, std::string& error) const {
    if (path.empty() || !validName(name_) || nextEntityId_ == 0) { error = "Documento de mundo inválido."; return false; }
    std::set<EntityId> ids;
    EntityId maxId = 0;
    for (const auto& entity : entities_) {
        if (entity.id == 0 || !validName(entity.name) || !finite(entity.transform.position) ||
            !normalized(entity.transform.rotation) || !finite(entity.transform.scale) || !ids.insert(entity.id).second) {
            error = "Entidade contém nome, ID ou transformação inválidos."; return false;
        }
        maxId = std::max(maxId, entity.id);
    }
    if (nextEntityId_ <= maxId || nextEntityId_ == std::numeric_limits<EntityId>::max()) {
        error = "Próximo ID precisa ser maior que os IDs existentes."; return false;
    }
    std::error_code ec;
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) { error = "Não foi possível criar a pasta do mundo: " + ec.message(); return false; }
    const auto temporary = temporarySibling(path);
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) { error = "Não foi possível criar o documento temporário."; return false; }
        const auto contents = serialize();
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        out.flush();
        if (!out) { out.close(); std::filesystem::remove(temporary, ec); error = "Falha ao gravar o documento temporário."; return false; }
    }
    if (replaceFile(temporary, path, error)) return true;
    std::filesystem::remove(temporary, ec);
    return false;
}

LoadResult WorldDocument::load(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return failure("Não foi possível acessar o documento: " + ec.message());
    if (size > maxDocumentBytes) return failure("Documento ultrapassa o limite de 64 MiB.");
    std::ifstream input(path, std::ios::binary);
    if (!input) return failure("Não foi possível abrir o documento.");
    const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    return deserialize(text);
}

} // namespace nova::world
