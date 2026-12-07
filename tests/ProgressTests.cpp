#include "RuntimeFixture.hpp"
#include "AudioFixture.hpp"
#include "CollectibleFixture.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneProgress.hpp"
#include "raymath.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
using namespace engine;
using namespace game;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *m) {
  if (!ok)
    throw std::runtime_error(m);
}
template <class F> bool fails(F fn) {
  try {
    fn();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
SceneObject &object(SceneDocument &s, const std::string &id) {
  return s.objects.at(SceneGraph(s).index(id));
}
void tick(SceneSession &s, bool e = false) {
  s.update(1.f / 60, {}, {}, 0, false, e);
}
BehaviorAction go(const fs::path &file) {
  return {BehaviorActionType::ChangeScene, {}, file, {}};
}
std::string read(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path &p, const std::string &text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
struct Fixture {
  TravelFixture f;
  ProgressContext context;
  SceneSession session;
  SceneTravel travel;
  explicit Fixture(const fs::path &root) : f(makePickupFixture(root)) {
    start();
  }
  void start() {
    context = ProgressContext::create(f.a, f.beach,
                                      f.project.file.parent_path(), &f.project);
    travel.begin(f.a, f.beach, f.project.file.parent_path());
    session.reset(f.a, sceneCollisions(f.a));
    context.bind(session, travel);
  }
  ProjectProgress capture() {
    return captureProgress(context, session, travel);
  }
  ProjectSaveLibrary library(const fs::path &root) const {
    return {root, context.projectId};
  }
};
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-progress-" + newSceneId());
  fs::create_directories(root);
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"F3-T09 porta exige definicao compartilhada e retoma depois de salvar", [&] {
         Fixture f(root / "porta-item");
         auto &door=object(f.f.a,"praia-portal");
         door.behavior->rules[0].requiredItem="chave_porto";
         door.behavior->once=true;
         auto &pickup=object(f.f.a,"pickup");
         pickup.collectible->definition="chave_porto";
         auto second=pickup;
         second.id="chave-reserva";
         second.position.x+=10;
         f.f.a.objects.push_back(second);
         f.f.a.save(f.f.beach);
         f.f.a=SceneDocument::load(f.f.beach);
         f.start();
         auto locked=f.f.a;
         object(locked,"pickup").collectible->definition="outra_chave";
         f.session.reset(locked,sceneCollisions(locked));
         tick(f.session,true);
         tick(f.session,true);
         require(!f.session.takeTravelRequest() && f.session.progress().slots[0] &&
                 f.session.progress().slots[0]->definition=="outra_chave" &&
                 !f.session.behaviors().traces().empty() && f.session.behaviors().traces().back().result=="Item necessario ausente",
                 "Porta nao avaliou corretamente a chave errada.");
         f.start();
         tick(f.session,true);
         auto save=parseProgress(serializeProgress(f.capture(),f.context),f.context);
         require(save.player.slots[0] && save.player.slots[0]->id=="pickup" &&
                 save.player.slots[0]->definition=="chave_porto","Unidade e definicao nao persistiram.");
         f.start();
         restoreProgress(save,f.context,f.session,f.travel,false);
         for(int n=0;n<30;++n) tick(f.session);
         tick(f.session,true);
         auto request=f.session.takeTravelRequest();
         require(request && f.travel.go(f.session,*request,false),"Porta nao abriu apos carregar.");
         require(f.session.progress().slots[0]->id=="pickup","Porta consumiu a unidade.");
         const auto after=parseProgress(serializeProgress(f.capture(),f.context),f.context);
         f.start();
         restoreProgress(after,f.context,f.session,f.travel,false);
         require(f.session.renderDocument().name=="Floresta" &&
                 after.visits.at(f.context.initial).behaviors.snapshot().states.at("praia-portal").used,
                 "Retomada perdeu a passagem ou o uso unico da porta.");
       }},
      {"projeto v2 tem identidade persistente e v1 continua abrindo",
       [&] {
         Fixture f(root / "identity");
         const auto p = ProjectDocument::load(f.f.project.file);
         require(!p.projectId.empty() && p.identity() == f.f.project.identity(),
                 "Identidade nao persistiu.");
         auto j = nlohmann::json::parse(read(p.file));
         j["version"] = 1;
         j.erase("project_id");
         write(p.file, j.dump());
         const auto legacy = ProjectDocument::load(p.file);
         require(legacy.identity().rfind("legacy-", 0) == 0,
                 "Projeto v1 nao abriu.");
         j["project_id"] = "invalid/../id";
         j["version"] = 2;
         write(p.file, j.dump());
         require(fails([&] { ProjectDocument::load(p.file); }),
                 "Aceitou ID como caminho.");
       }},
      {"formato de progresso preserva slots vazios tipos e origem",
       [&] {
         Fixture f(root / "format");
         tick(f.session, true);
         f.session.toggleInventory();
         f.session.inventoryClick({139, 187}, {800, 600});
         f.session.inventoryClick({361, 409}, {800, 600});
         f.session.toggleInventory();
         const auto save = f.capture();
         const auto loaded =
             parseProgress(serializeProgress(save, f.context), f.context);
         require(!loaded.player.slots[0] && loaded.player.slots[15] &&
                     loaded.player.slots[15]->origin == f.context.initial &&
                     loaded.player.slots[15]->kind == ItemKind::Crystal,
                 "Formato alterou slot/origem.");
       }},
      {"carregar restaura posicao velocidade camera volume e inventario",
       [&] {
         Fixture f(root / "player");
         tick(f.session, true);
         MovementInput input;
         input.direction = {1, 0, 1};
         input.sprint = true;
         input.jumpPressed = true;
         f.session.update(.1f, input, {18, -9}, 2, true);
         f.session.audioVolume(.32f);
         const auto saved = f.capture();
         for (int n = 0; n < 10; ++n)
           f.session.update(.05f, input);
         restoreProgress(saved, f.context, f.session, f.travel, false);
         const auto actual = f.session.progress();
         require(Vector3Distance(actual.player.position,
                                 saved.player.player.position) < .0001f &&
                     actual.player.verticalVelocity ==
                         saved.player.player.verticalVelocity &&
                     Vector3Distance(actual.player.horizontalVelocity,
                                     saved.player.player.horizontalVelocity) <
                         .0001f &&
                     actual.camera.yaw == saved.player.camera.yaw &&
                     actual.camera.thirdPerson ==
                         saved.player.camera.thirdPerson &&
                     actual.camera.distance == saved.player.camera.distance &&
                     actual.volume == saved.player.volume && actual.slots[0],
                 "Retomada alterou jogador.");
       }},
      {"save em outra area retoma cena certa sem duplicar IDs iguais",
       [&] {
         Fixture f(root / "areas");
         tick(f.session, true);
         require(f.travel.go(f.session, go(f.f.forest), false),
                 "Viagem falhou.");
         tick(f.session, true);
         const auto saved = f.capture();
         f.start();
         restoreProgress(
             parseProgress(serializeProgress(saved, f.context), f.context),
             f.context, f.session, f.travel, false);
         require(f.session.renderDocument().name == "Floresta" &&
                     f.session.inventory().usedSlots() == 2 &&
                     f.session.inventory().slot(0)->origin !=
                         f.session.inventory().slot(1)->origin,
                 "Retomou area errada ou perdeu itens.");
         require(f.travel.go(f.session, go(f.f.beach), false) &&
                     !f.session.renderDocument()
                          .objects[SceneGraph(f.session.renderDocument())
                                       .index("pickup")]
                          .modelEnabled,
                 "Item reapareceu ao voltar.");
       }},
      {"luzes mecanismos execucao unica e intervalos persistem",
       [&] {
         Fixture f(root / "behavior");
         auto &portal = object(f.f.a, "praia-portal");
         portal.behavior->once = true;
         portal.behavior->cooldown = 4;
         portal.behavior->rules[0].actions = {
             {BehaviorActionType::ToggleLight, "lamp"},
             {BehaviorActionType::StateOn, ""}};
         f.f.a.save(f.f.beach);
         f.start();
         tick(f.session, true);
         tick(f.session, true);
         const auto saved = f.capture();
         require(f.session.behaviors().state("praia-portal"),
                 "Mecanismo nao ativou.");
         f.start();
         restoreProgress(saved, f.context, f.session, f.travel, false);
         tick(f.session, true);
         const auto &doc = f.session.renderDocument();
         require(f.session.behaviors().state("praia-portal") &&
                     doc.objects[SceneGraph(doc).index("lamp")]
                         .pointLight->enabled &&
                     f.session.behaviors()
                         .snapshot()
                         .states.at("praia-portal")
                         .used,
                 "Retomada resetou mecanismo.");
       }},
      {"carregar nao repete evento de entrada do gatilho",
       [&] {
         Fixture f(root / "trigger");
         SceneObject sensor;
         sensor.id = "sensor";
         sensor.name = "Gatilho";
         sensor.collision = true;
         sensor.boxCollider.fitModel = false;
         sensor.boxCollider.sensor = true;
         sensor.boxCollider.size = {4, 4, 4};
         sensor.position = {0, 1, 4};
         sensor.behavior.emplace();
         sensor.behavior->interactable = false;
         sensor.behavior->rules = {
             {true,
              BehaviorEvent::Enter,
              BehaviorCondition::Always,
              {{BehaviorActionType::ToggleLight, "lamp"}}}};
         f.f.a.objects.push_back(sensor);
         f.f.a.save(f.f.beach);
         f.start();
         const auto saved = f.capture();
         require(saved.visits.at(saved.current).lights.at("lamp"),
                 "Entrada nao ativou luz.");
         restoreProgress(saved, f.context, f.session, f.travel, false);
         tick(f.session);
         require(f.session.visit().lights.at("lamp"),
                 "Carregar repetiu ToggleLight da entrada.");
       }},
      {"corpos dinamicos e velocidades sobrevivem viagem e save",
       [&] {
         Fixture f(root / "body");
         SceneObject crate;
         crate.id = "crate";
         crate.name = "Caixa";
         crate.asset = f.f.a.assets.front().id;
         crate.collision = true;
         crate.boxCollider.shape = ColliderShape::OrientedBox;
         crate.position = {5, 3, 0};
         crate.rigidBody.emplace();
         crate.rigidBody->velocity = {1, 0, 0};
         f.f.a.objects.push_back(crate);
         f.f.a.save(f.f.beach);
         f.start();
         for (int n = 0; n < 15; ++n)
           tick(f.session);
         const auto state = *f.session.physics()->bodyState("crate");
         require(f.travel.go(f.session, go(f.f.forest), false),
                 "Viagem falhou.");
         const auto saved = f.capture();
         f.start();
         restoreProgress(saved, f.context, f.session, f.travel, false);
         require(f.travel.go(f.session, go(f.f.beach), false),
                 "Retorno falhou.");
         const auto restored = *f.session.physics()->bodyState("crate");
         require(Vector3Distance(state.position, restored.position) < .001f &&
                     Vector3Distance(state.velocity, restored.velocity) < .001f,
                 "Corpo reiniciou ao revisitar.");
       }},
      {"loop parado permanece parado depois de salvar e carregar",
       [&] {
         Fixture f(root / "loop");
         auto &lamp = object(f.f.a, "lamp");
         lamp.audioSource.emplace();
         lamp.audioSource->looping = true;
         lamp.audioSource->file = root / "loop.wav";
         writeAudioFixture(lamp.audioSource->file);
         object(f.f.a, "praia-portal").behavior->rules[0].actions = {
             {BehaviorActionType::StopSound, "lamp"}};
         f.f.a.save(f.f.beach);
         f.start();
         tick(f.session, true);
         tick(f.session, true);
         const auto saved = f.capture();
         require(f.session.audioVoices() == 0, "Loop nao parou.");
         f.start();
         restoreProgress(saved, f.context, f.session, f.travel, false);
         require(f.session.audioVoices() == 0, "Loop voltou a tocar.");
       }},
      {"partidas novas coexistem e salvar atualiza somente a ativa",
       [&] {
         Fixture f(root / "slots");
         auto library = f.library(root / "library");
         std::string first, second;
         library.save(first, f.capture(), f.context);
         tick(f.session, true);
         library.save(second, f.capture(), f.context);
         require(first != second && library.list(f.context).size() == 2,
                 "Nova partida substituiu outra.");
         const auto previous = read(library.directory() / (first + ".json"));
         library.save(second, f.capture(), f.context);
         require(library.list(f.context).size() == 2 &&
                     read(library.directory() / (first + ".json")) == previous,
                 "Salvar alterou outra partida.");
       }},
      {"corrompido aparece invalido e nao impede carregar outro",
       [&] {
         Fixture f(root / "corrupt");
         auto library = f.library(root / "corrupt-library");
         std::string first, second;
         library.save(first, f.capture(), f.context);
         library.save(second, f.capture(), f.context);
         write(library.directory() / (second + ".json"), "{ quebrado");
         const auto entries = library.list(f.context);
         require(entries.size() == 2 && entries[0].valid && !entries[1].valid &&
                     !entries[1].error.empty(),
                 "Arquivo corrompido nao foi isolado.");
         library.load(first, f.context);
         require(fails([&] { library.load(second, f.context); }),
                 "Carregou arquivo corrompido.");
       }},
      {"versao antiga ou futura e diagnosticada sem substituir sessao",
       [&] {
         Fixture f(root / "version");
         tick(f.session, true);
         const auto before = f.session.progress();
         auto j =
             nlohmann::json::parse(serializeProgress(f.capture(), f.context));
         for (int version : {0, 2, 99}) {
           j["version"] = version;
           require(fails([&] {
                     const auto saved = parseProgress(j.dump(), f.context);
                     restoreProgress(saved, f.context, f.session, f.travel,
                                     false);
                   }),
                   "Aceitou versao incompativel.");
         }
         require(f.session.inventory().usedSlots() == 1 &&
                     Vector3Distance(before.player.position,
                                     f.session.position()) < .0001f,
                 "Falha alterou sessao.");
       }},
      {"mudanca no projeto rejeita save sem modificar arquivo",
       [&] {
         Fixture f(root / "changed");
         auto library = f.library(root / "changed-library");
         std::string id;
         library.save(id, f.capture(), f.context);
         const auto file = library.directory() / (id + ".json");
         const auto bytes = read(file);
         object(f.f.a, "pickup").collectible->name = "Outro nome";
         f.f.a.save(f.f.beach);
         f.start();
         require(fails([&] { library.load(id, f.context); }) &&
                     read(file) == bytes,
                 "Migrou save de forma destrutiva.");
       }},
      {"bibliotecas por projeto nao misturam partidas",
       [&] {
         Fixture a(root / "project-a"), b(root / "project-b");
         auto first = a.library(root / "shared"),
              second = b.library(root / "shared");
         std::string id;
         first.save(id, a.capture(), a.context);
         require(first.directory() != second.directory() &&
                     second.list(b.context).empty(),
                 "Projetos compartilharam saves.");
         require(fails([&] {
                   parseProgress(serializeProgress(a.capture(), a.context),
                                 b.context);
                 }),
                 "Aceitou save de outro projeto.");
       }},
      {"exclusao remove somente o slot inclusive se corrompido",
       [&] {
         Fixture f(root / "delete");
         auto library = f.library(root / "delete-library");
         std::string first, second;
         library.save(first, f.capture(), f.context);
         library.save(second, f.capture(), f.context);
         write(library.directory() / (second + ".json"), "bad");
         library.remove(second);
         require(library.list(f.context).size() == 1 &&
                     library.load(first, f.context).current ==
                         f.context.initial,
                 "Exclusao atingiu outra partida.");
         require(fails([&] { library.remove("../../outro"); }) &&
                     fails([&] { library.remove(first + "/../x"); }),
                 "Aceitou caminho como ID.");
       }},
      {"novo jogo e salvar copia preservam partidas anteriores",
       [&] {
         Fixture f(root / "new");
         SceneProgress progress;
         progress.initialize(f.context, root / "new-library", f.session,
                             f.travel);
         tick(f.session, true);
         progress.save(f.session, f.travel);
         const auto first = progress.currentId();
         progress.save(f.session, f.travel, true);
         const auto second = progress.currentId();
         progress.newGame(f.session, f.travel, false);
         require(first != second && progress.currentId().empty() &&
                     f.session.inventory().usedSlots() == 0 &&
                     progress.library()->list(f.context).size() == 2,
                 "Novo jogo apagou save anterior.");
         progress.save(f.session, f.travel);
         require(progress.library()->list(f.context).size() == 3,
                 "Nova sessao substituiu arquivo.");
       }},
      {"excluir partida ativa conserva sessao e proximo salvar cria slot",
       [&] {
         Fixture f(root / "active-delete");
         SceneProgress progress;
         progress.initialize(f.context, root / "active-library", f.session,
                             f.travel);
         tick(f.session, true);
         progress.save(f.session, f.travel);
         const auto first = progress.currentId();
         progress.remove(first);
         require(progress.currentId().empty() &&
                     f.session.inventory().usedSlots() == 1,
                 "Exclusao descartou sessao.");
         progress.save(f.session, f.travel);
         require(progress.currentId() != first &&
                     progress.library()->list(f.context).size() == 1,
                 "Recriou slot excluido.");
       }},
      {"save duplicado ou item sem origem e rejeitado atomicamente",
       [&] {
         Fixture f(root / "invalid-item");
         tick(f.session, true);
         const auto original = f.capture();
         for (int n = 0; n < 3; ++n) {
           auto saved = original;
           if (n == 0)
             saved.player.slots[1] = saved.player.slots[0];
           if (n == 1)
             saved.player.slots[0]->origin = "ausente";
           if (n == 2)
             saved.player.slots[0].reset();
           require(fails([&] {
                     restoreProgress(saved, f.context, f.session, f.travel,
                                     false);
                   }),
                   "Aceitou inventario incoerente.");
         }
         require(f.session.inventory().usedSlots() == 1,
                 "Restauracao invalida alterou inventario.");
       }},
      {"valores invalidos de jogador corpo e intervalo sao rejeitados",
       [&] {
         Fixture f(root / "invalid-state");
         const auto original = f.capture();
         for (int n = 0; n < 5; ++n) {
           auto saved = original;
           if (n == 0)
             saved.player.player.position.x = INFINITY;
           if (n == 1)
             saved.player.camera.distance = 100;
           if (n == 2)
             saved.player.volume = -1;
           if (n == 3)
             saved.visits.at(saved.current).elapsed = -1;
           if (n == 4) {
             auto b = saved.visits.at(saved.current).behaviors.snapshot();
             b.states.begin()->second.ready[0] = 1e12;
             require(fails([&] {
                       saved.visits.at(saved.current)
                           .behaviors.restoreSnapshot(b, f.f.a);
                     }),
                     "Aceitou intervalo invalido.");
             continue;
           }
           require(fails([&] { validateProgress(saved, f.context); }),
                   "Aceitou estado invalido.");
         }
       }},
      {"pasta movida continua acessando mesma biblioteca e save",
       [&] {
         Fixture f(root / "move-source");
         tick(f.session, true);
         auto saved = f.capture();
         auto library = f.library(root / "move-library");
         std::string id;
         library.save(id, saved, f.context);
         const auto moved = root / "moved-project";
         fs::rename(f.f.project.file.parent_path(), moved);
         const auto p = ProjectDocument::load(moved / "Projeto.engine.json");
         const auto d = SceneDocument::load(p.startScene);
         const auto context =
             ProgressContext::create(d, p.startScene, moved, &p);
         require(context.projectId == f.context.projectId,
                 "Mover mudou identidade.");
         const auto loaded = library.load(id, context);
         require(loaded.player.slots[0] && loaded.current == context.initial,
                 "Mover invalidou save.");
       }},
      {"exportar e mover pacote preserva identidade e compatibilidade",
       [&] {
         Fixture f(root / "export-source");
         tick(f.session, true);
         const auto saved = f.capture();
         const auto runtime = root / "runtime.exe";
         write(runtime, "test-runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "export";
         exportProject(f.f.project, runtime, output);
         const auto moved = root / "moved-package";
         fs::rename(output, moved);
         const auto p = ProjectDocument::load(moved / "game.json");
         const auto d = SceneDocument::load(p.startScene);
         const auto context =
             ProgressContext::create(d, p.startScene, moved, &p);
         require(context.projectId == f.context.projectId &&
                     context.initial == f.context.initial,
                 "Exportacao perdeu IDs logicos.");
         const auto loaded =
             parseProgress(serializeProgress(saved, f.context), context);
         SceneSession session;
         SceneTravel travel;
         travel.begin(d, p.startScene, moved);
         session.reset(d, sceneCollisions(d));
         context.bind(session, travel);
         restoreProgress(loaded, context, session, travel, false);
         require(session.inventory().usedSlots() == 1,
                 "Save nao retomou no pacote.");
       }},
      {"falha de escrita preserva save anterior e outros slots",
       [&] {
         Fixture f(root / "write-failure");
         auto library = f.library(root / "write-library");
         std::string id;
         library.save(id, f.capture(), f.context);
         const auto file = library.directory() / (id + ".json");
         const auto before = read(file);
         tick(f.session, true);
#ifdef _WIN32
         const auto handle =
             CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_EXISTING, 0, nullptr);
         require(handle != INVALID_HANDLE_VALUE,
                 "Nao bloqueou arquivo de teste.");
         const bool rejected =
             fails([&] { library.save(id, f.capture(), f.context); });
         CloseHandle(handle);
         require(rejected && read(file) == before,
                 "Escrita em falha substituiu save.");
#else
   auto bad=f.capture();bad.projectId="outro";require(fails([&]{library.save(id,bad,f.context);})&&read(file)==before,"Save invalido substituiu arquivo.");
#endif
         for (const auto &e : fs::directory_iterator(library.directory()))
           require(e.path().extension() != ".tmp",
                   "Arquivo temporario ficou acumulado.");
       }},
      {"limites tamanho slots e caminhos sao diagnosticados",
       [&] {
         Fixture f(root / "limits");
         auto j =
             nlohmann::json::parse(serializeProgress(f.capture(), f.context));
         j["slots"].push_back(nullptr);
         require(fails([&] { parseProgress(j.dump(), f.context); }),
                 "Aceitou slot excedente.");
         require(fails([&] {
                   parseProgress(
                       std::string(ProjectProgress::maxBytes + 1, 'x'),
                       f.context);
                 }),
                 "Aceitou save gigante.");
         require(fails([&] { ProjectSaveLibrary bad(root, "../outro"); }),
                 "Aceitou ID de projeto como caminho.");
       }},
      {"cancelar exclusao por teclado nao apaga partida",
       [&] {
         Fixture f(root / "confirm");
         SceneProgress ui;
         ui.initialize(f.context, root / "confirm-library", f.session,
                       f.travel);
         ui.save(f.session, f.travel);
         ui.open();
         ProgressInput in;
         in.size = {1000, 700};
         in.down = true;
         for (int n = 0; n < 4; ++n)
           ui.update(in, f.session, f.travel);
         in.down = false;
         in.enter = true;
         ui.update(in, f.session, f.travel);
         in.enter = false;
         in.remove = true;
         ui.update(in, f.session, f.travel);
         require(ui.page() == SceneProgress::Page::Delete,
                 "Confirmacao nao abriu.");
         in.remove = false;
         in.enter = true;
         ui.update(in, f.session, f.travel);
         require(ui.library()->list(f.context).size() == 1,
                 "Confirmacao iniciou em Excluir.");
       }},
      {"alteracao de recurso durante sessao preserva jogo e save",
       [&] {
         Fixture f(root / "resource-edit");
         tick(f.session, true);
         const auto saved = f.capture();
         const auto file = f.f.a.assets.front().file;
         const auto original = read(file);
         write(file, original + "x");
         require(fails([&] {
                   restoreProgress(saved, f.context, f.session, f.travel,
                                   false);
                 }) &&
                     fails([&] { f.capture(); }),
                 "Arquivos alterados foram ignorados.");
         require(f.session.inventory().usedSlots() == 1,
                 "Falha de recurso descartou inventario.");
         write(file, original);
         restoreProgress(saved, f.context, f.session, f.travel, false);
       }},
      {"corpo salvo invalido nao modifica a simulacao",
       [&] {
         Fixture f(root / "invalid-body");
         SceneObject crate;
         crate.id = "crate";
         crate.name = "Caixa";
         crate.asset = f.f.a.assets.front().id;
         crate.collision = true;
         crate.boxCollider.shape = ColliderShape::OrientedBox;
         crate.rigidBody.emplace();
         crate.position = {5, 3, 0};
         f.f.a.objects.push_back(crate);
         f.f.a.save(f.f.beach);
         f.start();
         tick(f.session);
         const auto saved = f.capture();
         const auto position =
             f.session.physics()->bodyState("crate")->position;
         for (int n = 0; n < 3; ++n) {
           auto bad = saved;
           if (n == 0)
             bad.visits.at(bad.current).bodies.at("crate").rotation = {0, 0, 0,
                                                                       0};
           if (n == 1)
             bad.visits.at(bad.current).bodies.clear();
           if (n == 2)
             bad.visits.at(bad.current).bodies.at("crate").velocity.x =
                 INFINITY;
           require(fails([&] {
                     restoreProgress(bad, f.context, f.session, f.travel,
                                     false);
                   }),
                   "Aceitou corpo invalido.");
         }
         require(
             Vector3Distance(
                 position, f.session.physics()->bodyState("crate")->position) <
                 .0001f,
             "Falha alterou corpo atual.");
       }},
      {"tela autoral de pausa executa acao de continuar ao clicar no botao", [&] {
         Fixture f(root/"authored-ui");
         f.f.a.interface=GameInterface{};f.f.a.interface->hud.clear();
         UiCanvasScreen screen;screen.id="pausa";screen.name="Pausa criada do zero";screen.trigger=UiScreenTrigger::Pause;
         UiCanvasElement button;button.id="continuar";button.name="Continuar";button.text="Continuar jogo";button.action=UiAction::CloseScreen;button.layout={UiAnchor::Center,{0,0},{320,72}};screen.elements.push_back(button);
         f.f.a.interface->screens.push_back(screen);f.start();
         SceneProgress progress;progress.initialize(f.context,root/"authored-ui-saves",f.session,f.travel);progress.open(f.session.interface());
         ProgressInput in;in.size={1280,720};in.mouse={640,360};in.mouseMoved=true;in.click=true;
         progress.update(in,f.session,f.travel);
         require(!progress.visible(),"Botao criado no editor nao executou Continuar.");
       }},
      {"botao autoral aciona comportamento escolhido na cena", [&] {
         Fixture f(root/"authored-behavior");f.f.a.interface=GameInterface{};f.f.a.interface->hud.clear();
         SceneObject target;target.id="ui-action-target";target.name="Acao da interface";target.asset=f.f.a.assets.front().id;target.behavior.emplace();target.behavior->rules.push_back({true,BehaviorEvent::Interact,BehaviorCondition::Always,{{BehaviorActionType::ToggleState,{},{},{}}},{}});f.f.a.objects.push_back(target);
         UiCanvasScreen screen;screen.id="pausa";screen.name="Pausa";screen.trigger=UiScreenTrigger::Pause;UiCanvasElement button;button.id="ativar";button.name="Ativar";button.text="Ativar mecanismo";button.action=UiAction::TriggerBehavior;button.target=target.id;button.layout={UiAnchor::Center,{0,0},{320,72}};screen.elements.push_back(button);f.f.a.interface->screens.push_back(screen);f.start();
         SceneProgress progress;progress.initialize(f.context,root/"authored-behavior-saves",f.session,f.travel);progress.open(f.session.interface());ProgressInput in;in.size={1280,720};in.mouse={640,360};in.click=true;in.mouseMoved=true;progress.update(in,f.session,f.travel);
         require(!progress.visible()&&f.session.behaviors().state(target.id),"Botao nao despachou o comportamento associado ao objeto.");
       }},
      {"botao de tela autoral abre outra tela persistida", [&] {
         Fixture f(root/"authored-navigation");f.f.a.interface=GameInterface{};f.f.a.interface->hud.clear();
         UiCanvasScreen first;first.id="pausa";first.name="Pausa";first.trigger=UiScreenTrigger::Pause;
         UiCanvasElement next;next.id="abrir-opcoes";next.name="Opcoes";next.text="Opcoes";next.action=UiAction::OpenScreen;next.target="opcoes";next.layout={UiAnchor::Center,{0,0},{320,72}};first.elements.push_back(next);
         UiCanvasScreen second;second.id="opcoes";second.name="Opcoes";UiCanvasElement back;back.id="voltar";back.name="Voltar";back.text="Voltar";back.action=UiAction::CloseScreen;back.layout={UiAnchor::Center,{0,0},{320,72}};second.elements.push_back(back);
         f.f.a.interface->screens={first,second};f.start();SceneProgress progress;progress.initialize(f.context,root/"authored-navigation-saves",f.session,f.travel);progress.open(f.session.interface());
         ProgressInput in;in.size={1280,720};in.mouse={640,360};in.mouseMoved=true;in.click=true;progress.update(in,f.session,f.travel);
         require(progress.visible()&&progress.page()==SceneProgress::Page::Main,"Acao Abrir tela encerrou a pausa.");
         in.click=true;in.mouseMoved=false;progress.update(in,f.session,f.travel);
         require(!progress.visible(),"Acao Voltar nao fechou a tela autoral.");
       }},
      {"trava concorrente impede gravacao e libera para nova tentativa", [&] {
         Fixture f(root / "lock");
         auto library = f.library(root / "lock-library");
         std::string id;
         library.save(id, f.capture(), f.context);
         const auto file = library.directory() / (id + ".json");
         const auto before = read(file);
#ifdef _WIN32
         const auto handle =
             CreateFileW((library.directory() / ".write-lock").c_str(),
                         GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                         FILE_FLAG_DELETE_ON_CLOSE, nullptr);
         require(handle != INVALID_HANDLE_VALUE,
                 "Nao criou trava concorrente.");
         const bool rejected =
             fails([&] { library.save(id, f.capture(), f.context); });
         CloseHandle(handle);
         require(rejected && read(file) == before,
                 "Trava nao protegeu o save.");
#else
         fs::create_directory(library.directory()/".write-lock");require(fails([&]{library.save(id,f.capture(),f.context);}),"Trava nao protegeu o save.");fs::remove(library.directory()/".write-lock");
#endif
         library.save(id, f.capture(), f.context);
         require(library.list(f.context).size() == 1,
                 "Trava nao liberou depois do fechamento.");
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
            << " verificacoes de progresso do projeto passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-progress-", 0) == 0)
    fs::remove_all(root);
  return errors ? 1 : 0;
}
