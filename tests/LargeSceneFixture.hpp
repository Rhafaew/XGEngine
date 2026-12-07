#pragma once
#include "engine/Prefab.hpp"
namespace test {
// Real source/instance, no meshes or GPU. Prefab comparison bases exercise the
// byte limit while every object and the source file remain individually valid.
inline engine::SceneDocument largePrefabScene(const std::filesystem::path &folder, int count = 8500) {
    engine::SceneDocument prefab;
    prefab.name = "Limite";
    prefab.prefabId = "size-fixture";
    for (int i = 0; i < count; ++i) {
        engine::SceneObject o;
        o.id = "source-" + std::to_string(i);
        o.name = "Elemento";
        o.group = i == 0;
        if (i) {
            o.parent = "source-0";
            o.collision = true;
            o.boxCollider.fitModel = false;
        }
        prefab.objects.push_back(o);
    }
    const auto file = std::filesystem::absolute(folder / "Limite.prefab.json");
    prefab.save(file);
    engine::SceneDocument scene;
    engine::instantiatePrefab(scene, engine::loadPrefab(file), file);
    return scene;
}
} // namespace test
