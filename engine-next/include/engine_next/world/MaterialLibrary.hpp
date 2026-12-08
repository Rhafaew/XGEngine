#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace nova::world {

struct Color4 { double r{0.8}; double g{0.8}; double b{0.8}; double a{1.0}; };
struct Material {
    std::string id;
    std::string name;
    Color4 baseColor{};
    Color4 emissiveColor{0.0, 0.0, 0.0, 1.0};
    double metallic{};
    double roughness{0.5};
    double emissiveStrength{};
};
struct MaterialLibraryResult {
    std::vector<Material> materials;
    std::string error;
    explicit operator bool() const noexcept { return error.empty(); }
};

MaterialLibraryResult loadMaterials(const std::filesystem::path& projectRoot);
bool saveMaterials(const std::filesystem::path& projectRoot, const std::vector<Material>& materials,
                   std::string& error);
Material createMaterial(std::string name);

struct WorldLighting {
    Color4 ambientColor{0.35, 0.38, 0.42, 1.0};
    double ambientIntensity{0.35};
    Color4 sunColor{1.0, 0.92, 0.78, 1.0};
    double sunIntensity{1.0};
    double sunAzimuth{45.0};
    double sunElevation{45.0};
    bool shadowsEnabled{true};
};
struct LightingResult {
    WorldLighting lighting;
    std::string error;
    explicit operator bool() const noexcept { return error.empty(); }
};
LightingResult loadLighting(const std::filesystem::path& worldPath);
bool saveLighting(const std::filesystem::path& worldPath, const WorldLighting& lighting,
                  std::string& error);

} // namespace nova::world
