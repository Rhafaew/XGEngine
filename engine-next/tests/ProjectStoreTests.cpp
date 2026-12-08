#include "engine_next/project/ProjectStore.hpp"
#include "engine_next/world/WorldDocument.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    const auto root = std::filesystem::temp_directory_path() / "nova-engine-f6-t01-test";
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    auto created = nova::project::createEmptyProject(root, "Projeto de teste");
    if (!created || created.project->entityCount != 0 || created.project->name != "Projeto de teste") {
        std::cerr << (created ? "Projeto não está vazio" : created.error) << '\n'; return 1;
    }
    auto opened = nova::project::openProject(root);
    if (!opened || opened.project->startupWorld != "Worlds/Main.world") {
        std::cerr << (opened ? "Mundo inicial inesperado" : opened.error) << '\n'; return 2;
    }
    const auto worldPath = root / "Worlds/Main.world";
    auto oldWorld = nova::world::WorldDocument::load(worldPath);
    if (!oldWorld || !oldWorld.world->createEntity("Created entity")) return 4;
    std::string error;
    if (!oldWorld.world->save(worldPath, error)) { std::cerr << error << '\n'; return 5; }
    opened = nova::project::openProject(root);
    if (!opened || opened.project->entityCount != 1) return 6;

    {
        std::ofstream world(root / "Worlds/Main.world", std::ios::binary | std::ios::trunc);
        world << "NovaWorld 1\nentities=0\n";
    }
    if (!nova::project::openProject(root)) return 7;
    {
        std::ofstream world(root / "Worlds/Main.world", std::ios::binary | std::ios::trunc);
        world << "NovaWorld 1\nentities=1\n";
    }
    if (nova::project::openProject(root)) { std::cerr << "Mundo legado não vazio foi aceito" << '\n'; return 3; }
    std::filesystem::remove_all(root, ignored);
    std::cout << "Projeto vazio: criar, abrir e rejeitar conteúdo não vazio aprovados.\n";
    return 0;
}
