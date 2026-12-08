#include "engine_next/project/ProjectStore.hpp"
#include "engine_next/world/WorldDocument.hpp"

#include <fstream>
#include <system_error>

namespace nova::project {
namespace {
constexpr const char* projectFile = "Nova.project";
constexpr const char* worldFile = "Worlds/Main.world";

bool validName(const std::string& name) {
    return !name.empty() && name.find_first_of("\r\n=") == std::string::npos;
}

Result failure(std::string message) { return {std::nullopt, std::move(message)}; }
}

Result createEmptyProject(const std::filesystem::path& root, const std::string& name) {
    if (root.empty()) return failure("Informe a pasta do projeto.");
    if (!validName(name)) return failure("O nome do projeto está vazio ou contém caracteres inválidos.");
    std::error_code ec;
    if (std::filesystem::exists(root, ec) && !std::filesystem::is_empty(root, ec))
        return failure("A pasta já existe e não está vazia.");
    std::filesystem::create_directories(root / "Worlds", ec);
    if (!ec) std::filesystem::create_directories(root / "Assets", ec);
    if (!ec) std::filesystem::create_directories(root / ".nova", ec);
    if (ec) return failure("Não foi possível criar as pastas: " + ec.message());

    const auto manifest = root / projectFile;
    const auto world = root / worldFile;
    {
        std::ofstream out(manifest, std::ios::binary | std::ios::trunc);
        if (!out) return failure("Não foi possível criar Nova.project.");
        out << "NovaProject 1\nname=" << name << "\nstartup_world=" << worldFile << "\n";
        if (!out) return failure("Falha ao gravar Nova.project.");
    }
    std::string error;
    if (!world::WorldDocument{}.save(world, error)) return failure(error);
    return openProject(root);
}

Result openProject(const std::filesystem::path& root) {
    std::ifstream manifest(root / projectFile, std::ios::binary);
    if (!manifest) return failure("Projeto não encontrado: Nova.project.");
    std::string signature, nameLine, worldLine, extra;
    if (!std::getline(manifest, signature) || !std::getline(manifest, nameLine) ||
        !std::getline(manifest, worldLine) || std::getline(manifest, extra))
        return failure("Manifesto do projeto inválido.");
    if (signature != "NovaProject 1" || nameLine.rfind("name=", 0) != 0 ||
        worldLine != std::string("startup_world=") + worldFile)
        return failure("Versão ou campos do manifesto não são compatíveis.");
    const auto name = nameLine.substr(5);
    if (!validName(name)) return failure("Nome do projeto inválido.");

    const auto openedWorld = world::WorldDocument::load(root / worldFile);
    if (!openedWorld) {
        // Read projects created during F6-T01 until the user saves them in the
        // versioned world format. This compatibility path accepts only empty worlds.
        std::ifstream legacy(root / worldFile, std::ios::binary);
        std::string signature, entities, trailing;
        if (!legacy || !std::getline(legacy, signature) || !std::getline(legacy, entities) ||
            std::getline(legacy, trailing) || signature != "NovaWorld 1" || entities != "entities=0")
            return failure("O mundo inicial está ausente ou inválido: " + openedWorld.error);
        return {Project{std::filesystem::absolute(root), name, worldFile, 0}, {}};
    }
    return {Project{std::filesystem::absolute(root), name, worldFile, openedWorld.world->entities().size()}, {}};
}

} // namespace nova::project
