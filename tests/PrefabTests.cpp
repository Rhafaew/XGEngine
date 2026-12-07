#include "RuntimeFixture.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/TransformComparison.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/AssetLibrary.hpp"
#include "editor/PrefabFiles.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/TransformTools.hpp"
#include <nlohmann/json.hpp>
#include "raymath.h"
#include <fstream>
#include <functional>
#include <iostream>
namespace fs = std::filesystem;
using namespace engine;
using namespace editor;
namespace {
void require(bool v, const char *message) {
    if (!v)
        throw std::runtime_error(message);
}
template <class F> bool fails(F f) {
    try {
        f();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
bool near(Vector3 a, Vector3 b) { return Vector3Distance(a, b) < .001f; }
SceneObject &object(SceneDocument &s, const std::string &id) { return s.objects.at(SceneGraph(s).index(id)); }
struct Fixture {
    fs::path root, file;
    SceneDocument scene, prefab;
    std::string first, second;
    Fixture(const fs::path &folder) : root(folder) {
        fs::create_directories(root);
        scene = basicScene(root / "Assets/Primitives");
        scene.objects.clear();
        addBox(scene, root / "Assets/Primitives", false);
        scene.objects.back().position = {-2, 1, 0};
        addBox(scene, root / "Assets/Primitives", false);
        scene.objects.back().position = {2, 1, 0};
        prefab = makePrefab(scene, {scene.objects[0].id, scene.objects[1].id}, "Pedras");
        file = createPrefabFile(root, prefab, "Pedras");
        prefab = loadPrefab(file);
        scene.objects.clear();
        first = instantiatePrefab(scene, prefab, file, {-4, 0, 0});
        second = instantiatePrefab(scene, prefab, file, {4, 0, 0});
    }
    std::string child(const std::string &instance, int n = 1) const {
        for (const auto &p : scene.prefabs)
            if (p.root == instance)
                return p.bindings.at(n).object;
        throw std::runtime_error("Sem instancia");
    }
    void update(const std::string &id, bool preserve = true) {
        updatePrefab(scene, id, prefab, preserve, modelFileHash(file));
    }
};
std::string text(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-prefabs-" + newSceneId());
    fs::create_directories(root);
    int ordinal = 0;
    const auto make = [&] { return Fixture(root / std::to_string(++ordinal)); };
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"recurso tem raiz identidade base apoiada e conserva componentes e distancias",
         [&] {
             auto f = make();
             require(f.prefab.objects.size() == 3 && f.prefab.objects[0].group &&
                         near(f.prefab.objects[0].position, {}) &&
                         std::abs(SceneGraph(f.prefab).bounds(0).min.y) < .001f &&
                         near(Vector3Subtract(f.prefab.objects[2].position, f.prefab.objects[1].position),
                              {4, 0, 0}) &&
                         f.prefab.objects[1].collision,
                     "Prefab perdeu geometria.");
         }},
        {"instancias tem IDs exclusivos e compartilham modelos",
         [&] {
             auto f = make();
             require(f.first != f.second && f.child(f.first) != f.child(f.second) &&
                         f.scene.assets.size() == 1 && f.scene.prefabs.size() == 2,
                     "IDs ou recursos duplicados.");
         }},
        {"prefab e recursos copiados sao portateis",
         [&] {
             auto f = make();
             const auto moved = root / "movido";
             fs::rename(f.root, moved);
             const auto loaded = loadPrefab(moved / f.file.lexically_relative(f.root));
             require(fs::exists(loaded.assets[0].file) && pathInside(loaded.assets[0].file, moved),
                     "Copia depende da origem.");
         }},
        {"catalogo identifica filtra e consulta prefabs sem abrir como cena",
         [&] {
             auto f = make();
             ProjectBrowser browser;
             browser.setRoot(f.root);
             const auto *entry = browser.find(f.file.lexically_relative(f.root));
             require(entry && entry->kind == ResourceKind::Prefab && !opensScene(entry->kind) &&
                         browser.details(*entry).objects == 3 &&
                         browser.visible("Pedras.prefab", ResourceFilter::Prefabs).size() == 1 &&
                         browser.visible("Pedras.prefab", ResourceFilter::Scenes).empty(),
                     "Catalogo confundiu recurso e cena.");
         }},
        {"atualizacao segue origem apenas na instancia solicitada",
         [&] {
             auto f = make();
             f.prefab.objects[1].scale = {2, 2, 2};
             f.update(f.first);
             require(near(object(f.scene, f.child(f.first)).scale, {2, 2, 2}) &&
                         near(object(f.scene, f.child(f.second)).scale, {1, 1, 1}),
                     "Atualizacao atravessou instancias.");
         }},
        {"ajustes locais de transformacao modelo colisao e nome sobrevivem",
         [&] {
             auto f = make();
             auto &o = object(f.scene, f.child(f.first));
             o.position.x = 8;
             o.name = "Local";
             o.modelEnabled = false;
             o.boxCollider.fitModel = false;
             o.boxCollider.size = {2, 3, 4};
             f.prefab.objects[1].name = "Novo";
             f.prefab.objects[1].position.x = 12;
             f.prefab.objects[1].collision = false;
             f.update(f.first);
             const auto &result = object(f.scene, f.child(f.first));
             require(result.position.x == 8 && result.name == "Local" && !result.modelEnabled &&
                         result.collision && near(result.boxCollider.size, {2, 3, 4}),
                     "Ajuste foi perdido.");
         }},
        {"pequenas rotacoes locais sobrevivem a atualizar salvar reabrir e restaurar", [&] {
             for (const float degrees : {.01f, .05f, .1f, -.1f}) {
                 auto f = make();
                 const auto id = f.child(f.first);
                 const auto rotation = QuaternionFromAxisAngle({0, 1, 0}, degrees * DEG2RAD);
                 object(f.scene, id).rotation = rotation;
                 const auto file = f.root / "Local.scene.json";
                 f.scene.save(file);
                 f.scene = SceneDocument::load(file);
                 f.update(f.first);
                 require(sameRotation(object(f.scene, id).rotation, rotation),
                         "Atualizar descartou pequena rotacao local persistida.");
                 f.update(f.first, false);
                 require(sameRotation(object(f.scene, id).rotation, f.prefab.objects[1].rotation),
                         "Restaurar origem nao removeu rotacao explicitamente.");
             }
         }},
        {"filho com pequena rotacao local permanece quando removido na origem", [&] {
             auto f = make();
             const auto id = f.child(f.first);
             const auto rotation = QuaternionFromAxisAngle({0, 1, 0}, .1f * DEG2RAD);
             object(f.scene, id).rotation = rotation;
             f.prefab.objects.erase(f.prefab.objects.begin() + 1);
             f.update(f.first);
             require(sameRotation(object(f.scene, id).rotation, rotation) && object(f.scene, id).local,
                     "Origem removida apagou filho com rotacao local.");
         }},
        {"quaternions equivalentes e ruido numerico nao criam ajustes falsos", [&] {
             auto f = make();
             const auto id = f.child(f.first);
             const auto equivalent = QuaternionScale(f.prefab.objects[1].rotation, -1);
             object(f.scene, id).rotation = equivalent;
             f.prefab.objects[1].rotation = QuaternionFromAxisAngle({0, 1, 0}, .1f * DEG2RAD);
             f.update(f.first);
             require(sameRotation(object(f.scene, id).rotation, f.prefab.objects[1].rotation) &&
                         sameRotation({0, 0, 0, 1}, {0, .000001f, 0, 1}),
                     "Sinal ou ruido numerico bloqueou a rotacao da origem.");
             object(f.scene, id).rotation = QuaternionScale(f.prefab.objects[1].rotation, -1);
             f.prefab.objects.erase(f.prefab.objects.begin() + 1);
             f.update(f.first);
             require(fails([&] { SceneGraph(f.scene).index(id); }),
                     "Quaternion equivalente preservou indevidamente no removido.");
         }},
        {"resumo de ajustes distingue propriedades adicoes exclusoes e posicionamento da raiz", [&] {
             auto f = make();
             const auto child = f.child(f.first), deleted = f.child(f.first, 2);
             object(f.scene, f.first).position = {8, 3, 2};
             object(f.scene, f.first).rotation = QuaternionFromAxisAngle({0, 1, 0}, .7f);
             object(f.scene, f.first).scale = {2, 2, 2};
             require(prefabOverrides(f.scene, f.first, child).modified == 0,
                     "Posicionamento da raiz contado como override.");
             object(f.scene, child).rotation = QuaternionFromAxisAngle({0, 1, 0}, .01f * DEG2RAD);
             object(f.scene, child).modelEnabled = false;
             deleteObjects(f.scene, {deleted});
             SceneObject added;
             added.id = newSceneId();
             added.name = "Local";
             added.parent = f.first;
             added.group = true;
             added.local = true;
             f.scene.objects.push_back(added);
             const auto summary = prefabOverrides(f.scene, f.first, child);
             require(summary.modified == 1 && summary.added == 1 && summary.removed == 1 &&
                         summary.properties == std::vector<std::string>{"Rotacao", "Modelo"} &&
                         prefabOverrides(f.scene, f.first, added.id).properties ==
                             std::vector<std::string>{"Objeto adicionado localmente"},
                     "Resumo nao corresponde aos ajustes locais reais.");
             f.update(f.first, false);
             const auto restored = prefabOverrides(f.scene, f.first);
             require(restored.modified == 0 && restored.added == 0 && restored.removed == 0,
                     "Restaurar deixou ajustes no resumo.");
         }},
        {"mudancas locais nao bloqueiam outras propriedades da origem",
         [&] {
             auto f = make();
             object(f.scene, f.child(f.first)).name = "Local";
             object(f.scene, f.child(f.first)).position.x = 7;
             f.prefab.objects[1].scale = {3, 2, 1};
             f.update(f.first);
             require(object(f.scene, f.child(f.first)).name == "Local" &&
                         object(f.scene, f.child(f.first)).position.x == 7 &&
                         near(object(f.scene, f.child(f.first)).scale, {3, 2, 1}),
                     "Override tomou o objeto inteiro.");
         }},
        {"restaurar remove ajustes mas mantem posicionamento da raiz",
         [&] {
             auto f = make();
             auto &rootObject = object(f.scene, f.first);
             rootObject.position = {9, 2, 3};
             rootObject.scale = {2, 2, 2};
             object(f.scene, f.child(f.first)).name = "Local";
             object(f.scene, f.child(f.first)).scale = {8, 8, 8};
             f.update(f.first, false);
             require(near(object(f.scene, f.first).position, {9, 2, 3}) &&
                         near(object(f.scene, f.first).scale, {2, 2, 2}) &&
                         object(f.scene, f.child(f.first)).name == f.prefab.objects[1].name &&
                         near(object(f.scene, f.child(f.first)).scale, {1, 1, 1}),
                     "Restauracao perdeu posicao ou manteve override.");
         }},
        {"exclusao local sobrevive e restaurar recria mesmo ID",
         [&] {
             auto f = make();
             const auto child = f.child(f.first);
             deleteObjects(f.scene, {child});
             f.update(f.first);
             require(fails([&] { SceneGraph(f.scene).index(child); }),
                     "Atualizar ressuscitou exclusao local.");
             f.update(f.first, false);
             require(object(f.scene, child).collision, "Restaurar nao recuperou ID.");
         }},
        {"novos objetos da origem chegam com vinculos estaveis",
         [&] {
             auto f = make();
             auto node = f.prefab.objects[1];
             node.id = newSceneId();
             f.prefab.objects.push_back(node);
             f.update(f.first);
             const auto id = f.scene.prefabs[0].bindings.back().object;
             const auto count = f.scene.objects.size();
             f.update(f.first);
             require(f.scene.objects.size() == count && f.scene.prefabs[0].bindings.back().object == id,
                     "Atualizacao repetida duplicou nos.");
         }},
        {"origem removida apaga no inalterado e preserva no editado como local",
         [&] {
             auto f = make();
             const auto a = f.child(f.first), b = f.child(f.second);
             object(f.scene, b).name = "Especial";
             f.prefab.objects.erase(f.prefab.objects.begin() + 1);
             f.update(f.first);
             f.update(f.second);
             require(fails([&] { SceneGraph(f.scene).index(a); }) && object(f.scene, b).name == "Especial" &&
                         f.scene.prefabs[1].bindings.size() == 2,
                     "Remocao perdeu override ou manteve no sem edicao.");
         }},
        {"adicoes locais sobrevivem preservar e sao retiradas ao restaurar",
         [&] {
             auto f = make();
             auto o = f.prefab.objects[1];
             o.id = newSceneId();
             o.parent = f.first;
             o.local = true;
             f.scene.objects.push_back(o);
             const auto id = o.id;
             f.update(f.first);
             require(object(f.scene, id).parent == f.first, "Adicao local perdida.");
             f.update(f.first, false);
             require(fails([&] { SceneGraph(f.scene).index(id); }), "Restaurar manteve adicao local.");
         }},
        {"pai removido necessario para adicao local vira grupo preservado",
         [&] {
             auto f = make();
             const auto parent = f.child(f.first);
             auto o = object(f.scene, parent);
             o.id = newSceneId();
             o.parent = parent;
             f.scene.objects.push_back(o);
             f.prefab.objects.erase(f.prefab.objects.begin() + 1);
             f.update(f.first);
             require(object(f.scene, parent).group && object(f.scene, o.id).parent == parent,
                     "Pai necessario nao preservado.");
         }},
        {"troca local de pai dentro da instancia permanece",
         [&] {
             auto f = make();
             const auto a = f.child(f.first), b = f.child(f.first, 2);
             reparentObjects(f.scene, {b}, a, true);
             f.update(f.first);
             require(object(f.scene, b).parent == a, "Parentesco local perdido.");
         }},
        {"retirar objeto do conjunto e aninhar instancias exige desvincular",
         [&] {
             auto f = make();
             const auto before = f.scene.objects.size();
             require(fails([&] { reparentObjects(f.scene, {f.child(f.first)}, "", true); }) &&
                         fails([&] { reparentObjects(f.scene, {f.second}, f.first, true); }) &&
                         f.scene.objects.size() == before,
                     "Vinculo incoerente aceito.");
         }},
        {"bloqueio de descendente impede atualizar sem alteracao parcial",
         [&] {
             auto f = make();
             object(f.scene, f.child(f.first)).editorLocked = true;
             f.prefab.objects[2].name = "Novo";
             require(fails([&] { f.update(f.first); }) && object(f.scene, f.child(f.first, 2)).name != "Novo",
                     "Atualizacao atravessou bloqueio.");
         }},
        {"cena salva v4 conserva base vinculos e overrides apos reabrir",
         [&] {
             auto f = make();
             const auto id = f.child(f.first);
             object(f.scene, id).name = "Meu";
             const auto file = f.root / "scene.json";
             f.scene.save(file);
             f.scene = SceneDocument::load(file);
             f.prefab.objects[1].scale = {2, 2, 2};
             f.update(f.first);
             nlohmann::json j;
             std::ifstream(file) >> j;
             require(j["version"] == 4 && f.scene.prefabs.size() == 2 && object(f.scene, id).name == "Meu" &&
                         near(object(f.scene, id).scale, {2, 2, 2}),
                     "Base ou ajustes nao persistiram.");
         }},
        {"duplicar conjunto copia vinculo e excluir raiz limpa metadados",
         [&] {
             auto f = make();
             const auto copy = duplicateObjects(f.scene, {f.first}).front();
             require(f.scene.prefabs.size() == 3 && prefabFor(f.scene, copy), "Copia perdeu vinculo.");
             deleteObjects(f.scene, {copy});
             require(f.scene.prefabs.size() == 2, "Excluir deixou vinculo orfao.");
         }},
        {"duplicar somente filho cria objeto independente",
         [&] {
             auto f = make();
             const auto copy = duplicateObjects(f.scene, {f.child(f.first)}).front();
             require(f.scene.prefabs.size() == 2 && prefabFor(f.scene, copy),
                     "Copia interna nao pertence a subarvore.");
             reparentObjects(f.scene, {copy}, "", true);
             require(!prefabFor(f.scene, copy), "Copia parcial virou vinculo indevido.");
         }},
        {"desvincular preserva todos os objetos e permite reparentear",
         [&] {
             auto f = make();
             const auto count = f.scene.objects.size();
             const auto child = f.child(f.first);
             detachPrefab(f.scene, f.first);
             reparentObjects(f.scene, {child}, "", true);
             require(f.scene.objects.size() == count && !prefabFor(f.scene, child) &&
                         f.scene.prefabs.size() == 1,
                     "Desvincular perdeu objetos ou manteve restricao.");
         }},
        {"publicar preserva IDs e inclui adicoes locais sem duplicar na atualizacao",
         [&] {
             auto f = make();
             auto extra = object(f.scene, f.child(f.first));
             extra.id = newSceneId();
             extra.parent = f.first;
             f.scene.objects.push_back(extra);
             PrefabInstance link;
             const auto source = prefabFromInstance(f.scene, f.first, &link);
             require(source.objects.size() == 4 && link.bindings.back().object == extra.id &&
                         source.objects[0].id == f.prefab.objects[0].id,
                     "Publicacao perdeu IDs.");
             link.revision = publishPrefabFile(f.root, f.file, source, fileRevision(f.file)).hash;
             f.scene.prefabs[0] = link;
             f.prefab = loadPrefab(f.file);
             const auto before = f.scene.objects.size();
             f.update(f.first);
             require(f.scene.objects.size() == before, "Publicar duplicou adicao local.");
         }},
        {"publicacao com revisao antiga recusa substituir origem",
         [&] {
             auto f = make();
             const auto revision = fileRevision(f.file);
             auto changed = f.prefab;
             changed.objects[1].name = "Remoto";
             publishPrefabFile(f.root, f.file, changed, revision);
             const auto bytes = text(f.file);
             require(fails([&] { publishPrefabFile(f.root, f.file, f.prefab, revision); }) &&
                         text(f.file) == bytes,
                     "Revisao antiga sobrescreveu origem.");
         }},
        {"falha de copia preserva origem e remove recursos da tentativa",
         [&] {
             auto f = make();
             const auto bytes = text(f.file);
             auto invalid = f.prefab;
             invalid.assets[0].file = fs::absolute("missing-prefab.glb");
             const auto before =
                 std::distance(fs::directory_iterator(f.file.parent_path()), fs::directory_iterator{});
             require(fails([&] { publishPrefabFile(f.root, f.file, invalid, fileRevision(f.file)); }) &&
                         text(f.file) == bytes &&
                         std::distance(fs::directory_iterator(f.file.parent_path()),
                                       fs::directory_iterator{}) == before,
                     "Falha deixou residuos ou alterou origem.");
         }},
        {"prefab ausente nao impede abrir testar e desvincular cena salva",
         [&] {
             auto f = make();
             const auto file = f.root / "scene.json";
             f.scene.save(file);
             fs::remove(f.file);
             auto scene = SceneDocument::load(file);
             require(sceneCollisions(scene).solids.size() == 4, "Cena depende do recurso de autoria.");
             detachPrefab(scene, f.first);
             scene.validate();
         }},
        {"recurso diferente no mesmo caminho nao substitui instancia",
         [&] {
             auto f = make();
             f.prefab.prefabId = newSceneId();
             require(fails([&] { f.update(f.first); }) && f.scene.prefabs.size() == 2,
                     "ID de recurso trocado aceito.");
         }},
        {"ciclo na origem ou base duplicada e rejeitado",
         [&] {
             auto f = make();
             f.prefab.objects[1].parent = f.prefab.objects[1].id;
             require(fails([&] { f.update(f.first); }), "Ciclo aceito.");
             f.scene.prefabs[0].bindings.push_back(f.scene.prefabs[0].bindings[1]);
             require(fails([&] { f.scene.validate(); }), "Vinculo duplicado aceito.");
         }},
        {"exportacao expande objetos e remove dependencia de prefabs",
         [&] {
             auto f = make();
             ProjectDocument p;
             p.file = f.root / "Project.engine.json";
             p.startScene = f.root / "scene.json";
             f.scene.save(p.startScene);
             p.save();
             const auto runtime = f.root / "runtime.exe";
             {
                 std::ofstream out(runtime);
                 out << "fixture";
             }
                 prepareRuntimeFixture(runtime);
             exportProject(p, runtime, f.root / "Export");
             const auto exported = SceneDocument::load(f.root / "Export/Data/Inicial.scene.json");
             require(exported.prefabs.empty() && exported.prefabId.empty() &&
                         exported.objects.size() == f.scene.objects.size() &&
                         sceneCollisions(exported).solids.size() == 4,
                     "Exportacao depende de vinculos ou perdeu fisica.");
         }},
        {"conflito de ID de modelo remapeia recurso e base juntos",
         [&] {
             auto f = make();
             auto changed = f.prefab;
             changed.assets[0].bounds.max.y += 1;
             // Different bounds force a new resource ID before a GPU-load validation.
             const auto id = instantiatePrefab(f.scene, changed, f.file, {0, 0, 4});
             require(f.scene.assets.size() == 2 &&
                         object(f.scene, prefabFor(f.scene, id)->bindings[1].object).asset !=
                             f.prefab.assets[0].id,
                     "ID conflitante foi reutilizado.");
             const auto resolved = object(f.scene, prefabFor(f.scene, id)->bindings[1].object).asset;
             for (int round = 0; round < 3; ++round)
                 updatePrefab(f.scene, id, changed, true, modelFileHash(f.file));
             require(f.scene.assets.size() == 2 &&
                         object(f.scene, prefabFor(f.scene, id)->bindings[1].object).asset == resolved,
                     "Atualizacoes repetidas duplicaram o recurso remapeado.");
         }},
        {"metadados invalidos nao sobrescrevem cena anterior",
         [&] {
             auto f = make();
             const auto file = f.root / "scene.json";
             f.scene.save(file);
             const auto before = text(file);
             f.scene.prefabs[0].revision = "";
             require(fails([&] { f.scene.save(file); }) && text(file) == before,
                     "Cena anterior foi alterada.");
         }},
        {"prefab rejeita destino fora da biblioteca e sobrescrita de cena",
         [&] {
             auto f = make();
             require(fails([&] { publishPrefabFile(f.root, f.root / "scene.json", f.prefab, {}); }) &&
                         fails([&] { validateSceneDestination(f.file, f.scene); }),
                     "Destino reservado foi aceito.");
         }},
        {"reimportacao Blender preserva instancias locais e vinculos",
         [&] {
             auto f = make();
             SceneDocument incoming;
             const auto merged = f.scene.reimport(incoming);
             require(merged.prefabs.size() == 2 && merged.objects.size() == f.scene.objects.size(),
                     "Reimportacao perdeu instancia local.");
         }},
        {"template sem raiz identidade ou com instancias e recusado", [&] {
             auto f = make();
             f.prefab.objects[0].position.x = 1;
             require(fails([&] { f.prefab.validate(); }), "Raiz movida aceita.");
             auto nested = f.scene;
             nested.prefabId = "nested";
             require(fails([&] { nested.validate(); }), "Prefab aninhado aceito.");
         }}};
    int failed = 0;
    for (const auto &test : cases)
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failed;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-prefabs-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de prefabs passaram.\n";
    return failed ? 1 : 0;
}
