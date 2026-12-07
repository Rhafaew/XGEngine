#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/ProjectDocument.hpp"
#include "editor/TransformTools.hpp"
#include <nlohmann/json.hpp>
#include "raymath.h"
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
namespace fs = std::filesystem;
using namespace engine;
using Json = nlohmann::json;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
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
SceneDocument fixture() {
    SceneDocument s;
    s.assets.push_back({"box", fs::absolute("cube.glb"), {{-1, 0, -1}, {1, 2, 1}}});
    SceneObject o;
    o.id = "object";
    o.name = "Objeto";
    o.asset = "box";
    o.collision = true;
    s.objects.push_back(o);
    s.validate();
    return s;
}
Json read(const fs::path &file) {
    std::ifstream in(file);
    Json j;
    in >> j;
    return j;
}
void write(const fs::path &file, const Json &j) {
    std::ofstream out(file);
    out << j.dump(2);
}
Json legacy(int version) {
    Json object{{"id", "object"},           {"name", "Antigo"},
                {"asset", "box"},           {"position", {2, 0, 0}},
                {"rotation", {0, 0, 0, 1}}, {"scale", {1, 1, 1}},
                {"collision", true},        {"editor", {{"hidden", true}}}};
    Json j{{"version", version},
           {"name", "Antiga"},
           {"spawn", {0, 0, 4}},
           {"background", {1, 2, 3}},
           {"assets", {{{"id", "box"}, {"file", "cube.glb"}, {"min", {-1, 0, -1}}, {"max", {1, 2, 1}}}}},
           {"objects", {object}}};
    if (version == 2) {
        auto group = object;
        group["id"] = "parent";
        group["asset"] = "";
        group["collision"] = false;
        group["group"] = true;
        group["position"] = {3, 0, 0};
        j["objects"][0]["parent"] = "parent";
        j["objects"].push_back(group);
    }
    return j;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-components-" + newSceneId());
    fs::create_directories(root);
    const auto file = root / "Componentes.scene.json";
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"catalogo distingue transformacao obrigatoria e componentes opcionais",
         [] {
             const auto &c = componentCatalog();
             auto s = fixture();
             require(c.size() == 9 && !c[4].required && c[0].required && !c[1].required && !c[2].required && !c[3].required &&
                         hasComponent(s.objects[0], ComponentType::Transform),
                     "Catalogo incorreto.");
         }},
        {"transformacao nao pode ser removida e componentes nao se duplicam",
         [] {
             auto s = fixture();
             const auto before = s.objects[0];
             require(fails([&] { removeComponent(s, "object", ComponentType::Transform); }) &&
                         fails([&] { addComponent(s, "object", ComponentType::Model, "box"); }) &&
                         fails([&] { addComponent(s, "object", ComponentType::BoxCollider); }) &&
                         s.objects[0].asset == before.asset && s.objects[0].collision,
                     "Operacao invalida alterou dados.");
         }},
        {"objeto vazio recebe caixa independente sem exigir modelo",
         [] {
             auto s = fixture();
             s.objects[0].asset.clear();
             s.objects[0].collision = false;
             s.objects[0].group = true;
             addComponent(s, "object", ComponentType::BoxCollider);
             require(!s.objects[0].group && !s.objects[0].boxCollider.fitModel &&
                         sceneCollisions(s).solids.size() == 1,
                     "Caixa sem modelo nao funciona.");
         }},
        {"grupo recebe modelo sem perder filhos ou transformacao",
         [] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.asset.clear();
             o.collision = false;
             o.group = true;
             o.position.x = 4;
             auto child = fixture().objects[0];
             child.id = "child";
             child.parent = "object";
             s.objects.push_back(child);
             addComponent(s, "object", ComponentType::Model, "box");
             require(!s.objects[0].group && s.objects[1].parent == "object" &&
                         SceneGraph(s).world("child").m12 == 4,
                     "Adicionar modelo perdeu hierarquia.");
         }},
        {"caixa ajustada depende do modelo mesmo quando desativada",
         [] {
             auto s = fixture();
             s.objects[0].boxCollider.enabled = false;
             require(fails([&] { removeComponent(s, "object", ComponentType::Model); }) &&
                         s.objects[0].asset == "box",
                     "Remocao criou dependencia invalida.");
         }},
        {"caixa manual sobrevive a remocao do modelo",
         [] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.boxCollider.fitModel = false;
             o.boxCollider.center = {2, 1, 0};
             o.boxCollider.size = {4, 2, 3};
             const auto before = sceneCollisions(s).solids[0].bounds;
             removeComponent(s, "object", ComponentType::Model);
             const auto after = sceneCollisions(s).solids[0].bounds;
             require(s.objects[0].asset.empty() && !s.objects[0].group && near(before.min, after.min) &&
                         near(before.max, after.max),
                     "Remover modelo alterou colisao independente.");
         }},
        {"remover ultima parte retorna no vazio com mesma identidade",
         [] {
             auto s = fixture();
             removeComponent(s, "object", ComponentType::BoxCollider);
             removeComponent(s, "object", ComponentType::Model);
             require(s.objects[0].id == "object" && s.objects[0].group && s.objects[0].assetOverride &&
                         s.objects[0].collisionOverride && !localEditorBounds(s, s.objects[0]),
                     "No vazio invalido.");
         }},
        {"recurso ausente e objeto protegido recusam edicao atomicamente",
         [] {
             auto s = fixture();
             removeComponent(s, "object", ComponentType::BoxCollider);
             removeComponent(s, "object", ComponentType::Model);
             require(fails([&] { addComponent(s, "object", ComponentType::Model, "ausente"); }) &&
                         s.objects[0].group,
                     "Recurso inexistente aceito.");
             s.objects[0].editorLocked = true;
             require(fails([&] { addComponent(s, "object", ComponentType::BoxCollider); }),
                     "Bloqueio ignorado.");
         }},
        {"bloqueio herdado e descendente protegido impedem alterar componentes",
         [] {
             auto s = fixture();
             auto child = s.objects[0];
             child.id = "child";
             child.parent = "object";
             child.editorLocked = true;
             s.objects.push_back(child);
             require(fails([&] { removeComponent(s, "object", ComponentType::BoxCollider); }) &&
                         fails([&] { removeComponent(s, "child", ComponentType::BoxCollider); }),
                     "Subarvore protegida alterada.");
         }},
        {"dimensoes negativas nulas e NaN e centro infinito sao rejeitados",
         [] {
             for (int n = 0; n < 4; ++n) {
                 auto s = fixture();
                 auto &b = s.objects[0].boxCollider;
                 b.fitModel = false;
                 if (n == 0)
                     b.size.x = -1;
                 if (n == 1)
                     b.size.y = 0;
                 if (n == 2)
                     b.size.z = std::numeric_limits<float>::quiet_NaN();
                 if (n == 3)
                     b.center.x = std::numeric_limits<float>::infinity();
                 require(fails([&] { s.validate(); }), "Caixa invalida aceita.");
             }
         }},
        {"dependencia invalida e rejeitada tambem em componente desativado",
         [] {
             auto s = fixture();
             s.objects[0].asset.clear();
             s.objects[0].boxCollider.enabled = false;
             require(fails([&] { s.validate(); }), "Caixa ajustada sem modelo aceita.");
         }},
        {"colisao manual usa centro dimensoes e matriz mundial dos pais",
         [] {
             auto s = fixture();
             auto parent = s.objects[0];
             parent.id = "p";
             parent.asset.clear();
             parent.collision = false;
             parent.group = true;
             parent.position = {4, 1, 0};
             parent.rotation = QuaternionFromEuler(0, .7f, 0);
             parent.scale = {2, 1, 3};
             s.objects.push_back(parent);
             auto &o = s.objects[0];
             o.parent = "p";
             o.boxCollider.fitModel = false;
             o.boxCollider.center = {1, 2, 0};
             o.boxCollider.size = {2, 3, 1};
             const auto expected = matrixBounds(SceneGraph(s).world("object"), *localColliderBounds(s, o));
             const auto actual = sceneCollisions(s).solids[0].bounds;
             require(near(expected.min, actual.min) && near(expected.max, actual.max),
                     "Matriz de colisao divergiu.");
         }},
        {"modelo desativado mantem colisao e colisao desativada mantem modelo",
         [] {
             auto s = fixture();
             s.objects[0].modelEnabled = false;
             require(sceneCollisions(s).solids.size() == 1 && localEditorBounds(s, s.objects[0]).has_value(),
                     "Desativar modelo removeu caixa.");
             s.objects[0].modelEnabled = true;
             s.objects[0].boxCollider.enabled = false;
             require(sceneCollisions(s).solids.empty() && localEditorBounds(s, s.objects[0]).has_value(),
                     "Desativar caixa removeu modelo.");
         }},
        {"todos desativados preservam dados mas nao criam volume ativo",
         [] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.modelEnabled = false;
             o.boxCollider.enabled = false;
             require(!localEditorBounds(s, o) && sceneCollisions(s).solids.empty() && o.asset == "box" &&
                         o.collision,
                     "Desativar descartou componente.");
         }},
        {"caixas independentes servem de apoio para ferramentas do editor",
         [] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.asset.clear();
             o.boxCollider.fitModel = false;
             o.boxCollider.size = {5, 2, 5};
             o.position.y = 1;
             auto moving = fixture().objects[0];
             moving.id = "moving";
             moving.position.y = 5;
             s.objects.push_back(moving);
             editor::dropSelectionToGround(s, {"moving"});
             require(std::abs(s.objects[1].position.y - 2) < .001f, "Apoio ignorou caixa independente.");
         }},
        {"duplicacao preserva componentes e propriedades por instancia",
         [] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.boxCollider.fitModel = false;
             o.boxCollider.center = {1, 2, 3};
             o.boxCollider.size = {2, 4, 6};
             o.modelEnabled = false;
             const auto ids = editor::duplicateObjects(s, {"object"});
             const auto &copy = s.objects[SceneGraph(s).index(ids[0])];
             require(!copy.modelEnabled && near(copy.boxCollider.center, {1, 2, 3}) &&
                         near(copy.boxCollider.size, {2, 4, 6}),
                     "Duplicacao perdeu propriedades.");
         }},
        {"formato v3 grava componentes uma vez e reabre flags e medidas",
         [&] {
             auto s = fixture();
             auto &o = s.objects[0];
             o.boxCollider.fitModel = false;
             o.boxCollider.enabled = false;
             o.boxCollider.center = {1, 2, 3};
             o.boxCollider.size = {2, 4, 6};
             o.modelEnabled = false;
             s.save(file);
             const auto j = read(file);
             const auto loaded = SceneDocument::load(file);
             require(j["version"] == 3 && !j["objects"][0].contains("position") &&
                         !j["objects"][0].contains("asset") && j["objects"][0]["components"].size() == 3 &&
                         !loaded.objects[0].modelEnabled && !loaded.objects[0].boxCollider.enabled &&
                         near(loaded.objects[0].boxCollider.center, {1, 2, 3}) &&
                         near(loaded.objects[0].boxCollider.size, {2, 4, 6}),
                     "Roundtrip perdeu componentes.");
         }},
        {"migracao v1 preserva aparencia colisao flags e arquivo original",
         [&] {
             write(file, legacy(1));
             const auto original = read(file);
             const auto loaded = SceneDocument::load(file);
             require(loaded.objects[0].modelEnabled && loaded.objects[0].collision &&
                         loaded.objects[0].boxCollider.fitModel && loaded.objects[0].editorHidden &&
                         read(file) == original,
                     "Migracao alterou origem ou comportamento.");
             loaded.save(root / "Migrada.scene.json");
             require(read(root / "Migrada.scene.json")["version"] == 3 && read(file) == original,
                     "Salvar migracao tocou origem.");
         }},
        {"migracao v2 preserva hierarquia e transformacao mundial",
         [&] {
             write(file, legacy(2));
             auto loaded = SceneDocument::load(file);
             require(SceneGraph(loaded).world("object").m12 == 5 && loaded.objects[1].group,
                     "Migracao perdeu pai.");
             loaded.save(file);
             loaded = SceneDocument::load(file);
             require(SceneGraph(loaded).world("object").m12 == 5 && loaded.objects[0].boxCollider.fitModel,
                     "Roundtrip v2 para v3 divergiu.");
         }},
        {"componentes futuros transformacao ausente e tipos invalidos recusam leitura",
         [&] {
             auto s = fixture();
             s.save(file);
             const auto valid = read(file);
             for (int n = 0; n < 5; ++n) {
                 auto j = valid;
                 if (n == 0)
                     j["objects"][0]["components"]["future"] = Json::object();
                 if (n == 1)
                     j["objects"][0]["components"].erase("transform");
                 if (n == 2)
                     j["objects"][0]["components"]["model"]["enabled"] = "yes";
                 if (n == 3)
                     j["version"] = 99;
                 if (n == 4)
                     j["objects"][0]["components"]["model"]["asset"] = "";
                 write(file, j);
                 require(fails([&] { SceneDocument::load(file); }) && read(file) == j,
                         "Dados desconhecidos foram descartados.");
             }
         }},
        {"reimportacao preserva configuracoes locais de modelo e caixa",
         [] {
             const auto incoming = fixture();
             auto s = incoming;
             auto &o = s.objects[0];
             o.modelEnabled = false;
             o.assetOverride = true;
             o.boxCollider.fitModel = false;
             o.boxCollider.center = {3, 2, 1};
             o.boxCollider.size = {4, 3, 2};
             o.collisionOverride = true;
             const auto merged = s.reimport(incoming);
             const auto &result = merged.objects[0];
             require(!result.modelEnabled && !result.boxCollider.fitModel &&
                         near(result.boxCollider.center, {3, 2, 1}) &&
                         near(result.boxCollider.size, {4, 3, 2}),
                     "Reimportacao perdeu edicao local.");
         }},
        {"remocoes locais de componentes sobrevivem a reimportacao",
         [] {
             const auto incoming = fixture();
             auto s = incoming;
             removeComponent(s, "object", ComponentType::BoxCollider);
             removeComponent(s, "object", ComponentType::Model);
             const auto merged = s.reimport(incoming);
             require(merged.objects[0].group && merged.objects[0].asset.empty() &&
                         !merged.objects[0].collision,
                     "Reimportacao ressuscitou componentes removidos.");
         }},
        {"sem override componentes seguem a origem reimportada",
         [] {
             auto s = fixture();
             auto incoming = s;
             incoming.objects[0].collision = false;
             incoming.objects[0].modelEnabled = false;
             const auto merged = s.reimport(incoming);
             require(!merged.objects[0].collision && !merged.objects[0].modelEnabled,
                     "Origem deixou de atualizar componente.");
         }},
        {"nenhum componente opcional e exigido para persistir no com filhos", [&] {
             auto s = fixture();
             removeComponent(s, "object", ComponentType::BoxCollider);
             removeComponent(s, "object", ComponentType::Model);
             s.save(file);
             require(read(file)["objects"][0]["components"].size() == 1 &&
                         SceneDocument::load(file).objects[0].group,
                     "No vazio nao persistiu.");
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
                root.filename().u8string().rfind("engine-components-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de componentes passaram.\n";
    return failed ? 1 : 0;
}
