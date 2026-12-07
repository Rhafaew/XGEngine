#include "RuntimeFixture.hpp"
#include "AudioFixture.hpp"
#include "TravelFixture.hpp"
#include "editor/SceneFiles.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneConnections.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneTravel.hpp"
#include "raymath.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *m) {
  if (!ok)
    throw std::runtime_error(m);
}
template <class F> bool fails(F f) {
  try {
    f();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
SceneObject &object(SceneDocument &s, const std::string &id) {
  return s.objects[SceneGraph(s).index(id)];
}
BehaviorAction &destination(SceneDocument &s, const std::string &id) {
  return object(s, id).behavior->rules[0].actions[0];
}
BehaviorAction goTo(const fs::path &p, const std::string &entry = {}) {
  return {BehaviorActionType::ChangeScene, {}, p, entry};
}
void write(const fs::path &p, const std::string &text) {
  std::ofstream out(p);
  out << text;
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-travel-" + newSceneId());
  fs::create_directories(root);
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"v14 preserva destino ponto e ajustes sem alterar v13",
       [&] {
         auto f = makeTravelFixture(root / "format");
         object(f.a, "praia-entry").entryOverride = true;
         f.a.save(f.beach);
         auto d = SceneDocument::load(f.beach);
         require(nlohmann::json::parse(d.serialize(f.beach))["version"] == 14 &&
                     object(d, "praia-entry").entryOverride &&
                     destination(d, "praia-portal").scene == f.forest,
                 "Persistencia incorreta.");
         SceneDocument old;
         SceneObject o;
         o.id = "old";
         o.name = "old";
         o.behavior.emplace();
         old.objects.push_back(o);
         require(nlohmann::json::parse(old.serialize(f.beach))["version"] == 13,
                 "Migrou cena sem conexoes.");
       }},
      {"v13 rejeita transicao e ponto futuros",
       [&] {
         auto f = makeTravelFixture(root / "old");
         auto j = nlohmann::json::parse(f.a.serialize(f.beach));
         j["version"] = 13;
         write(f.beach, j.dump());
         require(fails([&] { SceneDocument::load(f.beach); }),
                 "Aceitou dados futuros.");
       }},
      {"ponto e componente removivel com override",
       [&] {
         auto f = makeTravelFixture(root / "component");
         removeComponent(f.a, "praia-entry", ComponentType::EntryPoint);
         require(!object(f.a, "praia-entry").entryPoint &&
                     object(f.a, "praia-entry").entryOverride,
                 "Remocao falhou.");
         addComponent(f.a, "praia-entry", ComponentType::EntryPoint);
         require(object(f.a, "praia-entry").entryPoint, "Adicao falhou.");
       }},
      {"entrada usa hierarquia posicao e direcao mundiais",
       [&] {
         auto f = makeTravelFixture(root / "pose");
         SceneObject parent;
         parent.id = "parent";
         parent.name = "Pai";
         parent.group = true;
         parent.position = {5, 0, 2};
         parent.rotation = QuaternionFromAxisAngle({0, 1, 0}, PI / 2);
         f.a.objects.push_back(parent);
         auto &o = object(f.a, "praia-entry");
         o.parent = "parent";
         o.position = {0, 0, 2};
         const auto arrival = sceneArrival(f.a, o.id);
         require(Vector3Distance(arrival.position, {7, 0, 2}) < .001f &&
                     std::abs(arrival.yaw + PI / 2) < .001f,
                 "Entrada ignorou pai.");
       }},
      {"entrada ausente e direcao vertical geram erro",
       [&] {
         auto f = makeTravelFixture(root / "entry-error");
         require(fails([&] { sceneArrival(f.a, "missing"); }),
                 "Aceitou ausente.");
         object(f.a, "praia-entry").rotation =
             QuaternionFromAxisAngle({1, 0, 0}, PI / 2);
         require(fails([&] { sceneArrival(f.a, "praia-entry"); }),
                 "Aceitou direcao vertical.");
       }},
      {"inicio padrao usa spawn sem depender de ponto",
       [&] {
         auto f = makeTravelFixture(root / "default");
         f.a.spawn = {3, 1, -2};
         require(Vector3Distance(sceneArrival(f.a, {}).position, f.a.spawn) <
                     .001f,
                 "Inicio padrao incorreto.");
       }},
      {"ciclo Praia Floresta Praia e descoberto uma vez",
       [&] {
         auto f = makeTravelFixture(root / "cycle");
         const auto scenes =
             connectedScenes(f.a, f.beach, f.project.file.parent_path());
         require(scenes.size() == 2, "Ciclo duplicou cenas.");
       }},
      {"destino apagado e ponto removido bloqueiam conexoes",
       [&] {
         auto f = makeTravelFixture(root / "broken");
         object(f.b, "forest-entry").entryPoint = false;
         f.b.save(f.forest);
         require(fails([&] {
                   connectedScenes(f.a, f.beach, f.project.file.parent_path());
                 }),
                 "Ignorou ponto removido.");
         fs::remove(f.forest);
         require(fails([&] {
                   connectedScenes(f.a, f.beach, f.project.file.parent_path());
                 }),
                 "Ignorou arquivo ausente.");
       }},
      {"regra desativada nao obriga destino incompleto",
       [&] {
         auto f = makeTravelFixture(root / "disabled");
         fs::remove(f.forest);
         object(f.a, "praia-portal").behavior->rules[0].enabled = false;
         require(connectedScenes(f.a, f.beach, f.project.file.parent_path())
                         .size() == 1,
                 "Rascunho bloqueou fluxo.");
       }},
      {"destino fora da raiz e prefab sao rejeitados",
       [&] {
         auto f = makeTravelFixture(root / "scope");
         destination(f.a, "praia-portal").scene = root / "outside.scene.json";
         require(fails([&] {
                   connectedScenes(f.a, f.beach, f.project.file.parent_path());
                 }),
                 "Aceitou fora do projeto.");
         auto p = makePrefab(f.b, {f.b.objects.front().id}, "Prefab");
         p.save(f.forest);
         destination(f.a, "praia-portal").scene = f.forest;
         require(fails([&] {
                   connectedScenes(f.a, f.beach, f.project.file.parent_path());
                 }),
                 "Aceitou prefab como cena.");
       }},
      {"limite de 64 cenas interrompe cadeia excessiva",
       [&] {
         const auto folder = root / "limit";
         fs::create_directories(folder);
         for (int i = 0; i < 65; ++i) {
           SceneDocument s;
           auto o = travelPortal(
               "portal", {},
               folder / (std::to_string((i + 1) % 65) + ".scene.json"), {});
           s.objects.push_back(o);
           s.save(folder / (std::to_string(i) + ".scene.json"));
         }
         const auto file = folder / "0.scene.json";
         require(fails([&] {
                   connectedScenes(SceneDocument::load(file), file, folder);
                 }),
                 "Aceitou mais de 64 cenas.");
       }},
      {"copia portatil conserva destino resolvido e ID",
       [&] {
         auto f = makeTravelFixture(root / "portable");
         const auto copy =
             f.project.file.parent_path() / "Other/Copia.scene.json";
         savePortableScene(f.a, copy);
         auto d = SceneDocument::load(copy);
         require(destination(d, "praia-portal").scene == f.forest &&
                     destination(d, "praia-portal").entry == "forest-entry",
                 "Copia mudou referencia.");
       }},
      {"renomear arquivo referenciado preserva ambos os arquivos",
       [&] {
         auto f = makeTravelFixture(root / "rename");
         require(
             fails([&] {
               editor::renameSceneFile(f.b, f.forest, "Nome novo", &f.project);
             }) &&
                 fs::is_regular_file(f.forest) &&
                 !fs::exists(f.forest.parent_path() / "Nome novo.scene.json"),
             "Renomear quebrou destino.");
       }},
      {"renomear cena com autorreferencia atualiza seu caminho",
       [&] {
         auto f = makeTravelFixture(root / "self-rename");
         object(f.b, "forest-portal").behavior.reset();
         f.b.save(f.forest);
         destination(f.a, "praia-portal").scene = f.beach;
         destination(f.a, "praia-portal").entry = "praia-entry";
         const auto path =
             editor::renameSceneFile(f.a, f.beach, "Praia nova", &f.project);
         require(destination(f.a, "praia-portal").scene == path &&
                     fs::is_regular_file(path),
                 "Autorreferencia ficou quebrada.");
       }},
      {"prefab conserva destino externo e ponto sem remapear ID",
       [&] {
         auto f = makeTravelFixture(root / "prefab");
         auto p = makePrefab(f.a, {"praia-portal"}, "Portal");
         const auto file = root / "Portal.prefab.json";
         p.save(file);
         SceneDocument d;
         instantiatePrefab(d, p, file, {});
         const auto it =
             std::find_if(d.objects.begin(), d.objects.end(),
                          [](const auto &o) { return bool(o.behavior); });
         require(it->behavior->rules[0].actions[0].entry == "forest-entry" &&
                     it->behavior->rules[0].actions[0].scene == f.forest,
                 "Prefab remapeou referencia de outra cena.");
       }},
      {"exportacao inclui fechamento e remapeia caminhos portateis",
       [&] {
         auto f = makeTravelFixture(root / "export");
         const auto runtime = root / "runtime.exe";
         write(runtime, "test-runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "package";
         exportProject(f.project, runtime, output);
         const auto p = ProjectDocument::load(output / "game.json");
         const auto scenes = connectedScenes(SceneDocument::load(p.startScene),
                                             p.startScene, output);
         require(scenes.size() == 2, "Pacote perdeu segunda cena.");
         for (const auto &entry : scenes) {
           require(pathInside(entry.first, output),
                   "Destino externo no pacote.");
           for (const auto &a : entry.second.assets)
             require(pathInside(a.file, output) && fs::is_regular_file(a.file),
                     "Modelo externo no pacote.");
         }
       }},
      {"exportacao falha antes de criar pacote por destino ausente",
       [&] {
         auto f = makeTravelFixture(root / "export-error");
         fs::remove(f.forest);
         const auto runtime = root / "runtime.exe";
         write(runtime, "test-runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "bad-package";
         require(fails([&] { exportProject(f.project, runtime, output); }) &&
                     !fs::exists(output),
                 "Criou pacote quebrado.");
       }},
      {"exportacao valida recursos da segunda cena antes de publicar",
       [&] {
         auto f = makeTravelFixture(root / "bad-model");
         const auto invalid = root / "invalid.glb";
         write(invalid, "bad");
         f.b.assets.front().file = invalid;
         f.b.save(f.forest);
         const auto runtime = root / "runtime.exe";
         write(runtime, "test-runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "bad-model-package";
         require(fails([&] { exportProject(f.project, runtime, output); }) &&
                     !fs::exists(output),
                 "Ignorou recurso invalido na segunda cena.");
       }},
      {"viagem ida e volta usa entrada e conserva camera volume",
       [&] {
         auto f = makeTravelFixture(root / "journey");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         s.update(.01f, {}, {}, 2, true);
         s.audioVolume(.37f);
         const auto camera = s.cameraState();
         require(travel.go(s, goTo(f.forest, "forest-entry"), false),
                 "Ida falhou.");
         require(Vector3Distance(s.position(), {0, 0, 4}) < .02f &&
                     s.cameraState().thirdPerson == camera.thirdPerson &&
                     s.cameraState().distance == camera.distance &&
                     std::abs(s.audioVolume() - .37f) < .001f,
                 "Perdeu ponto ou preferencias.");
         require(travel.go(s, goTo(f.beach, "praia-entry"), false) &&
                     s.renderDocument().name == "Praia",
                 "Volta falhou.");
       }},
      {"mecanismos e luzes ficam na memoria da cena durante visita",
       [&] {
         auto f = makeTravelFixture(root / "memory");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         auto v = s.visit();
         object(f.a, "lamp").behavior->rules = {
             {true,
              BehaviorEvent::Interact,
              BehaviorCondition::Always,
              {{BehaviorActionType::StateOn, {}}}}};
         object(f.a, "lamp").behavior->interactable = true;
         v.behaviors.reset(f.a);
         v.behaviors.dispatch(f.a, "lamp", BehaviorEvent::Interact);
         v.lights["lamp"] = true;
         const auto arrival = sceneArrival(f.a, {});
         s.reset(f.a, sceneCollisions(f.a), &arrival, &v);
         f.a.save(f.beach);
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         require(travel.go(s, goTo(f.forest), false) &&
                     travel.go(s, goTo(f.beach), false),
                 "Ciclo falhou.");
         require(s.behaviors().state("lamp") &&
                     s.renderDocument()
                         .objects[SceneGraph(f.a).index("lamp")]
                         .pointLight->enabled,
                 "Mecanismo reiniciou no retorno.");
       }},
      {"falha durante viagem preserva posicao cena e volume",
       [&] {
         auto f = makeTravelFixture(root / "failure");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         s.audioVolume(.42f);
         const auto pos = s.position();
         const auto path = travel.current();
         fs::remove(f.forest);
         require(!travel.go(s, goTo(f.forest), false) &&
                     s.renderDocument().name == "Praia" &&
                     Vector3Distance(pos, s.position()) < .001f &&
                     travel.current() == path &&
                     std::abs(s.audioVolume() - .42f) < .001f &&
                     !travel.error().empty(),
                 "Falha descartou cena atual.");
       }},
      {"E solicita viagem e mostra carregamento antes de trocar",
       [&] {
         auto f = makeTravelFixture(root / "queue");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         s.update(.01f, {}, {}, 0, false, true);
         require(!travel.process(s, false) && travel.loading() &&
                     s.renderDocument().name == "Praia",
                 "Nao preservou quadro de carregamento.");
         require(travel.process(s, false) && !travel.loading() &&
                     s.renderDocument().name == "Floresta",
                 "Nao concluiu viagem pendente.");
       }},
      {"falha nao consome execucao unica e permite nova tentativa",
       [&] {
         auto f = makeTravelFixture(root / "retry");
         object(f.a, "praia-portal").behavior->once = true;
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         fs::remove(f.forest);
         s.update(.01f, {}, {}, 0, false, true);
         travel.process(s, false);
         require(!travel.process(s, false), "Destino removido carregou.");
         f.b.save(f.forest);
         s.update(.01f, {}, {}, 0, false, true);
         travel.process(s, false);
         require(travel.process(s, false), "Uma falha consumiu o mecanismo.");
       }},
      {"corpo fisico nao pode levar o jogador para outra cena",
       [&] {
         auto f = makeTravelFixture(root / "actor");
         auto &b = *object(f.a, "praia-portal").behavior;
         b.playerOnly = false;
         BehaviorRuntime run;
         run.reset(f.a);
         int calls = 0;
         require(!run.dispatch(f.a, "praia-portal", BehaviorEvent::Interact,
                               "crate", {},
                               [&](const auto &) {
                                 ++calls;
                                 return true;
                               }) &&
                     calls == 0,
                 "Objeto transportou o jogador.");
       }},
      {"chegada dentro de gatilho nao cria viagem infinita",
       [&] {
         auto f = makeTravelFixture(root / "bounce");
         auto &portal = object(f.b, "forest-portal");
         portal.collision = true;
         portal.boxCollider.fitModel = false;
         portal.boxCollider.sensor = true;
         portal.boxCollider.size = {4, 4, 8};
         portal.behavior->interactable = false;
         portal.behavior->rules[0].event = BehaviorEvent::Enter;
         f.b.save(f.forest);
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         require(travel.go(s, goTo(f.forest), false), "Ida falhou.");
         for (int i = 0; i < 120; ++i) {
           s.update(1.f / 60, {});
           travel.process(s, false);
         }
         require(s.renderDocument().name == "Floresta" && !travel.loading(),
                 "Reentrada gerou ciclo automatico.");
       }},
      {"loops parados nao reiniciam ao voltar para a cena",
       [&] {
         auto f = makeTravelFixture(root / "audio");
         const auto wav = root / "loop.wav";
         writeAudioFixture(wav);
         auto &o = object(f.a, "lamp");
         o.audioSource.emplace();
         o.audioSource->file = wav;
         o.audioSource->autoPlay = true;
         f.a.save(f.beach);
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         auto v = s.visit();
         v.loops["lamp"] = false;
         const auto arrival = sceneArrival(f.a, {});
         s.reset(f.a, sceneCollisions(f.a), &arrival, &v);
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         require(travel.go(s, goTo(f.forest), false) &&
                     travel.go(s, goTo(f.beach), false) && s.audioVoices() == 0,
                 "Loop parado foi reativado.");
       }},
      {"reiniciar sessao descarta memoria das visitas", [&] {
         auto f = makeTravelFixture(root / "restart");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         travel.go(s, goTo(f.forest), false);
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         s.reset(f.a, sceneCollisions(f.a));
         require(!travel.loading() && s.renderDocument().name == "Praia" &&
                     !s.behaviors().state("lamp"),
                 "Reiniciar conservou viagem.");
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++errors;
      std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
    }
  std::cout << cases.size() - errors << '/' << cases.size()
            << " verificacoes de transicoes passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-travel-", 0) == 0)
    fs::remove_all(root);
  return errors ? 1 : 0;
}
