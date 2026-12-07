#include "engine/SceneBehavior.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace engine {
namespace {
const SceneObject *find(const SceneDocument &s, const std::string &id) {
  const auto it = std::find_if(s.objects.begin(), s.objects.end(),
                               [&](const auto &o) { return o.id == id; });
  return it == s.objects.end() ? nullptr : &*it;
}
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
bool lightAction(BehaviorActionType t) {
  return int(t) <= int(BehaviorActionType::LightOff);
}
bool soundAction(BehaviorActionType t) {
  return t == BehaviorActionType::PlaySound ||
         t == BehaviorActionType::StopSound;
}
} // namespace
const char *behaviorEventName(BehaviorEvent e) {
  static const char *names[]{"Interagir", "Entrar no gatilho",
                             "Sair do gatilho"};
  return int(e) >= 0 && int(e) < 3 ? names[int(e)] : "Evento invalido";
}
const char *behaviorActionName(BehaviorActionType a) {
  static const char *names[]{
      "Alternar luz", "Acender luz",     "Apagar luz",
      "Tocar som",    "Parar som",       "Alternar estado",
      "Ligar estado", "Desligar estado", "Trocar cena"};
  return int(a) >= 0 && int(a) < 9 ? names[int(a)] : "Acao invalida";
}
void validateBehaviors(const SceneDocument &s) {
  int count = 0;
  for (const auto &o : s.objects)
    if (o.behavior) {
      const auto &b = *o.behavior;
      check(++count <= 256,
            "Limite de 256 componentes Comportamento por cena.");
      check(std::isfinite(b.reach) && b.reach >= .5f && b.reach <= 6 &&
                std::isfinite(b.cooldown) && b.cooldown >= 0 &&
                b.cooldown <= 60,
            "Alcance de interacao deve ser 0,5-6 m e intervalo 0-60 s.");
      check(b.prompt.size() <= 96 &&
                b.prompt.find_first_of("\r\n\t") == std::string::npos &&
                b.prompt.find('\0') == std::string::npos,
            "Texto de interacao deve ter ate 96 bytes, sem quebras de linha.");
      check(b.rules.size() <= 8, "Limite de oito regras por comportamento.");
      for (const auto &r : b.rules) {
        check(int(r.event) >= 0 && int(r.event) <= 2 && int(r.condition) >= 0 &&
                  int(r.condition) <= 2,
              "Evento ou condicao de comportamento desconhecido.");
        check(r.requiredItem.size()<=96 && r.requiredItem.find_first_of("\r\n\t") == std::string::npos && r.requiredItem.find('\0')==std::string::npos, "Definicao de item invalida.");
        check(r.actions.size() <= 8, "Limite de oito acoes por regra.");
        for (const auto &a : r.actions)
          check(int(a.type) >= 0 && int(a.type) <= 8 &&
                    a.target.size() <= 512 && a.entry.size() < 128 &&
                    (a.scene.empty() || a.scene.is_absolute()),
                "Acao ou alvo de comportamento invalido.");
      }
    }
}
std::vector<std::string> behaviorProblems(const SceneDocument &s,
                                          const std::string &object) {
  std::vector<std::string> out;
  for (const auto &o : s.objects)
    if ((object.empty() || o.id == object) && o.behavior &&
        o.behavior->enabled) {
      const auto &b = *o.behavior;
      for (std::size_t i = 0; i < b.rules.size(); ++i) {
        const auto &r = b.rules[i];
        if (!r.enabled)
          continue;
        const auto prefix = o.name + " / regra " + std::to_string(i + 1) + ": ";
        if (r.event != BehaviorEvent::Interact &&
            (!o.collision || !o.boxCollider.enabled || !o.boxCollider.sensor))
          out.push_back(prefix +
                        "evento exige Colisao ativa marcada como Gatilho.");
        if (r.event == BehaviorEvent::Interact && !b.interactable)
          out.push_back(
              prefix +
              "habilite Permitir interacao ou desative esta regra.");
        if (r.actions.empty())
          out.push_back(prefix + "adicione uma acao ou desative a regra.");
        for (const auto &a : r.actions) {
          if (a.type == BehaviorActionType::ChangeScene) {
            if (a.scene.empty())
              out.push_back(prefix + "escolha a cena de destino.");
            if (r.event == BehaviorEvent::Exit)
              out.push_back(prefix + "Trocar cena aceita Interagir ou Entrar, "
                                     "para evitar retorno durante a saida.");
            continue;
          }
          const auto *t = find(s, a.target.empty() ? o.id : a.target);
          if (!t)
            out.push_back(prefix + "alvo ausente (" + a.target +
                          "). Selecione outro alvo.");
          else if (lightAction(a.type) && !t->pointLight)
            out.push_back(prefix + t->name + " precisa de Luz pontual.");
          else if (soundAction(a.type) &&
                   (!t->audioSource ||
                    (a.type == BehaviorActionType::PlaySound &&
                     (!t->audioSource->enabled ||
                      t->audioSource->file.empty()))))
            out.push_back(prefix + t->name +
                          " precisa de Fonte sonora ativa com WAV para tocar.");
          else if (!lightAction(a.type) && !soundAction(a.type) &&
                   (!t->behavior || !t->behavior->enabled))
            out.push_back(
                prefix + t->name +
                " precisa de Comportamento ativo para guardar estado.");
        }
      }
    }
  return out;
}
void preflightBehaviors(const SceneDocument &s) {
  validateBehaviors(s);
  const auto errors = behaviorProblems(s);
  if (!errors.empty())
    throw std::runtime_error(
        "Comportamento: " + errors.front() +
        (errors.size() > 1 ? " (e mais " + std::to_string(errors.size() - 1) +
                                 " problema(s))."
                           : ""));
}
bool sameBehavior(const std::optional<BehaviorOptions> &a,
                  const std::optional<BehaviorOptions> &b) {
  if (bool(a) != bool(b))
    return false;
  if (!a)
    return true;
  if (a->enabled != b->enabled || a->interactable != b->interactable ||
      a->initialState != b->initialState || a->once != b->once ||
      a->playerOnly != b->playerOnly || a->prompt != b->prompt ||
      a->reach != b->reach || a->cooldown != b->cooldown ||
      a->rules.size() != b->rules.size())
    return false;
  for (std::size_t i = 0; i < a->rules.size(); ++i) {
    const auto &x = a->rules[i], &y = b->rules[i];
    if (x.enabled != y.enabled || x.event != y.event ||
        x.condition != y.condition || x.requiredItem != y.requiredItem || x.actions.size() != y.actions.size())
      return false;
    for (std::size_t j = 0; j < x.actions.size(); ++j)
      if (x.actions[j].type != y.actions[j].type ||
          x.actions[j].target != y.actions[j].target ||
          x.actions[j].scene != y.actions[j].scene ||
          x.actions[j].entry != y.actions[j].entry)
        return false;
  }
  return true;
}
void remapBehavior(SceneObject &o,
                   const std::unordered_map<std::string, std::string> &ids,
                   bool internal) {
  if (!o.behavior)
    return;
  for (auto &r : o.behavior->rules)
    for (auto &a : r.actions)
      if (a.type != BehaviorActionType::ChangeScene && !a.target.empty()) {
        const auto it = ids.find(a.target);
        if (it != ids.end())
          a.target = it->second;
        else
          check(!internal, "Prefab: inclua na selecao todos os alvos do "
                           "Comportamento (inclusive regras desativadas).");
      }
}
void BehaviorRuntime::restoreSnapshot(const Snapshot &snapshot, const SceneDocument &scene) {
  BehaviorRuntime next;next.reset(scene);
  check(std::isfinite(snapshot.time) && snapshot.time>=0 && snapshot.time<=1e9 && snapshot.states.size()==next.states_.size(),"Estado salvo de comportamento incompativel.");
  for(const auto &entry:snapshot.states) {
    check(next.states_.count(entry.first)!=0,"Mecanismo salvo ausente na cena.");
    for(auto ready:entry.second.ready)check(std::isfinite(ready)&&ready>=0&&ready<=snapshot.time+61,"Intervalo salvo invalido.");
  }
  next.states_=snapshot.states;next.time_=snapshot.time;*this=std::move(next);
}
void BehaviorRuntime::record(std::string message) {
  if (log_.size() == 12)
    log_.erase(log_.begin());
  log_.push_back(std::move(message));
}
void BehaviorRuntime::reset(const SceneDocument &s) {
  preflightBehaviors(s);
  states_.clear();
  log_.clear();
  traces_.clear();
  time_ = 0;
  events_ = actions_ = 0;
  for (const auto &o : s.objects)
    if (o.behavior && o.behavior->enabled)
      states_[o.id].on = o.behavior->initialState;
}
void BehaviorRuntime::beginFrame(float dt) {
  time_ += std::clamp(std::isfinite(dt) ? dt : 0.f, 0.f, .1f);
  events_ = actions_ = 0;
}
bool BehaviorRuntime::state(const std::string &id) const {
  const auto it = states_.find(id);
  return it != states_.end() && it->second.on;
}
void BehaviorRuntime::restoreFrom(const BehaviorRuntime &previous,
                                  const SceneDocument &scene) {
  for (const auto &o : scene.objects)
    if (o.behavior && o.behavior->enabled) {
      const auto found = previous.states_.find(o.id);
      if (found != previous.states_.end())
        states_[o.id] = found->second;
    }
  time_ = previous.time_;
  log_ = previous.log_;
  traces_ = previous.traces_;
}
bool BehaviorRuntime::dispatch(SceneDocument &s, const std::string &id,
                               BehaviorEvent event, const std::string &actor,
                               const SoundAction &sound,
                               const TravelAction &travel,
                               const std::function<bool(const std::string &)> &hasItem) {
  auto it = states_.find(id);
  if (it == states_.end())
    return false;
  const auto *o = find(s, id);
  if (!o || !o->behavior || !o->behavior->enabled)
    return false;
  const auto &b = *o->behavior;
  auto &status = it->second;
  const char *blocked=nullptr;
  if(event==BehaviorEvent::Interact && !b.interactable) blocked="Interacao desabilitada";
  else if(b.playerOnly && actor!="@player") blocked="Exige o jogador";
  else if(b.once && status.used) blocked="Uso unico ja consumido";
  else if(time_+1e-7<status.ready.at(std::size_t(event))) blocked="Intervalo entre ativacoes";
  if (!blocked && ++events_ > 128) {
    if (events_ == 129)
      record("Limite de 128 eventos/quadro atingido; excedentes ignorados.");
    return false;
  }
  const bool before = status.on;
  bool ran = false;
  for (size_t index=0; index<b.rules.size(); ++index) {
      const auto &r=b.rules[index];
      if (r.event!=event) continue;
      const auto trace=[&](const BehaviorAction &action,const char *result) {
        if(traces_.size()>=128) traces_.pop_front();
        const auto target=action.type==BehaviorActionType::ChangeScene ? action.scene.filename().u8string()
                         : action.target.empty() ? id : action.target;
        traces_.push_back({id,target,result,event,index+1,r.condition,before,action.type});
      };
      const char *reason=blocked;
      if(!reason && !r.enabled) reason="Regra desabilitada";
      if(!reason && ((r.condition==BehaviorCondition::On && !before) ||
                     (r.condition==BehaviorCondition::Off && before))) reason="Condicao nao satisfeita";
      if (!reason && !r.requiredItem.empty() && (actor != "@player" || !hasItem || !hasItem(r.requiredItem)))
        reason="Item necessario ausente";
      if(reason) {
        for(const auto &action:r.actions) trace(action,reason);
        continue;
      }
      for (const auto &a : r.actions) {
        if (++actions_ > 256) {
          if (actions_ == 257)
            record(
                "Limite de 256 acoes/quadro atingido; excedentes ignorados.");
          trace(a,"Limite de acoes do quadro");
          break;
        }
        if (a.type == BehaviorActionType::ChangeScene) {
          if (actor == "@player" && travel && travel(a)) {
            status.used = true;
            status.ready.at(std::size_t(event)) = time_ + b.cooldown;
            trace(a,"Transicao solicitada");
            record(o->name + ": transicao solicitada");
            return true;
          }
          trace(a,"Transicao recusada");
          continue;
        }
        const auto target = a.target.empty() ? id : a.target;
        auto found =
            std::find_if(s.objects.begin(), s.objects.end(),
                         [&](const auto &v) { return v.id == target; });
        if (found == s.objects.end()) {
          trace(a,"Alvo ausente");
          record("Alvo ausente: " + target);
          continue;
        }
        if (lightAction(a.type) && found->pointLight) {
          auto &enabled = found->pointLight->enabled;
          enabled = a.type == BehaviorActionType::ToggleLight
                        ? !enabled
                        : a.type == BehaviorActionType::LightOn;
        } else if (soundAction(a.type) && found->audioSource) {
          if (sound)
            sound(target, a.type == BehaviorActionType::PlaySound);
        } else if (int(a.type) >= int(BehaviorActionType::ToggleState) &&
                   states_.count(target)) {
          auto &on = states_.at(target).on;
          on = a.type == BehaviorActionType::ToggleState
                   ? !on
                   : a.type == BehaviorActionType::StateOn;
        } else {
          trace(a,"Componente indisponivel");
          record("Componente do alvo indisponivel: " + target);
          continue;
        }
        trace(a,"Executada");
        ran = true;
      }
    }
  if (ran) {
    status.used = true;
    status.ready.at(std::size_t(event)) = time_ + b.cooldown;
    record(o->name + ": " + behaviorEventName(event) +
           (status.on ? " | ligado" : " | desligado"));
  }
  return ran;
}
std::string BehaviorRuntime::focus(const SceneDocument &s, Camera3D camera,
                                   Vector3 eye,
                                   const CollisionWorld *physics) const {
  if (states_.empty())
    return {};
  const SceneGraph graph(s);
  float nearest = 100000;
  std::string result;
  for (std::size_t i = 0; i < s.objects.size(); ++i) {
    const auto &o = s.objects[i];
    if (!o.behavior || !o.behavior->enabled || !o.behavior->interactable ||
        !states_.count(o.id) || (o.behavior->once && states_.at(o.id).used))
      continue;
    if (std::none_of(o.behavior->rules.begin(), o.behavior->rules.end(),
                     [](const auto &r) {
                       return r.enabled && r.event == BehaviorEvent::Interact;
                     }))
      continue;
    const auto distance = interactionDistance(s, o, graph.world(i), camera, eye, o.behavior->reach, physics);
    if (distance && *distance < nearest) { nearest = *distance; result = o.id; }
  }
  return result;
}
} // namespace engine
