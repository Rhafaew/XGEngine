#include "RuntimeFixture.hpp"
#include "AudioFixture.hpp"
#include "CollectibleFixture.hpp"
#include "editor/ObjectSelection.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneTravel.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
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
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
SceneObject &object(SceneDocument &s, const std::string &id) {
  return s.objects.at(SceneGraph(s).index(id));
}
void tick(game::SceneSession &s, bool e = false) {
  s.update(1.f / 60, {}, {}, 0, false, e);
}
void write(const fs::path &p, const std::string &s) { std::ofstream(p) << s; }
BehaviorAction go(const fs::path &file) {
  return {BehaviorActionType::ChangeScene, {}, file, {}};
}
} // namespace
int main() {
  const auto root = fs::temp_directory_path() /
                    fs::u8path("engine-collectibles-" + newSceneId());
  fs::create_directories(root);
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"v15 preserva nome tipo cor alcance e override",
       [&] {
         auto f = makePickupFixture(root / "format");
         auto &c = *object(f.a, "pickup").collectible;
         c.name = "Cristal azul";
         c.reach = 4;
         c.color = {1, 2, 3, 4};
         f.a.save(f.beach);
         auto d = SceneDocument::load(f.beach);
         require(nlohmann::json::parse(d.serialize(f.beach))["version"] == 15 &&
                     sameCollectible(c, object(d, "pickup").collectible) &&
                     object(d, "pickup").collectibleOverride,
                 "Formato perdeu dados.");
       }},
      {"cena sem item preserva formato anterior",
       [&] {
         auto f = makeTravelFixture(root / "old");
         require(nlohmann::json::parse(f.a.serialize(f.beach))["version"] == 14,
                 "Migrou cena sem coleta.");
         removeComponent(f.a, "praia-entry", ComponentType::EntryPoint);
         require(SceneDocument::load(f.beach).objects.size() ==
                     f.a.objects.size(),
                 "Cena anterior nao abriu.");
       }},
      {"v14 rejeita componente e override futuros",
       [&] {
         auto f = makePickupFixture(root / "future");
         auto j = nlohmann::json::parse(f.a.serialize(f.beach));
         j["version"] = 14;
         write(f.beach, j.dump());
         require(fails([&] { SceneDocument::load(f.beach); }),
                 "Aceitou dados futuros.");
         for (auto &o : j["objects"])
           o["components"].erase("collectible");
         write(f.beach, j.dump());
         require(fails([&] { SceneDocument::load(f.beach); }),
                 "Aceitou override futuro.");
       }},
      {"rejeita nomes e propriedades invalidas",
       [&] {
         auto f = makePickupFixture(root / "invalid");
         const auto original = object(f.a, "pickup").collectible;
         for (int n = 0; n < 8; ++n) {
           auto &c = *object(f.a, "pickup").collectible;
           c = *original;
           if (n == 0)
             c.name = "";
           if (n == 1)
             c.name = "   ";
           if (n == 2)
             c.name = std::string(97, 'x');
           if (n == 3)
             c.name = "x\ny";
           if (n == 4)
             c.kind = ItemKind(5);
           if (n == 5)
             c.reach = .49f;
           if (n == 6)
             c.reach = 6.01f;
           if (n == 7)
             c.reach = NAN;
           require(fails([&] { f.a.validate(); }),
                   "Aceitou coletavel invalido.");
         }
       }},
      {"JSON rejeita cor fora do intervalo e tipo fracionario",
       [&] {
         auto f = makePickupFixture(root / "json");
         const auto j = nlohmann::json::parse(f.a.serialize(f.beach));
         for (int n = 0; n < 3; ++n) {
           auto bad = j;
           for (auto &o : bad["objects"])
             if (o["id"] == "pickup") {
               if (n == 0)
                 o["components"]["collectible"]["color"][0] = -1;
               if (n == 1)
                 o["components"]["collectible"]["color"][0] = 256;
               if (n == 2)
                 o["components"]["collectible"]["kind"] = 1.5;
             }
           write(f.beach, bad.dump());
           require(fails([&] { SceneDocument::load(f.beach); }),
                   "Aceitou JSON invalido.");
         }
       }},
      {"componente adiciona remove e preserva remocao",
       [&] {
         auto f = makeTravelFixture(root / "component");
         auto &o = object(f.a, "praia-portal");
         addComponent(f.a, o.id, ComponentType::Collectible);
         require(hasComponent(o, ComponentType::Collectible) && !o.group,
                 "Adicao falhou.");
         removeComponent(f.a, o.id, ComponentType::Collectible);
         f.a.save(f.beach);
         auto loaded = SceneDocument::load(f.beach);
         require(!object(loaded, o.id).collectible &&
                     object(loaded, o.id).collectibleOverride,
                 "Remocao nao persistiu.");
       }},
      {"reimportacao preserva item local e remocao explicita",
       [&] {
         auto f = makePickupFixture(root / "reimport");
         auto source = f.a;
         object(source, "pickup").local = false;
         object(f.a, "pickup").local = false;
         object(f.a, "pickup").collectible->name = "Local";
         auto merged = f.a.reimport(source);
         require(object(merged, "pickup").collectible->name == "Local",
                 "Perdeu ajuste local.");
         removeComponent(f.a, "pickup", ComponentType::Collectible);
         merged = f.a.reimport(source);
         require(!object(merged, "pickup").collectible,
                 "Remocao foi desfeita.");
       }},
      {"prefab atualiza coleta mantendo ajustes e permite restaurar",
       [&] {
         auto f = makePickupFixture(root / "prefab");
         auto prefab = makePrefab(f.a, {"pickup"}, "Cristal");
         const auto file = root / "item.prefab.json";
         prefab.save(file);
         const auto instance = instantiatePrefab(f.a, prefab, file);
         auto &link = f.a.prefabs.back();
         std::string item;
         for (const auto &b : link.bindings)
           if (b.base.collectible)
             item = b.object;
         object(f.a, item).collectible->name = "Meu item";
         for (auto &o : prefab.objects)
           if (o.collectible)
             o.collectible->reach = 4;
         updatePrefab(f.a, instance, prefab, true, std::string(64, 'a'));
         require(object(f.a, item).collectible->name == "Meu item",
                 "Perdeu ajuste.");
         updatePrefab(f.a, instance, prefab, false, std::string(64, 'b'));
         require(object(f.a, item).collectible->name == "Cristal" &&
                     object(f.a, item).collectible->reach == 4,
                 "Restauracao nao seguiu origem.");
         f.a.save(f.beach);
         auto loaded = SceneDocument::load(f.beach);
         require(loaded.prefabs.back().bindings.size() == 2,
                 "Bases do prefab nao persistiram.");
       }},
      {"duplicacao cria outra unidade de coleta",
       [&] {
         auto f = makePickupFixture(root / "duplicate");
         const auto ids = editor::duplicateObjects(f.a, {"pickup"});
         require(ids.size() == 1 && ids[0] != "pickup" &&
                     object(f.a, ids[0]).collectible,
                 "Copia perdeu componente ou identidade.");
       }},
      {"rascunho sem modelo salva mas nao executa nem exporta",
       [&] {
         auto f = makePickupFixture(root / "draft");
         auto &o = object(f.a, "pickup");
         o.asset.clear();
         f.a.save(f.beach);
         require(!collectibleProblems(f.a).empty() && fails([&] {
           game::SceneSession s;
           s.reset(f.a, sceneCollisions(f.a));
         }),
                 "Aceitou item invisivel.");
         const auto runtime = root / "runtime.exe";
         write(runtime, "runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "bad-export";
         require(fails([&] { exportProject(f.project, runtime, output); }) &&
                     !fs::exists(output),
                 "Exportou rascunho invalido.");
         o.collectible->enabled = false;
         preflightCollectibles(f.a);
       }},
      {"coletaveis aninhados ativos sao diagnosticados",
       [&] {
         auto f = makePickupFixture(root / "nested");
         auto child = pickupObject(f.a, "child");
         child.parent = "pickup";
         f.a.objects.push_back(child);
         require(!collectibleProblems(f.a).empty(),
                 "Nao detectou aninhamento.");
         object(f.a, "child").collectible->enabled = false;
         preflightCollectibles(f.a);
       }},
      {"mira respeita alcance dos olhos e paredes",
       [&] {
         auto f = makePickupFixture(root / "focus");
         f.a.objects.erase(std::remove_if(f.a.objects.begin(),
                                          f.a.objects.end(),
                                          [](const auto &o) {
                                            return o.id == "praia-portal";
                                          }),
                           f.a.objects.end());
         const Camera3D camera{{.65f, 1.25f, 4},
                               {.65f, 1.25f, 0},
                               {0, 1, 0},
                               70,
                               CAMERA_PERSPECTIVE};
         auto physics = buildPhysicsWorld(f.a);
         require(collectibleFocus(f.a, camera, {0, 1.25f, 4}, physics.get()) ==
                     "pickup",
                 "Mira perdeu item.");
         require(collectibleFocus(f.a, camera, {0, 1.25f, 10}, physics.get())
                     .empty(),
                 "Alcance partiu da camera.");
         SceneObject wall;
         wall.id = "wall";
         wall.name = "Parede";
         wall.position = {0, 1.25f, 3};
         wall.collision = true;
         wall.boxCollider.fitModel = false;
         wall.boxCollider.size = {3, 3, .2f};
         f.a.objects.push_back(wall);
         physics = buildPhysicsWorld(f.a);
         require(collectibleFocus(f.a, camera, {0, 1.25f, 4}, physics.get())
                     .empty(),
                 "Coletou atraves de parede.");
       }},
      {"E coleta uma vez remove visual e corpo sem alterar autoria",
       [&] {
         auto f = makePickupFixture(root / "collect");
         auto &o = object(f.a, "pickup");
         o.collision = true;
         o.boxCollider.shape = ColliderShape::OrientedBox;
         const auto before = f.a.serialize(f.beach);
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         require(s.inventory().usedSlots() == 1 &&
                     s.inventory().slot(0)->kind == ItemKind::Crystal &&
                     !object(const_cast<SceneDocument &>(s.renderDocument()),
                             "pickup")
                          .modelEnabled &&
                     !s.physics()->bodyState("pickup"),
                 "Coleta nao removeu visual/corpo.");
         require(s.visit().collected.count("pickup") &&
                     f.a.serialize(f.beach) == before,
                 "Alterou autoria.");
         tick(s);
         require(s.interactionTarget() != "pickup",
                 "Item coletado ainda interage.");
       }},
      {"coleta conjunto remove filhos luz som e sensor",
       [&] {
         auto f = makePickupFixture(root / "parts");
         auto child = pickupObject(f.a, "child");
         child.collectible.reset();
         child.position = {0, 0, 0};
         child.parent = "pickup";
         child.pointLight.emplace();
         child.collision = true;
         child.boxCollider.sensor = true;
         child.audioSource.emplace();
         child.audioSource->looping = true;
         child.audioSource->file = root / "loop.wav";
         writeAudioFixture(child.audioSource->file);
         f.a.objects.push_back(child);
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         require(s.audioVoices() == 1, "Loop nao iniciou.");
         tick(s, true);
         const auto &part =
             s.renderDocument()
                 .objects[SceneGraph(s.renderDocument()).index("child")];
         require(!part.modelEnabled && !part.pointLight && !part.audioSource &&
                     !s.physics()->bodyState("child") && s.audioVoices() == 0,
                 "Filhos ficaram no mundo.");
       }},
      {"inventario cheio conserva decimo setimo item no mundo",
       [&] {
         auto f = makeTravelFixture(root / "full");
         for (int n = 0; n < 17; ++n)
           f.a.objects.push_back(
               pickupObject(f.a, "item" + std::to_string(n), {.65f, 1.25f, 2}));
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         for (int n = 0; n < 20; ++n)
           tick(s, true);
         require(s.inventory().capacity() == 16 &&
                     s.inventory().usedSlots() == 16 &&
                     s.visit().collected.size() == 16,
                 "Capacidade ou coleta incorreta.");
         int remaining = 0;
         for (const auto &o : s.renderDocument().objects)
           if (o.collectible && o.collectible->enabled && o.modelEnabled)
             ++remaining;
         require(remaining == 1, "Perdeu item sem espaco.");
       }},
      {"Tab pausa simulacao e cliques movem e trocam slots",
       [&] {
         auto f = makePickupFixture(root / "slots");
         f.a.objects.push_back(pickupObject(f.a, "second", {.65f, 1.25f, 2}));
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         tick(s, true);
         const auto first = s.inventory().slot(0)->id,
                    second = s.inventory().slot(1)->id;
         const auto time = s.elapsed();
         const auto pos = s.position();
         s.toggleInventory();
         engine::MovementInput input;
         input.direction = {1, 0, 1};
         s.update(.1f, input, {}, 0, false, true);
         require(s.elapsed() == time &&
                     Vector3Distance(pos, s.position()) < .0001f,
                 "Inventario nao pausou simulacao.");
         s.inventoryClick({139, 187}, {800, 600});
         s.inventoryClick({361, 409}, {800, 600});
         require(!s.inventory().slot(0) && s.inventory().slot(15)->id == first,
                 "Mover slot falhou.");
         s.inventoryClick({361, 409}, {800, 600});
         s.inventoryClick({213, 187}, {800, 600});
         require(s.inventory().slot(1)->id == first &&
                     s.inventory().slot(15)->id == second,
                 "Troca de slots falhou.");
       }},
      {"inventario acompanha viagem e IDs iguais de cenas distintas",
       [&] {
         auto f = makePickupFixture(root / "travel");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         tick(s, true);
         require(travel.go(s, go(f.forest), false) &&
                     s.inventory().usedSlots() == 1,
                 "Viagem perdeu inventario.");
         tick(s, true);
         require(s.inventory().usedSlots() == 2 &&
                     travel.go(s, go(f.beach), false),
                 "IDs iguais em cenas distintas conflitaram.");
         require(
             s.inventory().usedSlots() == 2 &&
                 !s.renderDocument()
                      .objects[SceneGraph(s.renderDocument()).index("pickup")]
                      .modelEnabled,
             "Item reapareceu na praia.");
         require(
             travel.go(s, go(f.forest), false) &&
                 !s.renderDocument()
                      .objects[SceneGraph(s.renderDocument()).index("pickup")]
                      .modelEnabled,
             "Item reapareceu na floresta.");
       }},
      {"falha de destino preserva inventario slots e item ausente",
       [&] {
         auto f = makePickupFixture(root / "failure");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         tick(s, true);
         fs::remove(f.forest);
         require(!travel.go(s, go(f.forest), false) &&
                     s.inventory().usedSlots() == 1 &&
                     s.visit().collected.count("pickup") &&
                     s.renderDocument().name == "Praia",
                 "Falha descartou progresso em memoria.");
       }},
      {"reiniciar e limpar restauram itens e esvaziam inventario",
       [&] {
         auto f = makePickupFixture(root / "restart");
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         s.reset(f.a, sceneCollisions(f.a));
         require(s.inventory().usedSlots() == 0 &&
                     s.visit().collected.empty() &&
                     s.renderDocument().objects.back().modelEnabled,
                 "Reiniciar manteve coleta.");
         tick(s, true);
         s.toggleInventory();
         s.clear();
         require(s.inventory().usedSlots() == 0 && !s.inventoryOpen(),
                 "Limpar reteve dados.");
       }},
      {"corpo coletado nao reinicia velocidade de vizinhos",
       [&] {
         auto f = makePickupFixture(root / "dynamic");
         auto &o = object(f.a, "pickup");
         o.collision = true;
         o.boxCollider.shape = ColliderShape::OrientedBox;
         o.rigidBody.emplace();
         o.rigidBody->gravityScale = 0;
         auto box = o;
         box.id = "neighbor";
         box.position = {5, 3, 0};
         box.collectible.reset();
         box.rigidBody->velocity = {1, 0, 0};
         f.a.objects.push_back(box);
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         const auto state = s.physics()->bodyState("neighbor");
         require(!s.physics()->bodyState("pickup") &&
                     s.physics()->dynamicCount() == 1 && state &&
                     state->position.x > 5 && state->velocity.x > .9f,
                 "Coleta reconstruiu/reiniciou fisica.");
         tick(s);
         require(s.physics()->bodyState("neighbor")->position.x >
                     state->position.x,
                 "Vizinho parou.");
       }},
      {"componentes desativados nao sao coletados",
       [&] {
         auto f = makePickupFixture(root / "disabled");
         object(f.a, "pickup").collectible->enabled = false;
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         require(s.inventory().usedSlots() == 0,
                 "Coletou componente desativado.");
       }},
      {"coleta tem prioridade sobre comportamento no mesmo item",
       [&] {
         auto f = makePickupFixture(root / "priority");
         auto &o = object(f.a, "pickup");
         o.behavior = object(f.a, "praia-portal").behavior;
         game::SceneSession s;
         s.reset(f.a, sceneCollisions(f.a));
         tick(s, true);
         require(s.inventory().usedSlots() == 1 && !s.takeTravelRequest(),
                 "E coletou e viajou simultaneamente.");
       }},
      {"destino invalido para coleta bloqueia inicio e exportacao",
       [&] {
         auto f = makePickupFixture(root / "bad-target");
         object(f.b, "pickup").asset.clear();
         f.b.save(f.forest);
         game::SceneTravel travel;
         require(fails([&] {
                   travel.begin(f.a, f.beach, f.project.file.parent_path());
                 }),
                 "Inicio ignorou coletavel invisivel no destino.");
         const auto runtime = root / "runtime.exe";
         write(runtime, "runtime"); prepareRuntimeFixture(runtime);
         const auto out = root / "bad-target-export";
         require(fails([&] { exportProject(f.project, runtime, out); }) &&
                     !fs::exists(out),
                 "Exportacao ignorou destino.");
       }},
      {"pacote relocavel preserva itens e ida volta sem duplicacao", [&] {
         auto f = makePickupFixture(root / "package-source");
         const auto runtime = root / "runtime.exe";
         write(runtime, "runtime"); prepareRuntimeFixture(runtime);
         const auto out = root / "package";
         exportProject(f.project, runtime, out);
         const auto moved = root / "relocated";
         fs::rename(out, moved);
         const auto p = ProjectDocument::load(moved / "game.json");
         const auto d = SceneDocument::load(p.startScene);
         game::SceneSession s;
         s.reset(d, sceneCollisions(d));
         game::SceneTravel travel;
         travel.begin(d, p.startScene, moved);
         tick(s, true);
         const auto destination =
             s.renderDocument()
                 .objects[SceneGraph(s.renderDocument()).index("praia-portal")]
                 .behavior->rules[0]
                 .actions[0];
         require(travel.go(s, destination, false) &&
                     s.inventory().usedSlots() == 1,
                 "Pacote perdeu inventario ou referencia.");
         tick(s, true);
         const auto back =
             s.renderDocument()
                 .objects[SceneGraph(s.renderDocument()).index("forest-portal")]
                 .behavior->rules[0]
                 .actions[0];
         require(travel.go(s, back, false) && s.inventory().usedSlots() == 2 &&
                     s.visit().collected.count("pickup"),
                 "Pacote duplicou/perdeu coleta.");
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
            << " verificacoes de coleta e inventario passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-collectibles-", 0) == 0)
    fs::remove_all(root);
  return errors ? 1 : 0;
}
