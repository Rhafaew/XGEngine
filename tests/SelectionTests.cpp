#include "editor/TransformTools.hpp"
#include "editor/SceneEdits.hpp"
#include "engine/ProjectDocument.hpp"
#include "raymath.h"
#include "engine/Performance.hpp"
#include <chrono>
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace editor;
namespace {
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
bool near(float a, float b) { return std::abs(a - b) < .0002f; }
template <class F> bool fails(F action) {
    try {
        action();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
engine::SceneDocument fixture() {
    engine::SceneDocument scene;
    scene.assets.push_back({"box", fs::absolute("cube.glb"), {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}});
    for (int n = 0; n < 4; ++n) {
        engine::SceneObject o;
        o.id = std::to_string(n);
        o.name = "Objeto " + o.id;
        o.asset = "box";
        o.position = {float(n) * 2, 3, 0};
        o.collision = true;
        scene.objects.push_back(o);
    }
    return scene;
}
engine::SceneObject pivot(const engine::SceneDocument &scene, const std::vector<std::string> &ids,
                          bool local = false) {
    engine::SceneObject p;
    MatrixDecompose(selectionMatrix(scene, ids, local), &p.position, &p.rotation, &p.scale);
    return p;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-selection-" + engine::newSceneId());
    fs::create_directories(root);
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"F3-T10 memoria de 64 edicoes e restauro de pintura", [] {
            auto scene=fixture();
            scene.terrain=engine::SceneTerrain::flat(128,1);
            SceneEdits edits;
            ObjectSelection selection;
            const auto initial=engine::residentMemoryBytes();
            const auto start=std::chrono::steady_clock::now();
            for (int i=0;i<64;++i) {
                edits.record(scene);
                scene.objects[0].position.y+=1;
                if (i==32) scene.terrain->colors[3].x=.125f;
            }
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::cout<<"F3-T10 history64_ms="<<ms<<" resident_delta_bytes="
                     <<(double(engine::residentMemoryBytes())-double(initial))<<"\n";
            for (int i=63;i>=0;--i) {
                require(edits.restore(false,scene,selection,[](const auto&){}),"Undo ausente");
                require(scene.objects[0].position.y==3+i && (scene.terrain->colors[3].x==.125f)==(i>32),"Undo perdeu terreno ou objeto");
            }
            for (int i=0;i<64;++i)
                require(edits.restore(true,scene,selection,[](const auto&){}),"Redo ausente");
            require(scene.terrain->colors[3].x==.125f && scene.objects[0].position.y==67,"Redo incorreto");
        }},
        {"T28 desfazer rejeitado preserva cena selecao e ambas as pilhas", [] {
            auto scene = fixture();
            SceneEdits edits;
            ObjectSelection selected;
            selected.setOnly("1");
            edits.apply(ObjectAction::Lock, scene, selected);
            edits.apply(ObjectAction::Hide, scene, selected);
            const auto accept = [](const auto &) {};
            edits.restore(false, scene, selected, accept);
            require(fails([&] {
                edits.restore(false, scene, selected, [](const auto &) { throw std::runtime_error("Rejeitado"); });
            }), "Preparacao deveria falhar.");
            require(edits.undoCount() == 1 && edits.redoCount() == 1 && selected.active() == "1" &&
                    scene.objects[1].editorLocked && !scene.objects[1].editorHidden, "Falha consumiu estado.");
            require(!edits.apply(ObjectAction::Lock, scene, selected) &&
                    fails([&] { edits.apply(ObjectAction::Delete, scene, selected); }) &&
                    edits.restore(true, scene, selected, accept) && scene.objects[1].editorHidden,
                    "Comando recusado ou sem mudanca perdeu refazer.");
        }},
        {"clique simples Ctrl alternancia ativo e vazio",
         [] {
             const auto scene = fixture();
             ObjectSelection s;
             s.click(scene, "0", false);
             s.click(scene, "2", true);
             require(s.size() == 2 && s.active() == "2" && s.contains("0"), "Ctrl nao adicionou.");
             s.click(scene, "2", true);
             require(s.size() == 1 && s.active() == "0", "Ctrl nao removeu.");
             s.click(scene, "", true);
             require(s.size() == 1, "Ctrl no vazio limpou.");
             s.click(scene, "", false);
             require(s.size() == 0 && s.active().empty(), "Vazio nao limpou.");
         }},
        {"intervalos para frente e para tras preservam ancora e ativo",
         [] {
             const auto scene = fixture();
             ObjectSelection s;
             s.click(scene, "2", false);
             s.click(scene, "0", false, true);
             require(s.size() == 3 && s.active() == "0", "Intervalo reverso incorreto.");
             s.click(scene, "3", false, true);
             require(s.size() == 2 && s.contains("2") && s.contains("3"), "Ancora mudou com Shift.");
             s.click(scene, "0", true, true);
             require(s.size() == 4 && s.active() == "0", "Ctrl+Shift nao somou intervalo.");
             const std::vector<std::string> visible{"0", "3"};
             s.setOnly("2");
             s.click(scene, "3", false, true, &visible);
             require(s.size() == 1 && s.active() == "3", "Ancora recolhida selecionou linhas invisiveis.");
         }},
        {"selecionar todos ignora ocultos bloqueados e remove IDs inexistentes",
         [] {
             auto scene = fixture();
             scene.objects[0].editorHidden = true;
             scene.objects[1].editorLocked = true;
             ObjectSelection s;
             s.selectAll(scene);
             require(s.size() == 2 && s.contains("2") && s.contains("3"), "Todos selecionou protegidos.");
             scene.objects.pop_back();
             s.prune(scene);
             require(s.size() == 1 && s.active() == "2", "Selecao manteve ID removido.");
             s.set({"2", "2", ""});
             require(s.size() == 1, "IDs repetidos aceitos.");
         }},
        {"pivo usa limites mundiais e eixos locais do ativo",
         [] {
             auto scene = fixture();
             scene.objects[2].rotation = QuaternionFromEuler(0, PI / 2, 0);
             const auto p = pivot(scene, {"0", "2"}, true);
             require(near(p.position.x, 2) && near(p.position.y, 3) && near(p.scale.x, 1) &&
                         Vector3Distance(Vector3RotateByQuaternion({0, 0, 1}, p.rotation), {1, 0, 0}) < .001f,
                     "Pivo ou eixos incorretos.");
         }},
        {"mover conjunto usa origem do gesto sem acumular e fornece um undo",
         [] {
             auto scene = fixture();
             const auto before = scene;
             const std::vector<std::string> ids{"0", "2"};
             auto p = pivot(scene, ids);
             TransformDrag drag;
             drag.begin(scene, ids, false);
             p.position.x += 1;
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Move);
             p.position.x += 1;
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Move);
             require(near(scene.objects[0].position.x, 2) && near(scene.objects[2].position.x, 6) &&
                         sameTransform(scene.objects[1], before.objects[1]),
                     "Movimento acumulou ou alterou nao selecionado.");
             const auto undo = drag.finish(scene, false);
             require(undo && sameTransform(undo->objects[0], before.objects[0]) && !drag.active(),
                     "Undo ausente.");
         }},
        {"rotacao orbita o centro e preserva distancias escalas e orientacoes relativas",
         [] {
             auto scene = fixture();
             const auto before = scene;
             const std::vector<std::string> ids{"0", "2"};
             auto p = pivot(scene, ids);
             p.rotation = QuaternionFromEuler(0, PI / 2, 0);
             TransformDrag drag;
             drag.begin(scene, ids, false);
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Rotate);
             require(near(scene.objects[0].position.x, 2) && near(scene.objects[0].position.z, 2) &&
                         near(scene.objects[2].position.z, -2) &&
                         near(Vector3Distance(scene.objects[0].position, scene.objects[2].position), 4) &&
                         near(scene.objects[0].scale.x, before.objects[0].scale.x),
                     "Rotacao nao preservou conjunto.");
             require(drag.finish(scene, false).has_value(), "Rotacao nao gerou undo.");
         }},
        {"rotacao local e snap sao relativos ao inicio do conjunto",
         [] {
             auto scene = fixture();
             scene.objects[2].rotation = QuaternionFromEuler(.2f, .7f, .1f);
             const std::vector<std::string> ids{"0", "2"};
             const auto original = pivot(scene, ids, true);
             auto p = original;
             p.rotation = QuaternionMultiply(QuaternionFromAxisAngle({0, 1, 0}, 28 * DEG2RAD), p.rotation);
             TransformDrag drag;
             drag.begin(scene, ids, true);
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Rotate, 15);
             const auto expected =
                 Vector3Add(original.position,
                            Vector3RotateByQuaternion(Vector3Subtract(Vector3{0, 3, 0}, original.position),
                                                      QuaternionFromAxisAngle({0, 1, 0}, 30 * DEG2RAD)));
             require(Vector3Distance(scene.objects[0].position, expected) < .001f,
                     "Snap acumulado ou local incorreto.");
         }},
        {"escala por qualquer alca e uniforme sem cisalhar objetos rotacionados",
         [] {
             auto scene = fixture();
             scene.objects[2].scale = {2, 1, 3};
             scene.objects[2].rotation = QuaternionFromEuler(.3f, .7f, .2f);
             const auto before = scene;
             const std::vector<std::string> ids{"0", "2"};
             auto p = pivot(scene, ids);
             p.scale = {1, 2, 1};
             TransformDrag drag;
             drag.begin(scene, ids, false);
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Scale);
             require(near(Vector3Distance(scene.objects[0].position, scene.objects[2].position), 8) &&
                         Vector3Distance(scene.objects[2].scale, {4, 2, 6}) < .001f &&
                         near(scene.objects[2].rotation.y, before.objects[2].rotation.y),
                     "Escala deformou conjunto.");
         }},
        {"cancelamento e retorno ao inicio restauram transformacoes e marcacoes",
         [] {
             auto scene = fixture();
             const auto before = scene;
             const std::vector<std::string> ids{"0", "2"};
             auto p = pivot(scene, ids);
             const auto start = p;
             p.position.z = 8;
             TransformDrag drag;
             drag.begin(scene, ids, false);
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Move);
             require(!drag.finish(scene, true) && sameTransform(scene.objects[0], before.objects[0]) &&
                         !scene.objects[0].transformOverride,
                     "Cancelar nao restaurou.");
             drag.begin(scene, ids, false);
             drag.apply(scene, engine::objectMatrix(p), TransformMode::Move);
             drag.apply(scene, engine::objectMatrix(start), TransformMode::Move);
             require(!drag.finish(scene, false) && !scene.objects[0].transformOverride,
                     "Ida/volta gerou undo.");
         }},
        {"conjunto protegido rejeita transformacao duplicacao e exclusao integralmente",
         [] {
             for (bool hidden : {false, true}) {
                 auto scene = fixture();
                 const std::vector<std::string> ids{"0", "2"};
                 if (hidden)
                     scene.objects[2].editorHidden = true;
                 else
                     scene.objects[2].editorLocked = true;
                 const auto before = scene;
                 require(fails([&] {
                             TransformDrag d;
                             d.begin(scene, ids, false);
                         }) &&
                             fails([&] { duplicateObjects(scene, ids); }) &&
                             fails([&] { deleteObjects(scene, ids); }) &&
                             scene.objects.size() == before.objects.size() &&
                             sameTransform(scene.objects[0], before.objects[0]),
                         "Parte do conjunto protegido foi modificada.");
             }
         }},
        {"limites negativos e IDs repetidos nao deixam transformacao parcial",
         [] {
             auto scene = fixture();
             const auto before = scene;
             const std::vector<std::string> ids{"0", "2"};
             auto p = pivot(scene, ids);
             TransformDrag drag;
             drag.begin(scene, ids, false);
             p.scale = {-1, -1, -1};
             require(fails([&] { drag.apply(scene, engine::objectMatrix(p), TransformMode::Scale); }) &&
                         sameTransform(scene.objects[0], before.objects[0]),
                     "Escala negativa modificou cena.");
             drag.finish(scene, true);
             p = pivot(scene, ids);
             p.position.x = 99999;
             drag.begin(scene, ids, false);
             require(fails([&] { drag.apply(scene, engine::objectMatrix(p), TransformMode::Move); }) &&
                         sameTransform(scene.objects[0], before.objects[0]),
                     "Falha no segundo objeto alterou primeiro.");
             require(!selectionEditable(scene, {"0", "0"}), "ID repetido aceito.");
         }},
        {"duplicacao compartilha recursos e preserva offsets com IDs locais novos",
         [] {
             auto scene = fixture();
             const auto ids = duplicateObjects(scene, {"0", "2"});
             require(ids.size() == 2 && ids[0] != ids[1] && ids[0] != "0" && scene.objects.size() == 6 &&
                         scene.assets.size() == 1 && scene.objects[4].local && scene.objects[5].local &&
                         near(scene.objects[5].position.x - scene.objects[4].position.x, 4),
                     "Duplicacao inconsistente.");
         }},
        {"exclusao registra fontes Blender e nao ressuscita na reimportacao",
         [] {
             auto scene = fixture();
             const auto incoming = scene;
             scene.objects[2].local = true;
             deleteObjects(scene, {"0", "2"});
             const auto reimported = scene.reimport(incoming);
             require(scene.objects.size() == 2 && scene.deleted.size() == 1 && scene.deleted[0] == "0" &&
                         reimported.objects.size() == 3 && reimported.objects[0].id != "0",
                     "Exclusao ou tombstone errado.");
         }},
        {"grade e apoio movem o conjunto preservando posicoes relativas",
         [] {
             auto scene = fixture();
             scene.objects[0].position = {.13f, 5, 0};
             scene.objects[2].position = {4.13f, 7, 0};
             const std::vector<std::string> ids{"0", "2"};
             const auto offset = Vector3Subtract(scene.objects[2].position, scene.objects[0].position);
             require(alignSelectionToGrid(scene, ids, 1) && dropSelectionToGround(scene, ids),
                     "Grade/apoio ignorados.");
             require(
                 near(scene.objects[0].position.y, .5f) &&
                     Vector3Distance(Vector3Subtract(scene.objects[2].position, scene.objects[0].position),
                                     offset) < .001f,
                 "Apoio desmontou conjunto.");
         }},
        {"apoio coletivo prefere superficies reais abaixo de Y zero",
         [] {
             auto scene = fixture();
             scene.objects.resize(3);
             scene.objects[0].position = {0, -2.25f, 0};
             scene.objects[0].scale = {20, .5f, 20};
             scene.objects[0].editorLocked = true;
             scene.objects[1].position = {0, 3, 0};
             scene.objects[2].position = {2, 5, 0};
             require(dropSelectionToGround(scene, {"1", "2"}) && near(scene.objects[1].position.y, -1.5f) &&
                         near(scene.objects[2].position.y, .5f),
                     "Plano virtual prevaleceu sobre apoio real.");
         }},
        {"selecao numerosa mantem IDs unicos e aplica um unico deslocamento",
         [] {
             auto scene = fixture();
             const auto sample = scene.objects[0];
             scene.objects.clear();
             for (int n = 0; n < 1500; ++n) {
                 auto o = sample;
                 o.id = std::to_string(n);
                 o.position.x = float(n);
                 scene.objects.push_back(o);
             }
             ObjectSelection s;
             s.selectAll(scene);
             const auto start = pivot(scene, s.ids());
             auto target = start;
             target.position.z += 3;
             TransformDrag drag;
             drag.begin(scene, s.ids(), false);
             drag.apply(scene, engine::objectMatrix(target), TransformMode::Move);
             require(s.size() == 1500 && scene.objects.back().position.z == 3 &&
                         scene.objects[0].position.z == 3 && drag.finish(scene, false).has_value(),
                     "Selecao numerosa perdeu membros.");
         }},
        {"flags persistem cenas antigas continuam validas e reimportacao preserva autoria",
         [&] {
             auto scene = fixture();
             const auto incoming = scene;
             setObjectFlags(scene, {"0"}, true, true);
             setObjectFlags(scene, {"2"}, false, true);
             const auto file = root / "Flags.scene.json";
             scene.save(file);
             const auto loaded = engine::SceneDocument::load(file);
             require(loaded.objects[0].editorHidden && loaded.objects[2].editorLocked &&
                         loaded.reimport(incoming).objects[0].editorHidden &&
                         loaded.reimport(incoming).objects[2].editorLocked,
                     "Flags perdidas em persistencia/reimportacao.");
             std::ifstream input(file);
             nlohmann::json json;
             input >> json;
             input.close();
             for (auto &object : json["objects"])
                 object.erase("editor");
             {
                 std::ofstream out(file);
                 out << json.dump();
             }
             const auto old = engine::SceneDocument::load(file);
             require(!old.objects[0].editorHidden && !old.objects[2].editorLocked,
                     "Cena antiga mudou comportamento.");
         }},
        {"ocultar e bloquear nao alteram colisoes do runtime e podem ser revertidos", [] {
             auto scene = fixture();
             const auto before = engine::sceneCollisions(scene);
             require(setObjectFlags(scene, {"0", "2"}, true, true) &&
                         setObjectFlags(scene, {"0", "2"}, false, true),
                     "Flags nao aplicadas.");
             const auto after = engine::sceneCollisions(scene);
             require(before.solids.size() == after.solids.size() &&
                         Vector3Distance(before.solids[0].bounds.min, after.solids[0].bounds.min) < .001f,
                     "Autoria mudou colisao do jogo.");
             setObjectFlags(scene, {"0", "2"}, true, false);
             setObjectFlags(scene, {"0", "2"}, false, false);
             require(selectionEditable(scene, {"0", "2"}), "Flags nao foram revertidas.");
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
    require(engine::pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-selection-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de selecao passaram.\n";
    return failed ? 1 : 0;
}
