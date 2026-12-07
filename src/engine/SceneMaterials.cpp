#include "engine/NativeFiles.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
namespace engine {
namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
std::size_t editable(const SceneDocument &scene, const std::string &id) {
    const SceneGraph graph(scene);
    for (const auto &child : graph.subtree({id})) {
        const auto i = graph.index(child);
        check(!graph.hidden(i) && !graph.locked(i),
              "Mostre e desbloqueie a subarvore antes de editar materiais.");
    }
    return graph.index(id);
}
bool equivalent(const MaterialValues &a, const MaterialValues &b) {
    auto copy = b;
    for (const auto &ch : materialChannels)
        copy.*ch.path = a.*ch.path;
    if (!sameMaterialValues(a, copy))
        return false;
    for (const auto &ch : materialChannels) {
        const auto &x = a.*ch.path, &y = b.*ch.path;
        if (x != y && (!std::filesystem::is_regular_file(x) || !std::filesystem::is_regular_file(y) ||
                       modelFileHash(x) != modelFileHash(y)))
            return false;
    }
    return true;
}
} // namespace
bool sameMaterialValues(const MaterialValues &a, const MaterialValues &b) {
    return ColorToInt(a.color) == ColorToInt(b.color) && a.texture == b.texture &&
           a.normalMap == b.normalMap && a.ormMap == b.ormMap &&
           Vector2Distance(a.tiling, b.tiling) < .00001f && std::abs(a.roughness - b.roughness) < .00001f &&
           std::abs(a.metallic - b.metallic) < .00001f;
}
bool sameMaterialBindings(const SceneObject &a, const SceneObject &b) {
    if (a.materials.size() != b.materials.size())
        return false;
    for (const auto &x : a.materials) {
        const auto *y = materialBinding(b, x.slot);
        if (!y || x.material != y->material ||
            x.overrideValues.has_value() != y->overrideValues.has_value() ||
            (x.overrideValues && !sameMaterialValues(*x.overrideValues, *y->overrideValues)))
            return false;
    }
    return true;
}
void validateMaterialValues(const MaterialValues &v) {
    check(std::isfinite(v.roughness) && v.roughness >= .04f && v.roughness <= 1 &&
              std::isfinite(v.metallic) && v.metallic >= 0 && v.metallic <= 1 && std::isfinite(v.tiling.x) &&
              std::isfinite(v.tiling.y) && v.tiling.x >= .01f && v.tiling.y >= .01f && v.tiling.x <= 256 &&
              v.tiling.y <= 256,
          "Parametros de material invalidos.");
    for (const auto &ch : materialChannels) {
        const auto &file = v.*ch.path;
        if (file.empty()) continue;
        auto ext = file.extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        check(file.is_absolute() && ext == ".png", "Textura precisa ser PNG com caminho resolvido.");
    }
}
const MaterialBinding *materialBinding(const SceneObject &o, int slot) {
    const auto it =
        std::find_if(o.materials.begin(), o.materials.end(), [&](const auto &b) { return b.slot == slot; });
    return it == o.materials.end() ? nullptr : &*it;
}
MaterialValues effectiveMaterial(const SceneDocument &s, const MaterialBinding &b) {
    const auto *m = s.material(b.material);
    check(m != nullptr, "Material referenciado ausente.");
    return b.overrideValues ? *b.overrideValues : m->values;
}
void validateTexturePng(const std::filesystem::path &file) {
    check(std::filesystem::is_regular_file(file) && std::filesystem::file_size(file) <= 16 * 1024 * 1024,
          "Textura ausente ou maior que 16 MiB.");
    std::ifstream in(file, std::ios::binary);
    std::array<unsigned char, 24> h{};
    in.read(reinterpret_cast<char *>(h.data()), h.size());
    const std::array<unsigned char, 8> sig{137, 80, 78, 71, 13, 10, 26, 10};
    check(bool(in) && std::equal(sig.begin(), sig.end(), h.begin()) && h[8] == 0 && h[9] == 0 && h[10] == 0 &&
              h[11] == 13 && h[12] == 'I' && h[13] == 'H' && h[14] == 'D' && h[15] == 'R',
          "Cabecalho PNG invalido.");
    const auto size = [&](int n) {
        return (unsigned(h[n]) << 24) | (unsigned(h[n + 1]) << 16) | (unsigned(h[n + 2]) << 8) | h[n + 3];
    };
    check(size(16) > 0 && size(20) > 0 && size(16) <= 4096 && size(20) <= 4096,
          "PNG deve ter dimensoes entre 1 e 4096 pixels.");
}
void validateTextureImage(const std::filesystem::path &file) {
    ensureNativeFileAccess();
    validateTexturePng(file);
    Image image = LoadImage(file.u8string().c_str());
    const bool valid = IsImageValid(image);
    if (image.data)
        UnloadImage(image);
    check(valid, "Nao foi possivel decodificar a textura PNG.");
}
void visitMaterialTextures(SceneDocument &s, const std::function<void(std::filesystem::path &)> &visit) {
    const auto surface = [&](MaterialValues &v) {
        for (const auto &ch : materialChannels)
            if (!(v.*ch.path).empty()) visit(v.*ch.path);
    };
    for (auto &m : s.materials)
        surface(m.values);
    const auto object = [&](SceneObject &o) {
        for (auto &b : o.materials)
            if (b.overrideValues)
                surface(*b.overrideValues);
    };
    for (auto &o : s.objects)
        object(o);
    for (auto &p : s.prefabs)
        for (auto &b : p.bindings)
            object(b.base);
}
bool usesDetailMaps(const SceneDocument &s) {
    const auto detailed = [](const MaterialValues &v) { return !v.normalMap.empty() || !v.ormMap.empty(); };
    const auto local = [&](const SceneObject &o) {
        return std::any_of(o.materials.begin(), o.materials.end(), [&](const auto &b) {
            return b.overrideValues && detailed(*b.overrideValues);
        });
    };
    for (const auto &m : s.materials)
        if (detailed(m.values)) return true;
    for (const auto &o : s.objects)
        if (local(o)) return true;
    for (const auto &p : s.prefabs)
        for (const auto &b : p.bindings)
            if (local(b.base)) return true;
    return false;
}
void retainUsedMaterials(SceneDocument &s) {
    std::unordered_set<std::string> used;
    for (const auto &o : s.objects)
        for (const auto &b : o.materials)
            used.insert(b.material);
    for (const auto &p : s.prefabs)
        for (const auto &b : p.bindings)
            for (const auto &m : b.base.materials)
                used.insert(m.material);
    s.materials.erase(std::remove_if(s.materials.begin(), s.materials.end(),
                                     [&](const auto &m) { return !used.count(m.id); }),
                      s.materials.end());
}
void copyMaterialTextures(SceneDocument &s, const std::filesystem::path &folder) {
    std::unordered_map<std::string, std::filesystem::path> copied;
    visitMaterialTextures(s, [&](auto &file) {
        validateTextureImage(file);
        const auto hash = modelFileHash(file);
        if (!copied.count(hash)) {
            std::filesystem::create_directories(folder);
            const auto target = std::filesystem::absolute(folder / (newSceneId() + ".png"));
            std::filesystem::copy_file(file, target);
            copied.emplace(hash, target);
        }
        file = copied.at(hash);
    });
}
void assignMaterial(SceneDocument &s, const std::string &id, int slot, const std::string &material) {
    const auto index = editable(s, id);
    const auto *previous = materialBinding(s.objects[index], slot);
    if ((!previous && material.empty()) ||
        (previous && previous->material == material && !previous->overrideValues))
        return;
    auto next = s;
    auto &o = next.objects[index];
    check(!o.asset.empty() && slot >= 0 && slot < 256, "Escolha um modelo e uma parte valida.");
    o.materials.erase(
        std::remove_if(o.materials.begin(), o.materials.end(), [&](const auto &b) { return b.slot == slot; }),
        o.materials.end());
    if (!material.empty()) {
        check(s.material(material) != nullptr, "Material ausente.");
        o.materials.push_back({slot, material, {}});
    }
    o.materialOverride = true;
    next.validate();
    s.objects[index] = o;
}
void setMaterialOverride(SceneDocument &s, const std::string &id, int slot,
                         const std::optional<MaterialValues> &v) {
    const auto index = editable(s, id);
    auto next = s;
    auto &o = next.objects[index];
    bool found = false;
    for (auto &b : o.materials)
        if (b.slot == slot) {
            b.overrideValues = v;
            found = true;
        }
    check(found, "Atribua um material antes de ajustar a instancia.");
    o.materialOverride = true;
    next.validate();
    s.objects[index] = o;
}
void editSharedMaterial(SceneDocument &s, const std::string &id, const MaterialValues &v,
                        const std::string &name) {
    check(s.material(id) != nullptr, "Material ausente.");
    if (s.material(id)->name == name && sameMaterialValues(s.material(id)->values, v))
        return;
    for (const auto &o : s.objects)
        if (std::any_of(o.materials.begin(), o.materials.end(),
                        [&](const auto &b) { return b.material == id && !b.overrideValues; }))
            editable(s, o.id);
    auto next = s;
    auto old = *s.material(id);
    bool archived = false;
    old.id = newSceneId();
    for (auto &p : next.prefabs)
        for (auto &b : p.bindings)
            for (auto &m : b.base.materials)
                if (m.material == id && !m.overrideValues) {
                    m.material = old.id;
                    archived = true;
                }
    if (archived)
        next.materials.push_back(old);
    for (auto &m : next.materials)
        if (m.id == id) {
            m.values = v;
            m.name = name;
        }
    next.validate();
    // Preserve SceneObject references held by the inspector.
    s.materials = std::move(next.materials);
    s.prefabs = std::move(next.prefabs);
}
void mergeMaterials(SceneDocument &scene, SceneDocument &incoming) {
    std::unordered_map<std::string, std::string> mapping;
    for (auto m : incoming.materials) {
        const auto original = m.id;
        if (const auto *existing = scene.material(m.id)) {
            if (m.name != existing->name || !equivalent(m.values, existing->values)) {
                const auto reused =
                    std::find_if(scene.materials.begin(), scene.materials.end(), [&](const auto &candidate) {
                        return candidate.name == m.name && equivalent(candidate.values, m.values);
                    });
                if (reused != scene.materials.end())
                    m.id = reused->id;
                else {
                    m.id = newSceneId();
                    scene.materials.push_back(m);
                }
            }
        } else
            scene.materials.push_back(m);
        mapping.emplace(original, m.id);
    }
    for (auto &m : incoming.materials)
        m.id = mapping.at(m.id);
    for (auto &o : incoming.objects)
        for (auto &b : o.materials)
            b.material = mapping.at(b.material);
}
} // namespace engine
