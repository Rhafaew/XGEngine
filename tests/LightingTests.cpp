#include "RuntimeFixture.hpp"
#include "editor/PrefabFiles.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneLighting.hpp"
#include "raymath.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> bool fails(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
std::string bytes(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
void write(const fs::path &p, const std::string &s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}
SceneDocument lit() {
    SceneDocument s;
    s.lighting.emplace();
    SceneObject o;
    o.id = "light";
    o.name = "Lanterna";
    o.pointLight.emplace();
    s.objects.push_back(o);
    return s;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-lighting-" + newSceneId());
    fs::create_directories(root);
    int failures = 0;
    const std::vector<std::pair<const char *, std::function<void()>>> cases{
        {"v6 preserva ambiente sol sombras e componente de luz",
         [&] {
             auto s = lit();
             s.lighting->sunColor = ORANGE;
             s.lighting->ambientIntensity = .2f;
             s.lighting->shadowQuality = 3;
             s.objects[0].pointLight->range = 12;
             s.objects[0].position = {2, 3, 4};
             s.save(root / "scene.json");
             auto t = SceneDocument::load(root / "scene.json");
             require(t.serialize(root / "scene.json") == s.serialize(root / "scene.json") &&
                         nlohmann::json::parse(bytes(root / "scene.json"))["version"] == 6,
                     "Persistencia perdeu luzes.");
         }},
        {"luzes e materiais coexistem na cena v6 e nas bases de prefab",
         [&] {
             auto source = basicScene(root / "CombinedAssets");
             source.lighting.emplace();
             source.materials.push_back({"surface", "Superficie", {}});
             source.objects[0].materials = {{0, "surface", {}}};
             addComponent(source, source.objects[0].id, ComponentType::PointLight);
             auto prefab = makePrefab(source, {source.objects[0].id}, "Luz com modelo");
             prefab.save(root / "Combined.prefab.json");
             prefab = loadPrefab(root / "Combined.prefab.json");
             SceneDocument scene;
             scene.lighting = source.lighting;
             instantiatePrefab(scene, prefab, root / "Combined.prefab.json");
             scene.save(root / "Combined.scene.json");
             auto loaded = SceneDocument::load(root / "Combined.scene.json");
             require(loaded.serialize(root / "Combined.scene.json") ==
                             scene.serialize(root / "Combined.scene.json") &&
                         loaded.objects[1].pointLight && !loaded.objects[1].materials.empty(),
                     "v6 perdeu materiais ou base de prefab.");
         }},
        {"cenas antigas mantem constantes e formato sem sombras",
         [&] {
             SceneDocument s;
             const auto l = effectiveLighting(s);
             require(l.shadowQuality == 0 && l.sunIntensity == .65f && l.ambientIntensity == .42f,
                     "Migracao alterou legado.");
             require(nlohmann::json::parse(s.serialize(root / "old.json"))["version"] == 3,
                     "Cena antiga promovida sem necessidade.");
         }},
        {"dados de luz nao podem se disfarcar de formato anterior",
         [&] {
             auto j = nlohmann::json::parse(lit().serialize(root / "bad.json"));
             j["version"] = 5;
             write(root / "bad.json", j.dump());
             require(fails([&] { SceneDocument::load(root / "bad.json"); }), "v5 aceitou luz.");
             j.erase("lighting");
             write(root / "bad.json", j.dump());
             require(fails([&] { SceneDocument::load(root / "bad.json"); }), "Componente v6 aceito em v5.");
         }},
        {"NaN limites de qualidade alcance e intensidade rejeitados",
         [&] {
             auto s = lit();
             s.lighting->shadowDistance = std::numeric_limits<float>::quiet_NaN();
             require(fails([&] { s.validate(); }), "NaN aceito.");
             s = lit();
             s.lighting->shadowQuality = 4;
             require(fails([&] { s.validate(); }), "Qualidade invalida aceita.");
             s = lit();
             s.objects[0].pointLight->range = 0;
             require(fails([&] { s.validate(); }), "Alcance zero aceito.");
             s = lit();
             s.objects[0].pointLight->intensity = -1;
             require(fails([&] { s.validate(); }), "Intensidade negativa aceita.");
         }},
        {"limite de 16 luzes inclui componentes desativados",
         [&] {
             auto s = lit();
             for (int n = 1; n < 16; ++n) {
                 auto o = s.objects[0];
                 o.id = std::to_string(n);
                 o.pointLight->enabled = false;
                 s.objects.push_back(o);
             }
             s.validate();
             auto o = s.objects[0];
             o.id = "17";
             s.objects.push_back(o);
             require(fails([&] { s.validate(); }), "17 luzes aceitas.");
         }},
        {"adicionar remover luz preserva modelo filhos e protecoes",
         [&] {
             SceneDocument s;
             SceneObject o;
             o.id = "group";
             o.group = true;
             s.objects.push_back(o);
             addComponent(s, "group", ComponentType::PointLight);
             require(!s.objects[0].group && s.objects[0].lightOverride && s.objects[0].pointLight,
                     "Luz nao adicionada.");
             s.objects[0].editorLocked = true;
             require(fails([&] { removeComponent(s, "group", ComponentType::PointLight); }),
                     "Bloqueio ignorado.");
             s.objects[0].editorLocked = false;
             removeComponent(s, "group", ComponentType::PointLight);
             require(s.objects[0].group && !s.objects[0].pointLight && s.objects[0].lightOverride,
                     "Remocao inconsistente.");
         }},
        {"posicao de luz segue hierarquia sem alterar alcance pela escala",
         [&] {
             auto s = lit();
             SceneObject parent;
             parent.id = "parent";
             parent.group = true;
             parent.position = {3, 2, 1};
             parent.scale = {2, 3, 4};
             s.objects.push_back(parent);
             s.objects[0].parent = "parent";
             s.objects[0].position = {1, 1, 1};
             auto p = Vector3Transform({}, SceneGraph(s).world(0));
             require(Vector3Distance(p, {5, 5, 5}) < .0001f && s.objects[0].pointLight->range == 8,
                     "Posicao/alcance inconsistente.");
         }},
        {"reimportacao preserva ambiente e ajuste ou remocao local da luz",
         [&] {
             auto s = lit();
             s.objects[0].lightOverride = true;
             s.objects[0].pointLight->range = 19;
             auto incoming = s;
             incoming.lighting.reset();
             incoming.objects[0].pointLight.reset();
             incoming.objects[0].group = true;
             incoming.objects[0].lightOverride = false;
             auto t = s.reimport(incoming);
             require(t.lighting && t.objects[0].pointLight->range == 19, "Reimportacao perdeu luz.");
             removeComponent(s, "light", ComponentType::PointLight);
             incoming = lit();
             t = s.reimport(incoming);
             require(!t.objects[0].pointLight, "Remocao local perdida.");
         }},
        {"prefab atualiza conserva ajuste local e restaura luz",
         [&] {
             auto source = makePrefab(lit(), {"light"}, "Lanterna");
             const auto file = editor::createPrefabFile(root, source, "Lanterna");
             source = loadPrefab(file);
             SceneDocument s;
             const auto a = instantiatePrefab(s, source, file);
             const auto b = instantiatePrefab(s, source, file);
             const auto child = s.prefabs[0].bindings[1].object;
             auto &o = s.objects[SceneGraph(s).index(child)];
             o.pointLight->range = 17;
             source.objects[1].pointLight->intensity = 4;
             updatePrefab(s, a, source, true, std::string(64, 'a'));
             updatePrefab(s, b, source, true, std::string(64, 'a'));
             require(s.objects[SceneGraph(s).index(child)].pointLight->range == 17 &&
                         prefabOverrides(s, a).modified == 1,
                     "Ajuste local perdido.");
             updatePrefab(s, a, source, false, std::string(64, 'a'));
             require(s.objects[SceneGraph(s).index(child)].pointLight->intensity == 4, "Restaurar falhou.");
         }},
        {"recuperacao e exportacao preservam ambiente e luzes sem mexer no original",
         [&] {
             auto p = createProject(root / "Project", "Luzes");
             auto s = SceneDocument::load(p.startScene);
             addBox(s, p.file.parent_path() / "Assets/Primitives", false);
             s.lighting.emplace();
             addComponent(s, s.objects[1].id, ComponentType::PointLight);
             auto original = bytes(p.startScene);
             editor::RecoveryStore recovery(root / "Recovery");
             recovery.write({s, p.startScene, p, false, 0, {}, {}});
             require(recovery.read().scene.lighting && recovery.read().scene.objects[1].pointLight &&
                         bytes(p.startScene) == original,
                     "Recuperacao alterou original.");
             s.save(p.startScene);
             write(root / "Runtime.exe", "runtime fixture"); prepareRuntimeFixture(root / "Runtime.exe");
             exportProject(p, root / "Runtime.exe", root / "Export");
             auto t = SceneDocument::load(root / "Export/Data/Inicial.scene.json");
             require(t.lighting && t.objects[1].pointLight && t.prefabs.empty(), "Exportacao perdeu luzes.");
         }},
        {"projecao de sombras suporta sol vertical e estabiliza pequenos movimentos", [&] {
             auto a = sceneShadowView({0, 0, 0}, {0, 1, 0}, 60, 2048);
             auto b = sceneShadowView({.00001f, 0, 0}, {0, 1, 0}, 60, 2048);
             require(std::isfinite(a.viewProjection.m0) &&
                         Vector3Distance(a.camera.target, b.camera.target) < .000001f,
                     "Sol vertical ou estabilizacao falhou.");
             require(intersectsShadow({{-1, -1, -1}, {1, 1, 1}}, a.viewProjection) &&
                         !intersectsShadow({{1000, 0, 0}, {1001, 1, 1}}, a.viewProjection),
                     "Culling invalido.");
             require(shadowResolution(0) == 0 && shadowResolution(1) == 1024 && shadowResolution(2) == 2048 &&
                         shadowResolution(3) == 4096,
                     "Resolucoes invalidas.");
         }}};
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de iluminacao passaram.\n";
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-lighting-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    return failures ? 1 : 0;
}
