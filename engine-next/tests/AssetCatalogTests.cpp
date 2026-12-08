#include "engine_next/project/AssetCatalog.hpp"
#include "engine_next/project/ProjectStore.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "nova-engine-f6-t04-test";
    std::error_code ignored;
    fs::remove_all(root, ignored);
    const auto projectPath = root / "Project";
    const auto sourceDir = root / "Sources";
    fs::create_directories(sourceDir);
    {
        std::ofstream file(sourceDir / "terrain.glb", std::ios::binary);
        file << "glb-placeholder-v1";
    }
    auto project = nova::project::createEmptyProject(projectPath, "Assets test");
    if (!project) { std::cerr << project.error << '\n'; return 1; }
    auto imported = nova::project::importAsset(projectPath, sourceDir / "terrain.glb");
    if (!imported || imported.assets.size() != 1 || imported.assets[0].type != "Modelo 3D" ||
        imported.assets[0].missing || imported.assets[0].modified) {
        std::cerr << (imported ? "Importação inicial inválida" : imported.error) << '\n'; return 2;
    }
    const auto stableId = imported.assets[0].id;
    if (stableId.size() != 36 || !fs::exists(projectPath / imported.assets[0].relativePath)) return 3;
    auto reopened = nova::project::openProject(projectPath);
    auto relisted = nova::project::listAssets(projectPath);
    if (!reopened || !relisted || relisted.assets.size() != 1 || relisted.assets[0].id != stableId) return 4;

    {
        std::ofstream file(sourceDir / "terrain.glb", std::ios::binary | std::ios::trunc);
        file << "glb-placeholder-v2-with-changes";
    }
    auto reimported = nova::project::reimportAsset(projectPath, stableId, sourceDir / "terrain.glb");
    if (!reimported || reimported.assets.size() != 1 || reimported.assets[0].id != stableId || reimported.assets[0].modified) return 5;
    {
        std::ofstream file(sourceDir / "wrong.png", std::ios::binary);
        file << "not the same asset type";
    }
    if (nova::project::reimportAsset(projectPath, stableId, sourceDir / "wrong.png")) return 8;

    const auto duplicateDir = root / "OtherSource";
    fs::create_directories(duplicateDir);
    {
        std::ofstream file(duplicateDir / "terrain.glb", std::ios::binary);
        file << "different mesh contents";
    }
    auto duplicate = nova::project::importAsset(projectPath, duplicateDir / "terrain.glb");
    if (!duplicate || duplicate.assets.size() != 2 || duplicate.assets[1].id == stableId ||
        duplicate.assets[1].relativePath == duplicate.assets[0].relativePath) return 9;

    {
        std::ofstream file(projectPath / reimported.assets[0].relativePath, std::ios::binary | std::ios::trunc);
        file << "edited-inside-project";
    }
    auto changed = nova::project::listAssets(projectPath);
    if (!changed || changed.assets.size() != 2 || !changed.assets[0].modified) return 6;

    {
        std::ofstream catalog(projectPath / ".nova/AssetCatalog.json", std::ios::binary | std::ios::trunc);
        catalog << R"({"version":1,"assets":[{"id":"evil","path":"../outside.bin","type":"Arquivo","size":0,"fingerprint":"0000000000000000"}]})";
    }
    if (nova::project::listAssets(projectPath)) { std::cerr << "Caminho fora do projeto aceito" << '\n'; return 7; }
    fs::remove_all(root, ignored);
    std::cout << "Catálogo de assets: importação, GUID persistente, colisão de nomes, reimportação, alteração detectada e caminhos confinados aprovados.\n";
    return 0;
}
