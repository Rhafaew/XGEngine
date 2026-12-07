#include "AudioFixture.hpp"
#include "editor/ObjectSelection.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneSession.hpp"
#include "raymath.h"
#include <algorithm>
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
template <class F> bool fails(F f) {
  try {
    f();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
SceneDocument fixture() {
  SceneDocument s;
  SceneObject o;
  o.id = "switch";
  o.name = "Interruptor";
  o.position = {0, 1.5f, 0};
  o.collision = true;
  o.boxCollider.fitModel = false;
  o.boxCollider.size = {1, 1, 1};
  o.local = true;
  o.behavior.emplace();
  o.behavior->cooldown = 0;
  o.behavior->rules.push_back({true,
                               BehaviorEvent::Interact,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::ToggleLight, "lamp"},
                                {BehaviorActionType::ToggleState, {}}}});
  s.objects.push_back(o);
  o = {};
  o.id = "lamp";
  o.name = "Luz";
  o.pointLight.emplace();
  o.pointLight->enabled = false;
  o.local = true;
  s.objects.push_back(o);
  s.validate();
  return s;
}
void write(const fs::path &file, const nlohmann::json &j) {
  std::ofstream out(file);
  out << j.dump(2);
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-behavior-" + newSceneId());
  fs::create_directories(root);
  const auto file = root / "Cena.scene.json";
  const auto wav = root / "signal.wav";
  writeAudioFixture(wav);
  int failures = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"v13 salva reabre regras alvos e ajustes locais",
       [&] {
         auto s = fixture();
         s.objects[0].behaviorOverride = true;
         s.save(file);
         const auto j = nlohmann::json::parse(s.serialize(file));
         require(j.at("version") == 13, "Versao incorreta.");
         auto d = SceneDocument::load(file);
         require(sameBehavior(s.objects[0].behavior, d.objects[0].behavior) &&
                     d.objects[0].behaviorOverride,
                 "Perdeu regras.");
       }},
      {"cena sem comportamento conserva formato anterior",
       [&] {
         SceneDocument s;
         require(
             nlohmann::json::parse(s.serialize(file)).at("version").get<int>() <
                 13,
             "Migrou desnecessariamente.");
       }},
      {"cena antiga nao aceita componente v13 silenciosamente",
       [&] {
         auto j = nlohmann::json::parse(fixture().serialize(file));
         j["version"] = 12;
         write(file, j);
         require(fails([&] { SceneDocument::load(file); }),
                 "Aceitou componente futuro.");
       }},
      {"JSON recusa enum fracionario desconhecido e arrays excessivos",
       [&] {
         auto base = nlohmann::json::parse(fixture().serialize(file));
         for (int mode = 0; mode < 3; ++mode) {
           auto j = base;
           auto &b = j["objects"][0]["components"]["behavior"];
           if (mode == 0)
             b["rules"][0]["event"] = .5;
           else if (mode == 1)
             b["rules"][0]["actions"][0]["type"] = 99;
           else
             for (int i = 0; i < 8; ++i)
               b["rules"].push_back(b["rules"][0]);
           write(file, j);
           require(fails([&] { SceneDocument::load(file); }),
                   "Aceitou regra invalida.");
         }
       }},
      {"limites de componentes alcance intervalo e texto",
       [&] {
         auto s = fixture();
         for (int mode = 0; mode < 4; ++mode) {
           auto bad = s;
           if (mode == 0)
             bad.objects[0].behavior->reach = 0;
           else if (mode == 1)
             bad.objects[0].behavior->cooldown =
                 std::numeric_limits<float>::quiet_NaN();
           else if (mode == 2)
             bad.objects[0].behavior->prompt = "x\ny";
           else
             for (int i = 0; i < 256; ++i) {
               auto o = s.objects[0];
               o.id = "other" + std::to_string(i);
               bad.objects.push_back(o);
             }
           require(fails([&] { bad.validate(); }),
                   "Aceitou valores invalidos.");
         }
       }},
      {"adicionar remover comportamento preserva outros componentes",
       [] {
         auto s = fixture();
         removeComponent(s, "switch", ComponentType::Behavior);
         require(s.objects[0].collision && !s.objects[0].behavior &&
                     s.objects[0].behaviorOverride,
                 "Remocao incorreta.");
         addComponent(s, "switch", ComponentType::Behavior);
         require(s.objects[0].behavior && s.objects[0].collision,
                 "Adicao incorreta.");
       }},
      {"interagir alterna luz e estado sem alterar autoria",
       [] {
         auto source = fixture(), run = source;
         BehaviorRuntime b;
         b.reset(run);
         require(b.dispatch(run, "switch", BehaviorEvent::Interact) &&
                     run.objects[1].pointLight->enabled && b.state("switch"),
                 "Nao ativou.");
         require(!source.objects[1].pointLight->enabled &&
                     !source.objects[0].behavior->initialState,
                 "Alterou autoria.");
         b.dispatch(run, "switch", BehaviorEvent::Interact);
         require(!run.objects[1].pointLight->enabled && !b.state("switch"),
                 "Nao alternou de volta.");
       }},
      {"condicoes de um evento usam estado anterior mesmo apos primeira acao",
       [] {
         auto s = fixture();
         auto &b = *s.objects[0].behavior;
         b.rules = {{true,
                     BehaviorEvent::Interact,
                     BehaviorCondition::Off,
                     {{BehaviorActionType::StateOn, {}},
                      {BehaviorActionType::LightOn, "lamp"}}},
                    {true,
                     BehaviorEvent::Interact,
                     BehaviorCondition::On,
                     {{BehaviorActionType::StateOff, {}},
                      {BehaviorActionType::LightOff, "lamp"}}}};
         BehaviorRuntime run;
         run.reset(s);
         run.dispatch(s, "switch", BehaviorEvent::Interact);
         require(run.state("switch") && s.objects[1].pointLight->enabled,
                 "Executou ambos ramos.");
         run.dispatch(s, "switch", BehaviorEvent::Interact);
         require(!run.state("switch") && !s.objects[1].pointLight->enabled,
                 "Nao executou segundo ramo.");
       }},
      {"intervalo impede repeticao e libera no tempo de simulacao",
       [] {
         auto s = fixture();
         s.objects[0].behavior->cooldown = .25f;
         BehaviorRuntime b;
         b.reset(s);
         b.dispatch(s, "switch", BehaviorEvent::Interact);
         require(!b.dispatch(s, "switch", BehaviorEvent::Interact),
                 "Ignorou intervalo.");
         for (int i = 0; i < 3; ++i)
           b.beginFrame(.1f);
         require(b.dispatch(s, "switch", BehaviorEvent::Interact),
                 "Intervalo nunca liberou.");
       }},
      {"entrada e saida proximas nao compartilham intervalo",
       [] {
         auto s = fixture();
         auto &o = s.objects[0];
         o.boxCollider.sensor = true;
         o.behavior->interactable = false;
         o.behavior->cooldown = 1;
         o.behavior->rules = {{true,
                               BehaviorEvent::Enter,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::LightOn, "lamp"}}},
                              {true,
                               BehaviorEvent::Exit,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::LightOff, "lamp"}}}};
         BehaviorRuntime b;
         b.reset(s);
         b.dispatch(s, "switch", BehaviorEvent::Enter);
         require(b.dispatch(s, "switch", BehaviorEvent::Exit) &&
                     !s.objects[1].pointLight->enabled,
                 "Saida bloqueada pelo intervalo de entrada.");
       }},
      {"uma unica vez reseta ao reiniciar",
       [] {
         auto s = fixture();
         s.objects[0].behavior->once = true;
         BehaviorRuntime b;
         b.reset(s);
         b.dispatch(s, "switch", BehaviorEvent::Interact);
         require(!b.dispatch(s, "switch", BehaviorEvent::Interact),
                 "Executou novamente.");
         b.reset(s);
         require(!b.state("switch") &&
                     b.dispatch(s, "switch", BehaviorEvent::Interact),
                 "Reset manteve bloqueio.");
       }},
      {"filtro jogador e regra desativada nao executam",
       [] {
         auto s = fixture();
         BehaviorRuntime b;
         b.reset(s);
         require(!b.dispatch(s, "switch", BehaviorEvent::Interact, "crate"),
                 "Objeto ativou regra do jogador.");
         s.objects[0].behavior->playerOnly = false;
         s.objects[0].behavior->rules[0].enabled = false;
         require(!b.dispatch(s, "switch", BehaviorEvent::Interact, "crate"),
                 "Regra desativada executou.");
         s.objects[0].behavior->rules[0].enabled = true;
         require(b.dispatch(s, "switch", BehaviorEvent::Interact, "crate"),
                 "Filtro qualquer nao executou.");
       }},
      {"alvo removido pode ser salvo mas bloqueia teste",
       [&] {
         auto s = fixture();
         editor::deleteObjects(s, {"lamp"});
         s.save(file);
         require(!behaviorProblems(s).empty() &&
                     fails([&] { preflightBehaviors(s); }),
                 "Alvo ausente nao diagnosticado.");
         s.objects[0].behavior->rules[0].enabled = false;
         preflightBehaviors(s);
       }},
      {"gatilho exige sensor ativo e acao exige componente adequado",
       [] {
         auto s = fixture();
         s.objects[0].behavior->rules[0].event = BehaviorEvent::Enter;
         require(fails([&] { preflightBehaviors(s); }),
                 "Aceitou caixa solida.");
         s.objects[0].boxCollider.sensor = true;
         preflightBehaviors(s);
         s.objects[1].pointLight.reset();
         require(fails([&] { preflightBehaviors(s); }),
                 "Aceitou alvo sem luz.");
       }},
      {"renomear alvo nao quebra identificador",
       [] {
         auto s = fixture();
         s.objects[1].name = "Nome novo";
         BehaviorRuntime b;
         b.reset(s);
         require(b.dispatch(s, "switch", BehaviorEvent::Interact) &&
                     s.objects[1].pointLight->enabled,
                 "Referencia dependia de nome.");
       }},
      {"duplicacao conjunta religa apenas alvos internos",
       [] {
         auto s = fixture();
         const auto ids = editor::duplicateObjects(s, {"switch", "lamp"});
         require(ids.size() == 2, "Duplicacao falhou.");
         const auto &copy = s.objects[SceneGraph(s).index(ids[0])];
         require(copy.behavior->rules[0].actions[0].target == ids[1],
                 "Copia controla original.");
         auto other = fixture();
         const auto alone = editor::duplicateObjects(other, {"switch"});
         require(other.objects[SceneGraph(other).index(alone[0])]
                         .behavior->rules[0]
                         .actions[0]
                         .target == "lamp",
                 "Alvo externo foi perdido.");
       }},
      {"prefab rejeita alvos fora da selecao",
       [] {
         auto s = fixture();
         require(fails([&] { makePrefab(s, {"switch"}, "Mecanismo"); }),
                 "Prefab guardou alvo externo.");
       }},
      {"prefab instancia remapeia alvos e preserva ajuste local",
       [&] {
         auto s = fixture();
         auto p = makePrefab(s, {"switch", "lamp"}, "Mecanismo");
         auto path = root / "Mecanismo.prefab.json";
         p.save(path);
         SceneDocument d;
         auto id = instantiatePrefab(d, p, path, {});
         auto &control =
             *std::find_if(d.objects.begin(), d.objects.end(),
                           [](const auto &o) { return bool(o.behavior); });
         auto target = control.behavior->rules[0].actions[0].target;
         require(
             target != "lamp" && !target.empty() &&
                 d.objects[SceneGraph(d).index(target)].pointLight.has_value(),
             "Nao remapeou.");
         control.behavior->prompt = "Local";
         updatePrefab(d, id, p, true, std::string(64, 'a'));
         auto found =
             std::find_if(d.objects.begin(), d.objects.end(),
                          [](const auto &o) { return bool(o.behavior); });
         require(found->behavior->prompt == "Local", "Perdeu ajuste.");
         auto published = prefabFromInstance(d, id);
         preflightBehaviors(published);
         d.save(file);
         preflightBehaviors(SceneDocument::load(file));
       }},
      {"reimportacao conserva remocao e propriedades locais",
       [] {
         auto s = fixture();
         s.objects[0].local = false;
         s.objects[0].behaviorOverride = true;
         auto incoming = s;
         incoming.objects[0].behavior.reset();
         incoming.objects[0].behaviorOverride = false;
         auto result = s.reimport(incoming);
         require(result.objects[0].behavior.has_value(),
                 "Reimportacao perdeu componente.");
         removeComponent(s, "switch", ComponentType::Behavior);
         auto next = s.reimport(fixture());
         require(!next.objects[0].behavior && next.objects[0].behaviorOverride,
                 "Reintroduziu componente removido.");
       }},
      {"limite de eventos e log permanecem limitados",
       [] {
         auto s = fixture();
         BehaviorRuntime b;
         b.reset(s);
         int executed = 0;
         for (int i = 0; i < 200; ++i)
           executed += b.dispatch(s, "switch", BehaviorEvent::Interact);
         require(executed == 128 && b.log().size() <= 12,
                 "Orcamento de eventos falhou.");
         b.beginFrame(.01f);
         require(b.dispatch(s, "switch", BehaviorEvent::Interact),
                 "Orcamento nao reiniciou.");
       }},
      {"mira considera alcance orientacao e parede",
       [] {
         auto s = fixture();
         BehaviorRuntime b;
         b.reset(s);
         const Vector3 eye{0, 1.5f, 2};
         Camera3D c{eye, {0, 1.5f, 0}, {0, 1, 0}, 70, CAMERA_PERSPECTIVE};
         auto w = buildPhysicsWorld(s);
         require(b.focus(s, c, eye, w.get()) == "switch",
                 "Nao encontrou alvo.");
         c.target = {0, 1.5f, 4};
         require(b.focus(s, c, eye, w.get()).empty(), "Interagiu de costas.");
         c.target = {0, 1.5f, 0};
         require(b.focus(s, c, {0, 1.5f, 8}, w.get()).empty(),
                 "Ignorou alcance do jogador.");
         auto wall = s.objects[0];
         wall.id = "wall";
         wall.behavior.reset();
         wall.position.z = 1;
         wall.boxCollider.size = {3, 3, .2f};
         s.objects.push_back(wall);
         w = buildPhysicsWorld(s);
         require(b.focus(s, c, eye, w.get()).empty(),
                 "Interagiu atraves da parede.");
       }},
      {"mira respeita transformacao de pai e terceira pessoa",
       [] {
         auto s = fixture();
         SceneObject p;
         p.id = "parent";
         p.name = "Grupo";
         p.group = true;
         p.position.x = 4;
         s.objects.push_back(p);
         s.objects[0].parent = "parent";
         BehaviorRuntime b;
         b.reset(s);
         Camera3D c{{4, 2, 5}, {4, 1.5f, 0}, {0, 1, 0}, 70, CAMERA_PERSPECTIVE};
         require(b.focus(s, c, {4, 1.5f, 2}, nullptr) == "switch",
                 "Mira ignorou hierarquia ou alcance a partir do jogador.");
       }},
      {"lote fisico completo nao repete historico truncado",
       [] {
         auto s = fixture();
         s.objects[0].boxCollider.sensor = true;
         for (int i = 0; i < 70; ++i) {
           auto o = s.objects[0];
           o.id = "sensor" + std::to_string(i);
           o.behavior.reset();
           s.objects.push_back(o);
         }
         auto w = buildPhysicsWorld(s);
         w->updateTriggers({0, .7f, 0}, .3f, 1.8f);
         require(w->events().size() == 64 && w->triggerChanges().size() == 71,
                 "Lote perdeu eventos ao truncar historico.");
         w->updateTriggers({0, .7f, 0}, .3f, 1.8f);
         require(w->triggerChanges().empty() && w->events().size() == 64,
                 "Repetiu permanencia.");
       }},
      {"sessao executa entrada saida e restaura autoria",
       [] {
         auto s = fixture();
         s.spawn = {0, 0, 0};
         auto &o = s.objects[0];
         o.boxCollider.sensor = true;
         o.behavior->interactable = false;
         o.behavior->rules = {{true,
                               BehaviorEvent::Enter,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::LightOn, "lamp"}}},
                              {true,
                               BehaviorEvent::Exit,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::LightOff, "lamp"}}}};
         game::SceneSession session;
         session.reset(s, sceneCollisions(s));
         require(session.renderDocument().objects[1].pointLight->enabled,
                 "Entrada inicial nao executou.");
         for (int i = 0; i < 70; ++i)
           session.update(1.f / 60, {{1, 0, 0}});
         require(!session.renderDocument().objects[1].pointLight->enabled &&
                     !s.objects[1].pointLight->enabled,
                 "Saida nao executou ou alterou autoria.");
         session.reset(s, sceneCollisions(s));
         require(session.renderDocument().objects[1].pointLight->enabled,
                 "Reiniciar nao restaurou gatilho.");
       }},
      {"acoes sonoras iniciam reiniciam e param fonte sem dispositivo",
       [&] {
         auto s = fixture();
         auto &o = s.objects[0];
         o.audioSource.emplace();
         o.audioSource->file = wav;
         o.audioSource->autoPlay = false;
         o.boxCollider.sensor = true;
         o.behavior->interactable = false;
         o.behavior->rules = {{true,
                               BehaviorEvent::Enter,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::PlaySound, {}}}},
                              {true,
                               BehaviorEvent::Exit,
                               BehaviorCondition::Always,
                               {{BehaviorActionType::StopSound, {}}}}};
         s.spawn = {0, 0, 0};
         game::SceneSession session;
         session.reset(s, sceneCollisions(s));
         require(session.audioVoices() == 1 && !IsAudioDeviceReady(),
                 "Nao iniciou som ou abriu dispositivo.");
         for (int i = 0; i < 70; ++i)
           session.update(1.f / 60, {{1, 0, 0}});
         require(session.audioVoices() == 0, "Nao parou fonte.");
         session.clear();
         require(session.audioVoices() == 0, "Clear manteve voz.");
       }},
      {"reset invalido preserva sessao em andamento", [] {
         auto s = fixture();
         game::SceneSession session;
         session.reset(s, sceneCollisions(s));
         auto bad = s;
         bad.objects[0].behavior->rules[0].actions[0].target = "missing";
         require(fails([&] { session.reset(bad, sceneCollisions(bad)); }) &&
                     session.physics() &&
                     session.renderDocument().objects.size() == 2,
                 "Reset invalido descartou sessao.");
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++failures;
      std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
    }
  std::cout << cases.size() - failures << '/' << cases.size()
            << " verificacoes de comportamentos passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-behavior-", 0) == 0)
    fs::remove_all(root);
  return failures ? 1 : 0;
}
