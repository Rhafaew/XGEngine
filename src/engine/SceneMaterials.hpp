#pragma once
#include "engine/SceneDocument.hpp"
#include <functional>
namespace engine {
struct MaterialTextureChannel {
    const char *field;
    const char *label;
    std::filesystem::path MaterialValues::*path;
};
inline constexpr MaterialTextureChannel materialChannels[] = {
    {"texture", "Cor-base", &MaterialValues::texture},
    {"normal_map", "Normal", &MaterialValues::normalMap},
    {"orm_map", "ORM", &MaterialValues::ormMap}
};
bool usesDetailMaps(const SceneDocument &scene);
bool sameMaterialValues(const MaterialValues &a, const MaterialValues &b);
bool sameMaterialBindings(const SceneObject &a, const SceneObject &b);
void validateMaterialValues(const MaterialValues &values);
const MaterialBinding *materialBinding(const SceneObject &object, int slot);
MaterialValues effectiveMaterial(const SceneDocument &scene, const MaterialBinding &binding);
// CPU validation before decoding/allocating image pixels. PNG up to 4096x4096/16 MiB.
void validateTexturePng(const std::filesystem::path &file);
void validateTextureImage(const std::filesystem::path &file);
// Includes comparison bases, so portable saves retain everything needed by undo/update.
void visitMaterialTextures(SceneDocument &scene, const std::function<void(std::filesystem::path &)> &visitor);
void retainUsedMaterials(SceneDocument &scene);
void copyMaterialTextures(SceneDocument &scene, const std::filesystem::path &folder);
// All operations validate candidates and respect authoring protections.
void assignMaterial(SceneDocument &scene, const std::string &object, int slot, const std::string &material);
void setMaterialOverride(SceneDocument &scene, const std::string &object, int slot,
                         const std::optional<MaterialValues> &values);
void editSharedMaterial(SceneDocument &scene, const std::string &material, const MaterialValues &values,
                        const std::string &name);
// Copy needed resources and remap colliding IDs without modifying existing materials.
void mergeMaterials(SceneDocument &scene, SceneDocument &incoming);
} // namespace engine
