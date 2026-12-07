#include "editor/PrefabFiles.hpp"
#include "editor/SceneFiles.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneMaterials.hpp"
#include "raymath.h"
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
FileRevision write(const fs::path &root, const fs::path &target, const engine::SceneDocument &input,
                   const FileRevision &expected, const PrefabInspector &inspect) {
    check(engine::pathInside(target, root) && engine::pathInside(target, root / "Assets/Prefabs") &&
              target.filename().u8string().find(".prefab.json") != std::string::npos &&
              !fs::is_symlink(target),
          "Salve o prefab na pasta Assets/Prefabs do projeto.");
    input.validate();
    check(!input.prefabId.empty(), "Documento nao e um prefab.");
    fs::create_directories(target.parent_path());
    auto lockFile = target;
    lockFile += ".lock";
    FileLock lock(lockFile);
    requireRevision(target, expected);
    if (expected.exists)
        check(engine::loadPrefab(target).prefabId == input.prefabId,
              "Preserve o recurso existente; o ID do prefab mudou.");
    const auto resourceFolder = target.parent_path() / ("resources-" + engine::newSceneId());
    const auto stage = target.parent_path() / (".prefab-" + engine::newSceneId() + ".json");
    bool committed = false;
    try {
        auto prefab = input;
        fs::create_directory(resourceFolder);
        for (auto &a : prefab.assets) {
            const auto destination = resourceFolder / (engine::newSceneId() + ".glb");
            fs::copy_file(a.file, destination);
            engine::validateStaticGlb(destination);
            if (inspect) {
                const auto actual = inspect(destination);
                check(Vector3Distance(actual.min, a.bounds.min) < .005f &&
                          Vector3Distance(actual.max, a.bounds.max) < .005f,
                      "Recurso mudou; limites da malha nao correspondem ao prefab.");
            }
            a.file = destination;
        }
        engine::copyMaterialTextures(prefab, resourceFolder);
        prefab.save(stage);
        const auto revision = fileRevision(stage);
        requireRevision(target, expected);
#ifdef _WIN32
        check(MoveFileExW(stage.c_str(), target.c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0,
              "Nao foi possivel publicar o prefab; origem anterior preservada.");
#else
        fs::rename(stage, target);
#endif
        committed = true;
        return revision;
    } catch (...) {
        std::error_code ignored;
        fs::remove(stage, ignored);
        fs::remove(fs::path(stage).concat(".tmp"), ignored);
        if (!committed && engine::pathInside(resourceFolder, target.parent_path()) &&
            resourceFolder.filename().u8string().rfind("resources-", 0) == 0)
            fs::remove_all(resourceFolder, ignored);
        throw;
    }
}
} // namespace
fs::path createPrefabFile(const fs::path &projectRoot, const engine::SceneDocument &prefab,
                          const std::string &name, const PrefabInspector &inspect) {
    const auto root = fs::absolute(projectRoot).lexically_normal();
    const auto safe = validSceneName(name);
    const auto folder = root / "Assets/Prefabs" / fs::u8path(safe + "-" + engine::newSceneId().substr(0, 8));
    const auto target = folder / fs::u8path(safe + ".prefab.json");
    write(root, target, prefab, {}, inspect);
    return target;
}
FileRevision publishPrefabFile(const fs::path &projectRoot, const fs::path &file,
                               const engine::SceneDocument &prefab, const FileRevision &expected,
                               const PrefabInspector &inspect) {
    return write(fs::absolute(projectRoot).lexically_normal(), fs::absolute(file).lexically_normal(), prefab,
                 expected, inspect);
}
} // namespace editor
