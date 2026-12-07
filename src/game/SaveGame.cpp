#include "game/SaveGame.hpp"
#include "raymath.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_set>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif

namespace game {
namespace {
bool fail(std::string& error, const char* message) { error = message; return false; }
bool token(std::istream& input, const char* expected) {
    std::string value;
    return static_cast<bool>(input >> value) && value == expected;
}
const engine::Collectible* findItem(const engine::Scene& scene, const std::string& id) {
    const auto found = std::find_if(scene.items.begin(), scene.items.end(), [&](const auto& item) { return item.id == id; });
    return found == scene.items.end() ? nullptr : &*found;
}
bool slotNumber(const std::string& id, std::uint64_t& value) {
    constexpr std::size_t prefixLength = 8; // partida-
    if (id.rfind("partida-", 0) != 0 || id.size() < prefixLength + 6 || id.size() > prefixLength + 20) return false;
    const auto parsed = std::from_chars(id.data() + prefixLength, id.data() + id.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == id.data() + id.size() && value > 0;
}
}

bool validateSave(const GameSave& data, const engine::Scene& scene, std::string& error) {
    error.clear();
    engine::CharacterController player;
    engine::PlayerCamera camera;
    if (!player.restore(data.player) || !camera.restore(data.camera) ||
        !std::isfinite(data.elapsed) || data.elapsed < 0 || data.elapsed > 1.0e9f ||
        !std::isfinite(data.forward.x) || !std::isfinite(data.forward.y) || !std::isfinite(data.forward.z) ||
        std::abs(Vector3Length(data.forward) - 1) > 0.01f || std::abs(data.forward.y) > 0.001f ||
        data.savedAt < 0 || data.savedAt > 1000000000000LL ||
        std::abs(data.player.position.x) > 100000 || std::abs(data.player.position.z) > 100000 ||
        data.player.position.y < -8 || data.player.position.y > 1000 || std::abs(data.player.verticalVelocity) > 100 ||
        Vector3Length(data.player.horizontalVelocity) > 100 ||
        (data.player.grounded && (std::abs(data.player.verticalVelocity) > 0.001f || data.player.jumpCut)))
        return fail(error, "O save contém uma posição ou câmera inválida.");
    if (scene.terrain && data.player.position.y < scene.terrain->heightAt(data.player.position.x, data.player.position.z) - 0.02f)
        return fail(error, "A posição salva fica abaixo do terreno.");
    const auto body = player.bounds();
    for (const auto& solid : scene.solids) {
        const auto& b = solid.bounds;
        if (body.max.x > b.min.x + 0.001f && body.min.x < b.max.x - 0.001f &&
            body.max.y > b.min.y + 0.001f && body.min.y < b.max.y - 0.001f &&
            body.max.z > b.min.z + 0.001f && body.min.z < b.max.z - 0.001f)
            return fail(error, "A posição salva está dentro de um obstáculo.");
    }
    if (data.slots.size() != 16 || data.collected.size() > scene.items.size())
        return fail(error, "O inventário salvo não é compatível com esta versão.");
    std::unordered_set<std::string> worldIds, collectedIds, slotIds;
    for (const auto& item : scene.items)
        if (item.id.empty() || !worldIds.insert(item.id).second) return fail(error, "O cenário possui identificadores de itens inválidos.");
    for (const auto& id : data.collected)
        if (!worldIds.count(id) || !collectedIds.insert(id).second) return fail(error, "O save contém itens desconhecidos ou repetidos.");
    for (const auto& id : data.slots) if (!id.empty())
        if (!collectedIds.count(id) || !slotIds.insert(id).second) return fail(error, "Os slots do save não correspondem aos itens coletados.");
    if (slotIds != collectedIds) return fail(error, "O save está incompleto: faltam itens no inventário.");
    return true;
}

bool restoreProgress(const GameSave& data, engine::Scene& scene, Inventory& inventory, std::string& error) {
    if (!validateSave(data, scene, error)) return false;
    std::vector<std::optional<InventoryItem>> slots(data.slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i) if (!data.slots[i].empty()) {
        const auto& item = *findItem(scene, data.slots[i]);
        slots[i] = InventoryItem{item.name, item.color, item.kind, item.id};
    }
    if (!inventory.restoreSlots(slots)) return fail(error, "A capacidade do inventário não corresponde ao save.");
    // A validacao inteira precede qualquer mudanca; erro nao altera a partida.
    for (auto& item : scene.items) item.collected = std::find(data.collected.begin(), data.collected.end(), item.id) != data.collected.end();
    return true;
}

std::filesystem::path SaveStore::defaultPath() {
#ifdef _WIN32
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (length) {
        std::wstring value(length, L'\0');
        const DWORD read = GetEnvironmentVariableW(L"LOCALAPPDATA", value.data(), length);
        if (read && read < length) { value.resize(read); return std::filesystem::path(value) / L"ValeDoExplorador" / L"savegame.v1"; }
    }
#else
    if (const char* home = std::getenv("HOME")) return std::filesystem::path(home) / ".local/share/ValeDoExplorador/savegame.v1";
#endif
    return std::filesystem::current_path() / "saves/savegame.v1";
}

bool SaveStore::exists() const {
    std::error_code error;
    return std::filesystem::is_regular_file(path_, error);
}

bool SaveStore::load(GameSave& result, const engine::Scene& scene, std::string& error) const {
    error.clear();
    std::error_code fileError;
    const auto size = std::filesystem::file_size(path_, fileError);
    if (fileError) return fail(error, "Não foi possível abrir o jogo salvo.");
    if (size > 65536) return fail(error, "O arquivo de save está inválido.");
    std::ifstream input(path_, std::ios::binary);
    input.imbue(std::locale::classic());
    GameSave data;
    int version = 0, waterState = 0;
    if (!token(input, "VALE_EXPLORADOR_SAVE") || !(input >> version) || version < 1 || version > GameSave::version ||
        !token(input, "vale-island-1")) return fail(error, "O save é inválido ou pertence a outra versão.");
    auto& p = data.player;
    auto& c = data.camera;
    if (!token(input, "saved_at") || !(input >> data.savedAt) ||
        !token(input, "player") || !(input >> p.position.x >> p.position.y >> p.position.z >> p.verticalVelocity >> p.grounded >> waterState))
        return fail(error, "O save está incompleto ou corrompido.");
    if (version >= 2 && !(input >> p.crouched)) return fail(error, "A postura salva está inválida.");
    if (version >= 3 && !(input >> p.horizontalVelocity.x >> p.horizontalVelocity.z))
        return fail(error, "A velocidade horizontal salva está inválida.");
    if (version >= 4 && !(input >> p.airSpeedLimit >> p.jumpCut))
        return fail(error, "O controle do salto salvo está inválido.");
    if (!token(input, "camera") || !(input >> c.yaw >> c.pitch >> c.distance >> c.thirdPerson) ||
        !token(input, "facing") || !(input >> data.forward.x >> data.forward.y >> data.forward.z) ||
        !token(input, "elapsed") || !(input >> data.elapsed)) return fail(error, "O save está incompleto ou corrompido.");
    if (waterState < 0 || waterState > 2) return fail(error, "O estado de movimento salvo é inválido.");
    p.waterState = static_cast<engine::WaterState>(waterState);
    std::size_t count = 0;
    if (!token(input, "collected") || !(input >> count) || count > scene.items.size()) return fail(error, "A lista de itens do save é inválida.");
    for (std::size_t i = 0; i < count; ++i) {
        std::string id;
        if (!(input >> std::quoted(id))) return fail(error, "A lista de itens do save está incompleta.");
        data.collected.push_back(id);
    }
    if (!token(input, "slots") || !(input >> count) || count != 16) return fail(error, "Os slots do save são inválidos.");
    for (auto& id : data.slots) if (!(input >> std::quoted(id))) return fail(error, "O inventário salvo está incompleto.");
    if (!token(input, "end")) return fail(error, "O arquivo de save está incompleto.");
    input >> std::ws;
    if (!input.eof() || !validateSave(data, scene, error)) {
        if (error.empty()) error = "O arquivo de save contém dados inesperados.";
        return false;
    }
    result = std::move(data);
    return true;
}

bool SaveStore::save(const GameSave& data, const engine::Scene& scene, std::string& error) const {
    if (!validateSave(data, scene, error)) return false;
    std::error_code fileError;
    if (!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path(), fileError);
    if (fileError) return fail(error, "Não foi possível criar a pasta de saves.");
    auto temporary = path_;
    temporary += ".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return fail(error, "Não foi possível gravar. O save anterior foi preservado.");
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<float>::max_digits10);
    const auto& p = data.player;
    const auto& c = data.camera;
    output << "VALE_EXPLORADOR_SAVE " << GameSave::version << "\nvale-island-1\nsaved_at " << data.savedAt
        << "\nplayer " << p.position.x << ' ' << p.position.y << ' ' << p.position.z << ' ' << p.verticalVelocity << ' ' << p.grounded << ' ' << static_cast<int>(p.waterState)
        << ' ' << p.crouched
        << ' ' << p.horizontalVelocity.x << ' ' << p.horizontalVelocity.z
        << ' ' << p.airSpeedLimit << ' ' << p.jumpCut
        << "\ncamera " << c.yaw << ' ' << c.pitch << ' ' << c.distance << ' ' << c.thirdPerson
        << "\nfacing " << data.forward.x << ' ' << data.forward.y << ' ' << data.forward.z
        << "\nelapsed " << data.elapsed << "\ncollected " << data.collected.size() << '\n';
    for (const auto& id : data.collected) output << std::quoted(id) << '\n';
    output << "slots 16\n";
    for (const auto& id : data.slots) output << std::quoted(id) << '\n';
    output << "end\n";
    output.flush();
    output.close();
    if (!output) { std::filesystem::remove(temporary, fileError); return fail(error, "Falha ao gravar. O save anterior foi preservado."); }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
#else
    std::filesystem::rename(temporary, path_, fileError);
    if (fileError) {
#endif
        std::filesystem::remove(temporary, fileError);
        return fail(error, "Não foi possível substituir o save anterior.");
    }
    return true;
}

SaveLibrary::SaveLibrary(std::filesystem::path legacyPath) : legacyPath_(std::move(legacyPath)),
    directory_(legacyPath_.parent_path() / (legacyPath_.stem().wstring() + L"-saves")) {}

std::filesystem::path SaveLibrary::pathFor(const std::string& id) const {
    if (id == "legacy") return legacyPath_;
    std::uint64_t number = 0;
    return slotNumber(id, number) ? directory_ / (id + ".v1") : std::filesystem::path{};
}

std::string SaveLibrary::name(const std::string& id) {
    if (id == "legacy") return "Partida anterior";
    std::uint64_t number = 0;
    return slotNumber(id, number) ? "Partida " + std::to_string(number) : "Partida desconhecida";
}

std::vector<SaveEntry> SaveLibrary::list(const engine::Scene& scene, std::string& error) const {
    error.clear();
    std::vector<SaveEntry> entries;
    const auto append = [&](const std::string& id, const std::filesystem::path& path) {
        SaveEntry entry;
        entry.id = id; entry.name = name(id);
        GameSave data;
        entry.valid = SaveStore(path).load(data, scene, entry.error);
        if (entry.valid) { entry.savedAt = data.savedAt; entry.elapsed = data.elapsed; }
        entries.push_back(std::move(entry));
    };
    std::error_code fileError;
    if (std::filesystem::is_regular_file(legacyPath_, fileError)) append("legacy", legacyPath_);
    // A missing legacy file is normal, but an inaccessible save directory is
    // an error: treating it as empty could allocate over an existing session.
    fileError.clear();
    const bool exists = std::filesystem::exists(directory_, fileError);
    if (!fileError && exists) {
        for (std::filesystem::directory_iterator it(directory_, fileError), end; !fileError && it != end; it.increment(fileError)) {
            std::error_code entryError;
            const auto& path = it->path();
            std::uint64_t number = 0;
            if (path.extension() == ".v1" && slotNumber(path.stem().string(), number) && it->is_regular_file(entryError))
                append(path.stem().string(), path);
        }
    }
    if (fileError) error = "Não foi possível consultar a pasta de salvamentos.";
    std::sort(entries.begin(), entries.end(), [](const SaveEntry& a, const SaveEntry& b) {
        if (a.valid != b.valid) return a.valid > b.valid;
        if (a.savedAt != b.savedAt) return a.savedAt > b.savedAt;
        std::uint64_t first = 0, second = 0;
        slotNumber(a.id, first); slotNumber(b.id, second);
        return first > second;
    });
    return entries;
}

bool SaveLibrary::load(const std::string& id, GameSave& result, const engine::Scene& scene, std::string& error) const {
    const auto path = pathFor(id);
    if (path.empty()) return fail(error, "O salvamento selecionado é inválido.");
    return SaveStore(path).load(result, scene, error);
}

bool SaveLibrary::remove(const std::string& id, std::string& error) const {
    error.clear();
    const auto path = pathFor(id);
    if (path.empty()) return fail(error, "O salvamento selecionado é inválido.");
    std::error_code fileError;
    const auto status = std::filesystem::symlink_status(path, fileError);
    if (status.type() == std::filesystem::file_type::not_found)
        return fail(error, "Este salvamento já não existe. Volte e atualize a lista.");
    if (fileError || !std::filesystem::is_regular_file(status))
        return fail(error, "Não foi possível acessar o arquivo deste salvamento.");
    // Non-recursive: never remove a directory, temporary file or another slot.
    if (!std::filesystem::remove(path, fileError) || fileError)
        return fail(error, "Não foi possível excluir. O salvamento foi preservado.");
    return true;
}

bool SaveLibrary::save(std::string& id, const GameSave& data, const engine::Scene& scene, std::string& error) const {
    std::string target = id;
    if (!validateSave(data, scene, error)) return false;
    if (target.empty()) {
        const auto entries = list(scene, error);
        if (!error.empty()) return false;
        std::uint64_t latest = 0;
        for (const auto& entry : entries) {
            std::uint64_t number = 0;
            if (slotNumber(entry.id, number)) latest = std::max(latest, number);
        }
        if (latest == std::numeric_limits<std::uint64_t>::max()) return fail(error, "Não há espaço para outra identificação de partida.");
        std::ostringstream formatted;
        formatted << "partida-" << std::setfill('0') << std::setw(6) << latest + 1;
        target = formatted.str();
    }
    const auto path = pathFor(target);
    if (path.empty()) return fail(error, "O salvamento selecionado é inválido.");
    if (!SaveStore(path).save(data, scene, error)) return false;
    id = target;
    return true;
}
} // namespace game
