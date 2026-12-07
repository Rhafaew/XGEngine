#include "RuntimeFixture.hpp"
#include "editor/EditorPersistence.hpp"
#include "editor/PrefabFiles.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneMaterials.hpp"
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
namespace fs = std::filesystem;
using namespace engine;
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
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path &p, const std::string &text) {
    std::ofstream out(p, std::ios::binary);
    out << text;
}
struct Fixture {
    fs::path root, png;
    ProjectDocument project;
    SceneDocument scene;
    explicit Fixture(const fs::path &folder) : root(folder) {
        project = createProject(root, "Materiais");
        scene = SceneDocument::load(project.startScene);
        addBox(scene, root / "Assets/Primitives", false);
        png = root / "Fonte.png";
        auto image = GenImageChecked(16, 16, 4, 4, WHITE, DARKGREEN);
        require(ExportImage(image, png.u8string().c_str()), "PNG de teste nao foi gerado.");
        UnloadImage(image);
        scene.materials.push_back({"surface", "Superficie", {}});
        assignMaterial(scene, scene.objects[0].id, 0, "surface");
        assignMaterial(scene, scene.objects[1].id, 0, "surface");
    }
    std::string id(int n = 1) const { return scene.objects.at(n).id; }
    MaterialValues surface(int n = 1) const {
        return effectiveMaterial(scene, *materialBinding(scene.objects.at(n), 0));
    }
};
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-materials-" + newSceneId());
    fs::create_directories(root);
    int fixture = 0;
    const auto make = [&] { return Fixture(root / std::to_string(++fixture)); };
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"ajuste por objeto nao altera outros objetos nem o recurso",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.color = RED;
             v.roughness = .2f;
             v.metallic = .8f;
             setMaterialOverride(f.scene, f.id(), 0, v);
             require(f.surface().color.r == 230 &&
                         sameMaterialValues(f.surface(0), f.scene.materials[0].values),
                     "Ajuste vazou para outro objeto.");
         }},
        {"edicao compartilhada altera usuarios sem ajustes locais",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.color = BLUE;
             setMaterialOverride(f.scene, f.id(), 0, v);
             auto shared = v;
             shared.color = RED;
             editSharedMaterial(f.scene, "surface", shared, "Vermelho");
             require(sameMaterialValues(f.surface(0), shared) && sameMaterialValues(f.surface(), v),
                     "Prioridade dos ajustes incorreta.");
         }},
        {"restaurar e voltar ao GLB preserva identidade e componentes",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.color = RED;
             setMaterialOverride(f.scene, f.id(), 0, v);
             setMaterialOverride(f.scene, f.id(), 0, {});
             require(sameMaterialValues(f.surface(), f.scene.materials[0].values),
                     "Restaurar nao removeu ajuste.");
             const auto id = f.id();
             assignMaterial(f.scene, id, 0, {});
             require(f.scene.objects[1].materials.empty() && f.id() == id &&
                         !f.scene.objects[1].asset.empty(),
                     "Voltar ao GLB perdeu objeto/modelo.");
         }},
        {"documento v5 preserva material textura slots e ajuste ao reabrir",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.texture = f.png;
             v.tiling = {2, 3};
             setMaterialOverride(f.scene, f.id(), 0, v);
             const auto file = f.root / "Valores.scene.json";
             f.scene.save(file);
             const auto j = nlohmann::json::parse(bytes(file));
             f.scene = SceneDocument::load(file);
             require(j["version"] == 5 && sameMaterialValues(f.surface(), v),
                     "Persistencia v5 perdeu propriedades.");
         }},
        {"dados invalidos e referencias duplicadas sao recusados sem alterar cena",
         [&] {
             auto f = make();
             const auto before = f.scene.serialize(f.project.startScene);
             auto v = f.surface();
             v.roughness = std::numeric_limits<float>::quiet_NaN();
             require(fails([&] { setMaterialOverride(f.scene, f.id(), 0, v); }), "NaN aceito.");
             require(fails([&] { assignMaterial(f.scene, f.id(), 256, "surface"); }),
                     "Parte fora do limite aceita.");
             require(fails([&] { assignMaterial(f.scene, f.id(), 0, "missing"); }),
                     "Material ausente aceito.");
             require(f.scene.serialize(f.project.startScene) == before, "Falha alterou a cena.");
             auto bad = f.scene;
             bad.objects[1].materials.push_back(bad.objects[1].materials[0]);
             require(fails([&] { bad.validate(); }), "Parte duplicada aceita.");
         }},
        {"versoes antigas continuam sem materiais e v5 nao pode ser mascarada como v4",
         [&] {
             auto f = make();
             auto old = basicScene(f.root / "Legado");
             const auto file = f.root / "Legado.scene.json";
             old.save(file);
             require(nlohmann::json::parse(bytes(file))["version"] == 3 &&
                         SceneDocument::load(file).materials.empty(),
                     "Cena antiga mudou de contrato.");
             auto j = nlohmann::json::parse(f.scene.serialize(file));
             j["version"] = 4;
             write(file, j.dump());
             require(fails([&] { SceneDocument::load(file); }), "Materiais aceitos com versao antiga.");
         }},
        {"objetos e usuarios compartilhados bloqueados permanecem protegidos",
         [&] {
             auto f = make();
             f.scene.objects[0].editorLocked = true;
             auto v = f.surface();
             v.color = RED;
             require(fails([&] { editSharedMaterial(f.scene, "surface", v, "Teste"); }),
                     "Recurso alterou usuario bloqueado.");
             setMaterialOverride(f.scene, f.id(), 0, v);
             require(f.surface().color.r == RED.r && f.surface(0).color.r == WHITE.r,
                     "Ajuste independente foi bloqueado ou vazou.");
         }},
        {"remover Modelo remove vinculos sem apagar o recurso reutilizavel",
         [&] {
             auto f = make();
             removeComponent(f.scene, f.id(), ComponentType::BoxCollider);
             removeComponent(f.scene, f.id(), ComponentType::Model);
             require(f.scene.objects[1].materials.empty() && f.scene.material("surface"),
                     "Remocao deixou referencia invalida ou apagou recurso.");
         }},
        {"PNG valido e cabecalho invalido dimensoes excessivas e dados truncados",
         [&] {
             auto f = make();
             validateTextureImage(f.png);
             const auto invalid = f.root / "Invalido.png";
             write(invalid, "invalid");
             require(fails([&] { validateTextureImage(invalid); }), "Cabecalho invalido aceito.");
             auto png = bytes(f.png);
             png[16] = 0;
             png[17] = 0;
             png[18] = 0x20;
             png[19] = 0;
             write(invalid, png);
             require(fails([&] { validateTexturePng(invalid); }), "8192 pixels aceitos.");
             write(invalid, bytes(f.png).substr(0, 24));
             require(fails([&] { validateTextureImage(invalid); }), "PNG truncado aceito.");
         }},
        {"salvar como copia texturas e mantem ajustes e bases portateis",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.texture = f.png;
             setMaterialOverride(f.scene, f.id(), 0, v);
             const auto target = f.root / "Scenes/Copia.scene.json";
             const auto saved =
                 editor::saveDocuments(f.scene, target, &f.project, true, editor::fileRevision(target),
                                       editor::fileRevision(f.project.file));
             const auto texture =
                 effectiveMaterial(saved.scene, *materialBinding(saved.scene.objects[1], 0)).texture;
             require(texture != f.png && pathInside(texture, target.parent_path()) &&
                         bytes(texture) == bytes(f.png),
                     "Textura nao foi copiada.");
             fs::remove(f.png);
             validateTextureImage(texture);
         }},
        {"exportacao inclui somente materiais usados e dispensa fontes externas",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.texture = f.png;
             editSharedMaterial(f.scene, "surface", v, "Textura");
             f.scene.materials.push_back({"unused", "Sem uso", {}});
             f.scene.save(f.project.startScene);
             const auto runtime = root / "Runtime.exe";
             write(runtime, "runtime fixture"); prepareRuntimeFixture(runtime);
             const auto target = f.root / "Exportado";
             exportProject(f.project, runtime, target);
             const auto result = SceneDocument::load(target / "Data/Inicial.scene.json");
             require(result.materials.size() == 1 && pathInside(result.materials[0].values.texture, target) &&
                         bytes(result.materials[0].values.texture) == bytes(f.png),
                     "Exportacao perdeu textura ou copiou material sem uso.");
         }},
        {"recuperacao preserva propriedades e revisoes sem gravar originais",
         [&] {
             auto f = make();
             const auto original = bytes(f.project.startScene);
             auto v = f.surface();
             v.color = RED;
             setMaterialOverride(f.scene, f.id(), 0, v);
             editor::RecoveryStore store(f.root / "Recovery");
             store.write({f.scene, f.project.startScene, f.project, false, 0, {}, {}});
             require(sameMaterialValues(effectiveMaterial(store.read().scene,
                                                          *materialBinding(store.read().scene.objects[1], 0)),
                                        v) &&
                         bytes(f.project.startScene) == original,
                     "Recuperacao perdeu material ou alterou original.");
         }},
        {"reimportacao preserva material e ajuste local",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.color = RED;
             setMaterialOverride(f.scene, f.id(), 0, v);
             auto incoming = f.scene;
             incoming.materials.clear();
             for (auto &o : incoming.objects) {
                 o.materials.clear();
                 o.materialOverride = false;
             }
             const auto result = f.scene.reimport(incoming);
             require(sameMaterialValues(effectiveMaterial(result, *materialBinding(result.objects[1], 0)), v),
                     "Reimportacao descartou aparencia local.");
         }},
        {"prefab copia materiais e texturas e preserva ajuste durante atualizacao",
         [&] {
             auto f = make();
             auto v = f.surface();
             v.texture = f.png;
             editSharedMaterial(f.scene, "surface", v, "Fonte");
             const auto prefab = makePrefab(f.scene, {f.id()}, "Reuso");
             const auto file = editor::createPrefabFile(f.root, prefab, "Reuso");
             auto source = loadPrefab(file);
             SceneDocument scene;
             const auto a = instantiatePrefab(scene, source, file);
             const auto b = instantiatePrefab(scene, source, file);
             const auto childA = scene.prefabs[0].bindings[1].object,
                        childB = scene.prefabs[1].bindings[1].object;
             const auto indexA = SceneGraph(scene).index(childA);
             auto local = effectiveMaterial(scene, *materialBinding(scene.objects[indexA], 0));
             local.color = RED;
             setMaterialOverride(scene, childA, 0, local);
             source.materials[0].values.color = BLUE;
             updatePrefab(scene, a, source, true, std::string(64, 'a'));
             updatePrefab(scene, b, source, true, std::string(64, 'a'));
             require(
                 effectiveMaterial(scene, *materialBinding(scene.objects[SceneGraph(scene).index(childA)], 0))
                             .color.r == RED.r &&
                     effectiveMaterial(scene,
                                       *materialBinding(scene.objects[SceneGraph(scene).index(childB)], 0))
                             .color.b == BLUE.b,
                 "Atualizacao perdeu ajuste ou nao propagou origem.");
             const auto count = scene.materials.size();
             updatePrefab(scene, b, source, true, std::string(64, 'a'));
             require(scene.materials.size() == count &&
                         pathInside(source.materials[0].values.texture, file.parent_path()),
                     "Atualizar repetido duplicou recurso ou prefab nao e portatil.");
         }},
        {"edicao compartilhada local conserva base imutavel para mesclagem de prefabs",
         [&] {
             auto f = make();
             const auto prefab = makePrefab(f.scene, {f.id()}, "Base");
             const auto file = editor::createPrefabFile(f.root, prefab, "Base");
             auto source = loadPrefab(file);
             SceneDocument scene;
             const auto rootId = instantiatePrefab(scene, source, file);
             const auto child = scene.prefabs[0].bindings[1].object;
             auto v = scene.materials[0].values;
             v.color = RED;
             editSharedMaterial(scene, scene.materials[0].id, v, "Local");
             updatePrefab(scene, rootId, source, true, std::string(64, 'a'));
             require(
                 effectiveMaterial(scene, *materialBinding(scene.objects[SceneGraph(scene).index(child)], 0))
                         .color.r == RED.r,
                 "Origem apagou edicao compartilhada local.");
             updatePrefab(scene, rootId, source, false, std::string(64, 'a'));
             require(
                 effectiveMaterial(scene, *materialBinding(scene.objects[SceneGraph(scene).index(child)], 0))
                         .color.r == WHITE.r,
                 "Restaurar nao repôs origem.");
         }},
        {"material ja ajustado na origem continua recebendo novidades da origem",
         [&] {
             auto f = make();
             auto inherited = f.surface();
             inherited.color = GREEN;
             setMaterialOverride(f.scene, f.id(), 0, inherited);
             const auto prefab = makePrefab(f.scene, {f.id()}, "Herdado");
             const auto file = editor::createPrefabFile(f.root, prefab, "Herdado");
             auto source = loadPrefab(file);
             SceneDocument scene;
             const auto rootId = instantiatePrefab(scene, source, file);
             const auto child = scene.prefabs[0].bindings[1].object;
             auto resource = scene.materials[0].values;
             resource.color = RED;
             editSharedMaterial(scene, scene.materials[0].id, resource, "Recurso local");
             source.objects[1].materials[0].overrideValues->color = BLUE;
             updatePrefab(scene, rootId, source, true, std::string(64, 'a'));
             require(
                 effectiveMaterial(scene, *materialBinding(scene.objects[SceneGraph(scene).index(child)], 0))
                         .color.b == BLUE.b,
                 "Edicao de recurso sem efeito bloqueou ajuste herdado da origem.");
         }},
        {"biblioteca reconhece e filtra texturas PNG", [&] {
             auto f = make();
             editor::ProjectBrowser browser;
             browser.setRoot(f.root);
             const auto rows = browser.visible("Fonte.png", editor::ResourceFilter::Textures);
             require(rows.size() == 1 && rows[0]->kind == editor::ResourceKind::Texture &&
                         browser.details(*rows[0]).error.empty(),
                     "PNG nao consta da biblioteca.");
         }}};
    int failures = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-materials-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de materiais passaram.\n";
    return failures ? 1 : 0;
}
