#include "engine/SceneGraph.hpp"
#include "engine/ProjectDocument.hpp"
#include "editor/TransformTools.hpp"
#include <nlohmann/json.hpp>
#include "raymath.h"
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace engine;
using namespace editor;
namespace {
void require(bool value, const char *message) {
    if (!value)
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
bool near(Matrix a, Matrix b) {
    const auto x = MatrixToFloatV(a), y = MatrixToFloatV(b);
    for (int i = 0; i < 16; ++i)
        if (std::abs(x.v[i] - y.v[i]) > .0005f)
            return false;
    return true;
}
SceneDocument fixture() {
    SceneDocument s;
    s.assets.push_back({"box", fs::absolute("box.glb"), {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}});
    SceneObject p;
    p.id = "p";
    p.name = "Pai";
    p.group = true;
    p.position = {3, 0, 0};
    SceneObject a;
    a.id = "a";
    a.name = "Filho";
    a.asset = "box";
    a.position = {1, .5f, 0};
    a.parent = "p";
    a.collision = true;
    SceneObject b = a;
    b.id = "b";
    b.name = "Outro";
    b.parent.clear();
    b.position = {-2, .5f, 0};
    s.objects = {p, a, b};
    s.validate();
    return s;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-hierarchy-" + newSceneId());
    fs::create_directories(root);
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"matriz mundial compoe translacao rotacao e escala dos pais",
         [] {
             auto s = fixture();
             s.objects[0].rotation = QuaternionFromEuler(0, PI / 2, 0);
             s.objects[0].scale = {2, 2, 2};
             const SceneGraph g(s);
             const auto w = g.world("a");
             require(Vector3Distance({w.m12, w.m13, w.m14}, {3, 1, -2}) < .001f && g.depth(1) == 1,
                     "Composicao incorreta.");
         }},
        {"pais fora de ordem e varios niveis produzem as mesmas matrizes",
         [] {
             auto s = fixture();
             s.objects[2].parent = "a";
             const auto expected =
                 MatrixMultiply(MatrixMultiply(objectMatrix(s.objects[2]), objectMatrix(s.objects[1])),
                                objectMatrix(s.objects[0]));
             std::reverse(s.objects.begin(), s.objects.end());
             s.validate();
             require(near(SceneGraph(s).world("b"), expected), "Ordem do arquivo alterou hierarquia.");
         }},
        {"ciclo pai inexistente proprio pai e ID repetido sao rejeitados",
         [] {
             for (int variant = 0; variant < 4; ++variant) {
                 auto s = fixture();
                 if (variant == 0)
                     s.objects[0].parent = "a";
                 if (variant == 1)
                     s.objects[1].parent = "ausente";
                 if (variant == 2)
                     s.objects[1].parent = "a";
                 if (variant == 3)
                     s.objects[2].id = "a";
                 require(fails([&] { s.validate(); }), "Hierarquia invalida aceita.");
             }
         }},
        {"profundidade excessiva e escala mundial singular sao rejeitadas",
         [] {
             auto s = fixture();
             s.objects.clear();
             for (int n = 0; n < 131; ++n) {
                 SceneObject o;
                 o.id = std::to_string(n);
                 o.group = true;
                 if (n)
                     o.parent = std::to_string(n - 1);
                 s.objects.push_back(o);
             }
             require(fails([&] { s.validate(); }), "Profundidade sem limite.");
             s = fixture();
             s.objects[0].scale = {.001f, .001f, .001f};
             s.objects[1].scale = {.001f, .001f, .001f};
             require(fails([&] { s.validate(); }), "Escala acumulada singular aceita.");
         }},
        {"grupos nao exigem malha mas nao podem ter colisao ou recurso",
         [] {
             auto s = fixture();
             s.objects[0].collision = true;
             require(fails([&] { s.validate(); }), "Grupo com colisao aceito.");
             s.objects[0].collision = false;
             s.objects[0].asset = "box";
             require(fails([&] { s.validate(); }), "Grupo com malha aceito.");
         }},
        {"troca de pai mantendo mundo preserva malha e descendentes",
         [] {
             auto s = fixture();
             s.objects[0].rotation = QuaternionFromEuler(0, .4f, 0);
             s.objects[0].scale = {2, 2, 2};
             const auto before = SceneGraph(s).world("b");
             reparentObjects(s, {"b"}, "p", true);
             require(s.objects[2].parent == "p" && s.objects[2].parentOverride &&
                         near(SceneGraph(s).world("b"), before),
                     "Troca moveu objeto.");
             reparentObjects(s, {"b"}, "", true);
             require(s.objects[2].parent.empty() && near(SceneGraph(s).world("b"), before),
                     "Remover pai moveu objeto.");
         }},
        {"troca sem manter mundo preserva exatamente os valores locais",
         [] {
             auto s = fixture();
             const auto original = s.objects[2];
             reparentObjects(s, {"b"}, "p", false);
             require(sameTransform(original, s.objects[2]) &&
                         std::abs(SceneGraph(s).world("b").m12 - 1) < .001f,
                     "Valores locais mudaram.");
         }},
        {"reparentar lote com ciclo ou cisalhamento nao altera parcialmente",
         [] {
             auto s = fixture();
             const auto old = SceneGraph(s).world("a");
             require(fails([&] { reparentObjects(s, {"p", "b"}, "a", true); }) &&
                         s.objects[2].parent.empty() && near(SceneGraph(s).world("a"), old),
                     "Ciclo alterou parte do lote.");
             s.objects[0].scale = {2, 1, 1};
             s.objects[0].rotation = QuaternionFromEuler(0, .6f, 0);
             require(fails([&] { reparentObjects(s, {"b"}, "p", true); }) && s.objects[2].parent.empty(),
                     "Cisalhamento foi aproximado.");
         }},
        {"agrupar e desagrupar preserva mundo e cria no sem malha",
         [] {
             auto s = fixture();
             const auto a = SceneGraph(s).world("a"), b = SceneGraph(s).world("b");
             const auto id = groupObjects(s, {"a", "b"}, "Construção");
             require(s.objects.size() == 4 && s.objects.back().group && s.objects.back().asset.empty() &&
                         near(SceneGraph(s).world("a"), a) && near(SceneGraph(s).world("b"), b),
                     "Agrupar alterou mundo.");
             const auto children = ungroupObject(s, id);
             require(children.size() == 2 && s.objects.size() == 3 && near(SceneGraph(s).world("a"), a) &&
                         near(SceneGraph(s).world("b"), b),
                     "Desagrupar perdeu filhos.");
         }},
        {"agrupar filhos do mesmo pai mantem esse pai e permite grupo vazio",
         [] {
             auto s = fixture();
             reparentObjects(s, {"b"}, "p", true);
             const auto before = SceneGraph(s).world("a");
             const auto id = groupObjects(s, {"a", "b"});
             require(s.objects.back().parent == "p" && near(SceneGraph(s).world("a"), before),
                     "Grupo saiu do pai comum.");
             SceneDocument empty;
             SceneObject node;
             node.id = "empty";
             node.group = true;
             empty.objects.push_back(node);
             empty.validate();
             require(SceneGraph(empty).bounds(0).max.x > 0 && sceneCollisions(empty).solids.empty(),
                     "Grupo vazio invalido.");
             (void)id;
         }},
        {"selecionar pai e filho aplica transformacao uma unica vez",
         [] {
             auto s = fixture();
             const auto before = SceneGraph(s).world("a");
             auto m = selectionMatrix(s, {"p", "a"}, false);
             m.m12 += 2;
             TransformDrag d;
             d.begin(s, std::vector<std::string>{"p", "a"}, false);
             d.apply(s, m, TransformMode::Move);
             require(std::abs(SceneGraph(s).world("a").m12 - before.m12 - 2) < .001f &&
                         s.objects[1].position.x == 1 && d.finish(s, false),
                     "Filho moveu duas vezes.");
         }},
        {"girar e escalar pai move filhos sem alterar transformacoes locais",
         [] {
             auto s = fixture();
             const auto local = s.objects[1];
             TransformDrag d;
             d.begin(s, "p");
             auto p = s.objects[0];
             p.rotation = QuaternionFromEuler(0, PI / 2, 0);
             d.apply(s, objectMatrix(p), TransformMode::Rotate);
             d.finish(s, false);
             require(sameTransform(local, s.objects[1]) && std::abs(SceneGraph(s).world("a").m14 + 1) < .001f,
                     "Rotacao nao propagou.");
             auto matrix = selectionMatrix(s, {"p"}, false);
             SceneObject pivot;
             MatrixDecompose(matrix, &pivot.position, &pivot.rotation, &pivot.scale);
             pivot.scale = {2, 2, 2};
             d.begin(s, "p");
             d.apply(s, objectMatrix(pivot), TransformMode::Scale);
             require(sameTransform(local, s.objects[1]) && std::abs(SceneGraph(s).world("a").m14 + 2) < .001f,
                     "Escala nao propagou.");
         }},
        {"transformar filho no mundo converte para local do pai",
         [] {
             auto s = fixture();
             s.objects[0].rotation = QuaternionFromEuler(0, PI / 2, 0);
             s.objects[0].scale = {2, 2, 2};
             auto m = selectionMatrix(s, {"a"}, false);
             const auto before = SceneGraph(s).world("a");
             m.m12 += 4;
             TransformDrag d;
             d.begin(s, "a");
             d.apply(s, m, TransformMode::Move);
             require(std::abs(SceneGraph(s).world("a").m12 - before.m12 - 4) < .001f &&
                         std::abs(s.objects[1].position.z - 2) < .001f,
                     "Deslocamento mundial virou local incorreto.");
         }},
        {"cancelar gesto no pai restaura toda a subarvore",
         [] {
             auto s = fixture();
             const auto before = SceneGraph(s).world("a");
             auto m = selectionMatrix(s, {"p"}, false);
             m.m13 += 4;
             TransformDrag d;
             d.begin(s, "p");
             d.apply(s, m, TransformMode::Move);
             require(!d.finish(s, true) && near(SceneGraph(s).world("a"), before), "Cancelamento parcial.");
         }},
        {"bloqueios herdados e descendentes protegidos impedem alteracao indireta",
         [] {
             auto s = fixture();
             s.objects[1].editorLocked = true;
             require(!selectionEditable(s, {"p"}) && fails([&] { groupObjects(s, {"p"}); }) && fails([&] {
                 duplicateObjects(s, {"p"});
             }) && fails([&] { deleteObjects(s, {"p"}); }),
                     "Pai alterou filho bloqueado.");
             s.objects[1].editorLocked = false;
             s.objects[0].editorHidden = true;
             require(SceneGraph(s).hidden(1) && !selectionEditable(s, {"a"}) &&
                         sceneCollisions(s).solids.size() == 2,
                     "Herdanca afetou runtime.");
         }},
        {"duplicar subarvore remapeia pais e desloca raiz uma unica vez",
         [] {
             auto s = fixture();
             const auto old = SceneGraph(s).world("a");
             const auto copies = duplicateObjects(s, {"p", "a"});
             require(s.objects.size() == 5 && copies.size() == 2 && s.objects[4].parent == copies[0] &&
                         std::abs(SceneGraph(s).world(copies[1]).m12 - old.m12 - 1) < .001f,
                     "Duplicacao perdeu estrutura ou duplicou deslocamento.");
         }},
        {"excluir subarvore nao deixa orfaos nem reaparece na reimportacao",
         [] {
             auto s = fixture();
             const auto incoming = s;
             deleteObjects(s, {"p", "a"});
             require(s.objects.size() == 1 && s.deleted.size() == 2 &&
                         s.reimport(incoming).objects.size() == 1,
                     "Exclusao deixou descendentes.");
         }},
        {"caixas mundiais incluem escala nao uniforme e rotacao dos ancestrais",
         [] {
             auto s = fixture();
             s.objects[0].scale = {3, 1, 2};
             s.objects[1].rotation = QuaternionFromEuler(0, .7f, .2f);
             const auto g = SceneGraph(s);
             const auto expected = matrixBounds(g.world("a"), s.assets[0].bounds);
             const auto collision = sceneCollisions(s);
             require(Vector3Distance(expected.min, collision.solids[0].bounds.min) < .001f &&
                         Vector3Distance(expected.max, collision.solids[0].bounds.max) < .001f,
                     "Colisao nao segue matriz de renderizacao.");
             SceneObject result;
             require(!decomposeTransform(g.world("a"), result), "Cisalhamento tratado como TRS.");
         }},
        {"edicao mundial impossivel preserva valores locais sem aproximacao",
         [] {
             auto s = fixture();
             s.objects[0].scale = {2, 1, 1};
             const auto before = s.objects[1];
             const auto world = SceneGraph(s).world("a");
             auto rotated = MatrixMultiply(world, QuaternionToMatrix(QuaternionFromEuler(0, .7f, 0)));
             require(fails([&] { setWorldMatrix(s, "a", rotated); }) && sameTransform(before, s.objects[1]),
                     "Cisalhamento substituiu local.");
             s = fixture();
             s.objects[1].scale = {.001f, .001f, .001f};
             const auto parent = s.objects[0];
             require(fails([&] { setWorldMatrix(s, "p", MatrixScale(.001f, .001f, .001f)); }) &&
                         sameTransform(parent, s.objects[0]),
                     "Edicao mundial invalidou descendente.");
         }},
        {"cena atual salva pais grupos flags e objetos planos",
         [&] {
             auto s = fixture();
             s.objects[1].parentOverride = true;
             s.objects[0].editorLocked = true;
             const auto file = root / "Arvore.scene.json";
             s.save(file);
             const auto loaded = SceneDocument::load(file);
             std::ifstream input(file);
             nlohmann::json data;
             input >> data;
             require(data.at("version") == 3 && loaded.objects[1].parent == "p" && loaded.objects[0].group &&
                         SceneGraph(loaded).locked(1) &&
                         near(SceneGraph(loaded).world("a"), SceneGraph(s).world("a")),
                     "Roundtrip v3 perdeu hierarquia.");
             auto flat = s;
             flat.objects.erase(flat.objects.begin());
             flat.objects[0].parent.clear();
             flat.objects[0].parentOverride = false;
             flat.save(root / "Antiga.scene.json");
             require(SceneDocument::load(root / "Antiga.scene.json").objects.size() == 2,
                     "Cena plana perdeu compatibilidade.");
         }},
        {"reimportacao preserva parentesco local e transforma pai removido em no vazio", [] {
             auto s = fixture();
             s.objects[1].parentOverride = true;
             const auto original = SceneGraph(s).world("a");
             auto incoming = s;
             incoming.objects[1].parent.clear();
             incoming.objects[1].parentOverride = false;
             incoming.objects[1].position.x = 20;
             incoming.objects.erase(incoming.objects.begin());
             const auto result = s.reimport(incoming);
             const auto g = SceneGraph(result);
             require(result.objects[g.index("p")].group && result.objects[g.index("p")].local &&
                         near(g.world("a"), original),
                     "Remocao da origem deslocou filho local.");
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
                root.filename().u8string().rfind("engine-hierarchy-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de hierarquia passaram.\n";
    return failed ? 1 : 0;
}
