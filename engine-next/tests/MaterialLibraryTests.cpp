#include "engine_next/world/MaterialLibrary.hpp"

#include <filesystem>
#include <iostream>

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "nova-engine-f6-t06-material-test";
    std::error_code ignored; fs::remove_all(root, ignored); fs::create_directories(root);
    auto materials = nova::world::loadMaterials(root);
    if (!materials || !materials.materials.empty()) return 1;
    auto material = nova::world::createMaterial("Basalto polido");
    material.baseColor = {0.17, 0.22, 0.31, 1.0}; material.metallic = 0.72; material.roughness = 0.18;
    materials.materials.push_back(material);
    std::string error;
    if (!nova::world::saveMaterials(root, materials.materials, error)) { std::cerr << error << '\n'; return 2; }
    auto reopened = nova::world::loadMaterials(root);
    if (!reopened || reopened.materials.size() != 1 || reopened.materials[0].id != material.id ||
        reopened.materials[0].baseColor.b != material.baseColor.b || reopened.materials[0].metallic != material.metallic) return 3;
    auto invalid = reopened.materials; invalid[0].roughness = 4.0;
    if (nova::world::saveMaterials(root, invalid, error)) return 4;

    const auto worldPath = root / "Worlds/Main.world";
    nova::world::WorldLighting light; light.sunAzimuth = 240; light.ambientIntensity = 0.6; light.shadowsEnabled = false;
    if (!nova::world::saveLighting(worldPath, light, error)) { std::cerr << error << '\n'; return 5; }
    auto loadedLight = nova::world::loadLighting(worldPath);
    if (!loadedLight || loadedLight.lighting.sunAzimuth != 240 || loadedLight.lighting.ambientIntensity != 0.6 || loadedLight.lighting.shadowsEnabled) return 6;
    light.sunElevation = 120;
    if (nova::world::saveLighting(worldPath, light, error)) return 7;
    fs::remove_all(root, ignored);
    std::cout << "Materiais e iluminação: persistência versionada, parâmetros e rejeição de valores inválidos aprovadas.\n";
    return 0;
}
