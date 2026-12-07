#include "engine/AssetLibrary.hpp"
#include "game/SceneSession.hpp"
#include "game/SceneInterface.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
namespace game {
namespace {
std::vector<std::string> hidePickup(engine::SceneDocument &runtime,
                                    const std::string &id) {
  const engine::SceneGraph graph(runtime);
  const auto ids = graph.subtree({id});
  for (const auto &part : ids) {
    auto &o = runtime.objects[graph.index(part)];
    o.modelEnabled = false;
    o.boxCollider.enabled = false;
    if (o.rigidBody)
      o.rigidBody->enabled = false;
    o.pointLight.reset();
    o.audioSource.reset();
    o.behavior.reset();
    if (o.collectible)
      o.collectible->enabled = false;
  }
  return ids;
}
} // namespace
SceneSession::SceneSession() { camera_.toggleMode(); }
bool SceneSession::requestTravel(const engine::BehaviorAction &action) {
  if (travelGrace_ > 0 || travelRequest_)
    return false;
  travelRollback_ = behaviors_;
  travelRequest_ = action;
  return true;
}
std::optional<engine::BehaviorAction> SceneSession::takeTravelRequest() {
  auto request = std::move(travelRequest_);
  travelRequest_.reset();
  return request;
}
void SceneSession::rejectTravel() {
  if (travelRollback_)
    behaviors_ = std::move(*travelRollback_);
  travelRollback_.reset();
  travelRequest_.reset();
}
SceneVisit SceneSession::visit() const {
  SceneVisit out;
  out.behaviors = behaviors_;
  out.collected = collected_;
  out.elapsed = elapsed_;
  for (const auto &o : runtime_.objects)
    if (o.rigidBody && o.rigidBody->enabled)
      if (const auto state = physics_->bodyState(o.id))
        out.bodies[o.id] = *state;
  for (const auto &o : runtime_.objects) {
    if (o.pointLight)
      out.lights[o.id] = o.pointLight->enabled;
    if (o.audioSource && o.audioSource->looping)
      out.loops[o.id] = audioSources_.count(o.id) != 0;
  }
  return out;
}
SceneSession::PreparedMedia SceneSession::prepareMedia(const engine::SceneDocument &document) {
  auto bank = engine::loadSceneAudio(document);
  std::string hash;
  if (document.character && std::filesystem::file_size(document.character->model)<=64*1024*1024)
    hash=engine::modelFileHash(document.character->model);
  return {std::move(bank), std::move(hash)};
}
void SceneSession::reset(const engine::SceneDocument &document,
                         const engine::Scene &scene,
                         const engine::SceneArrival *arrival,
                         const SceneVisit *visit,
                         const PlayerProgress *progress, PreparedMedia *media) {
  const auto loadStart=GetTime();
  engine::preflightCollectibles(document);
  const auto cameraState = camera_.state();
  const float volume = audioMixer_.master();
  engine::BehaviorRuntime behavior;
  behavior.reset(document);
  if (visit)
    behavior.restoreFrom(visit->behaviors, document);
  auto prepared = media ? std::move(*media) : prepareMedia(document);
  auto &bank = prepared.audio;
  auto &hash = prepared.characterHash;
  std::error_code modelError;
  const bool reuse=character_ && document.character && !hash.empty() && hash==characterHash_ &&
      std::filesystem::equivalent(character_->resourcePath(), document.character->model, modelError) && character_->height()==document.character->height;
  std::unique_ptr<CharacterPlayer> character;
  if (reuse) engine::validateCharacterBindings(*document.character,character_->info());
  else if (document.character) character=std::make_unique<CharacterPlayer>(*document.character);
  auto runtime = document;
  const auto collected = visit ? visit->collected : std::set<std::string>{};
  for (const auto &o : document.objects)
    if (o.collectible && collected.count(o.id))
      hidePickup(runtime, o.id);
  auto world = engine::buildPhysicsWorld(runtime);
  if (visit) {
    world->restoreBodies(visit->bodies);
    world->writeTransforms(runtime);
  }
  engine::PlayerCamera savedCamera;
  Inventory savedInventory(16);
  if (progress && (!savedCamera.restore(progress->camera) ||
                   !savedInventory.restoreSlots(progress->slots)))
    throw std::runtime_error("Jogador/inventario salvo invalido.");
  if (visit)
    for (auto &o : runtime.objects)
      if (o.pointLight) {
        const auto it = visit->lights.find(o.id);
        if (it != visit->lights.end())
          o.pointLight->enabled = it->second;
      }
  auto collisions = scene;
  collisions.collisionWorld = world;
  engine::CharacterController player(explorationMovement());
  const auto start = arrival ? arrival->position : document.spawn;
  player.reset(start);
  if (progress) {
    if (!player.restore(progress->player))
      throw std::runtime_error("Jogador salvo invalido.");
  } else
    player.update({}, 1.f / 120, collisions.solids, nullptr,
                  document.water && document.water->enabled
                      ? &document.water->surface
                      : nullptr,
                  world);
  world->updateTriggers(player.position(), .3f,
                        player.crouched() ? 1.3f : 1.8f);
  audioOutput_.reset();
  audioMixer_.clear();
  audioSources_.clear();
  audioError_.clear();
  audioBank_ = std::move(bank);
  audioMixer_.groupVolumes(document.audio ? document.audio->groups : engine::defaultGroupVolumes);
  audioMixer_.master(document.audio ? document.audio->master : .7f);
  if (reuse) {
    character_->configure(*document.character);
    character_->restartPlayback();
  } else character_ = std::move(character);
  characterHash_=std::move(hash);
  physics_ = std::move(world);
  runtime_ = std::move(runtime);
  collected_ = collected;
  if (progress)
    inventory_ = std::move(savedInventory);
  else if (!arrival)
    inventory_.clear();
  inventoryOpen_ = false;
  inventoryView_.reset();
  pickupFocus_ = false;
  pickupMessage_.clear();
  pickupMessageTime_ = 0;
  behaviors_ = std::move(behavior);
  debugSource_.clear();
  debugOffset_=0;
  interactionTarget_.clear();
  travelRequest_.reset();
  travelRollback_.reset();
  travelGrace_ = arrival ? .35f : 0;
  elapsed_ = visit ? visit->elapsed : 0;
  scene_ = std::move(collisions);
  refreshSolids();
  player_ = std::move(player);
  modelPrepared_ = false;
  camera_.resetOrientation();
  forward_ = {0, 0, -1};
  spawn_ = start;
  if (arrival) {
    auto state = cameraState;
    state.yaw = arrival->yaw;
    camera_.restore(state);
    forward_ = camera_.horizontalForward();
    audioMixer_.master(volume);
  }
  if (progress) {
    camera_ = savedCamera;
    forward_ = progress->forward;
    audioMixer_.master(progress->volume);
  }
  actionAudio_.reset(player_.position(), player_.grounded(),
                     int(player_.waterState()));
  stepSerial_ = 0;
  engine::SceneGraph graph(runtime_);
  for (std::size_t i = 0; i < runtime_.objects.size(); ++i) {
    const auto &o = runtime_.objects[i];
    if (!o.audioSource || !o.audioSource->enabled || !o.audioSource->autoPlay ||
        o.audioSource->file.empty())
      continue;
    const auto &a = *o.audioSource;
    audioSources_[o.id] = audioMixer_.play(
        audioBank_.at(std::filesystem::weakly_canonical(a.file)), a.volume,
        a.looping, a.spatial, Vector3Transform({}, graph.world(i)),
        a.minDistance, a.range,1,engine::sourceGroup(a));
  }
  if (visit)
    for (const auto &o : runtime_.objects)
      if (o.audioSource && o.audioSource->looping) {
        const auto it = visit->loops.find(o.id);
        if (it != visit->loops.end())
          behaviorSound(o.id, it->second);
      }
  enableAudio(audioEnabled_);
  if (!visit)
    triggerBehaviors();
  animationVelocity_={}; animationDt_=0; previousContacts_={};
  animator_.reset();
  animator_.update(player_.position(), forward_, {}, player_.grounded(), false,
                   0, scene_);
  if (character_)
    character_->update(player_.position(), forward_, {}, player_.grounded(), 0,
                       0, scene_);
  timings_={};timings_.loadMs=(GetTime()-loadStart)*1000;
}
void SceneSession::update(float dt, engine::MovementInput input, Vector2 look,
                          float zoom, bool toggle, bool interact) {
  if (inventoryOpen_)
    return;
  // Physics, animation and contact diagnostics share the elapsed simulation time.
  dt = std::clamp(dt, 0.f, .1f);
  const auto updateStart=GetTime();
  pickupMessageTime_ =
      std::max(0.f, pickupMessageTime_ - dt);
  behaviors_.beginFrame(dt);
  travelGrace_ = std::max(0.f, travelGrace_ - dt);
  modelPrepared_ = false;
  elapsed_ += dt;
  camera_.rotate(look);
  camera_.zoom(zoom);
  if (toggle)
    camera_.toggleMode();
  input.direction =
      Vector3Add(Vector3Scale(camera_.horizontalForward(), input.direction.z),
                 Vector3Scale(camera_.horizontalRight(), input.direction.x));
  const auto previous = player_.position();
  const auto physicsStart=GetTime();
  float remaining = dt;
  while (remaining > .000001f) {
    const float step = std::min(remaining, 1.f / 120);
    player_.update(input, step, scene_.solids, nullptr,
                   runtime_.water && runtime_.water->enabled
                       ? &runtime_.water->surface
                       : nullptr,
                   scene_.collisionWorld);
    if (physics_) {
      physics_->step(step);
      physics_->updateTriggers(player_.position(), .3f,
                               player_.crouched() ? 1.3f : 1.8f);
      triggerBehaviors();
    }
    input.jumpPressed = input.jumpReleased = false;
    remaining -= step;
  }
  if (physics_)
    physics_->writeTransforms(runtime_);
  timings_.physicsMs=(GetTime()-physicsStart)*1000;
  interactionTarget_ = behaviors_.focus(runtime_, camera(),
                                        player_.eyePosition(), physics_.get());
  float pickupDistance = 100000;
  const auto pickup =
      engine::collectibleFocus(runtime_, camera(), player_.eyePosition(),
                               physics_.get(), &pickupDistance);
  pickupFocus_ = false;
  if (!pickup.empty()) {
    bool prefer = interactionTarget_.empty() || interactionTarget_ == pickup;
    if (!prefer) {
      const engine::SceneGraph graph(runtime_);
      const auto &b = runtime_.objects[graph.index(interactionTarget_)];
      const auto behaviorHit = engine::interactionDistance(
          runtime_, b, graph.world(b.id), camera(), player_.eyePosition(),
          b.behavior->reach, physics_.get());
      prefer = !behaviorHit || pickupDistance <= *behaviorHit;
    }
    if (prefer) {
      interactionTarget_ = pickup;
      pickupFocus_ = true;
    }
  }
  if (interact && pickupFocus_)
    collectFocused();
  else if (interact && !interactionTarget_.empty())
    behaviors_.dispatch(
        runtime_, interactionTarget_, engine::BehaviorEvent::Interact,
        "@player", [&](const auto &id, bool play) { behaviorSound(id, play); },
        [&](const auto &action) { return requestTravel(action); },
        [&](const auto &definition) { return inventory_.hasDefinition(definition); });
  auto velocity = Vector3Scale(Vector3Subtract(player_.position(), previous),
                               1 / std::max(dt, .00001f));
  if (Vector3Length({velocity.x, 0, velocity.z}) > .01f) {
    const float yaw = std::atan2(forward_.x, forward_.z);
    const float target = std::atan2(velocity.x, velocity.z);
    const float angle =
        yaw + std::remainder(target - yaw, 2 * PI) * (1 - std::exp(-12 * dt));
    forward_ = {std::sin(angle), 0, std::cos(angle)};
  }
  velocity.y = player_.verticalVelocity();
  animationVelocity_=velocity;
  animationDt_=dt;
  for(int i=0;i<2;++i) {
    previousContacts_[i]=footContact(i);
    previousAnkles_[i]=ankle(i);
  }
  const auto animationStart=GetTime();
  animator_.update(player_.position(), forward_, velocity, player_.grounded(),
                   player_.waterState() == engine::WaterState::Swimming, dt,
                   scene_, player_.crouchAmount());
  if (character_)
    character_->update(player_.position(), forward_, velocity,
                       player_.grounded(), player_.crouchAmount(), dt, scene_,
                       player_.waterState() == engine::WaterState::Swimming);
  timings_.animationMs=(GetTime()-animationStart)*1000;
  updateAudio(dt);
  if (player_.position().y < spawn_.y - 40) {
    player_.reset(spawn_);
    actionAudio_.reset(player_.position(), player_.grounded(),
                       int(player_.waterState()));
    animator_.reset();
  }
  timings_.updateMs=(GetTime()-updateStart)*1000;
}
Vector3 SceneSession::ankle(int side) const {
  return character_ ? character_->boneWorld(character_->info().leg[side][2])
                    : animator_.pose().nativeSkin[side==0 ? 11 : 18].position;
}
bool SceneSession::footContact(int side) const {
  return character_ ? character_->footContact(side) : animator_.pose().ankleContact[side];
}
SceneSession::Locomotion SceneSession::locomotion() const {
  Locomotion out;
  const auto &pose=animator_.pose();
  out.velocity=animationVelocity_;
  out.clipContacts=character_ ? int(character_->footsteps().size()) : 0;
  out.stepSounds=stepSerial_;
  out.grounded=player_.grounded();
  out.swimming=waterState()==engine::WaterState::Swimming;
  out.ik=!character_ || character_->usesFootIK();
  out.clip=character_ ? character_->clipName() : pose.clipMix;
  out.phase=character_ ? character_->clipPhase() : pose.gaitPhase;
  out.state=character_ ? character_->state() : !out.grounded ? 3 :
            player_.crouched() ? (pose.locomotion>.5f ? 5 : 4) :
            pose.locomotion<.5f ? 0 : pose.runWeight>.5f ? 2 : 1;
  for(int i=0;i<2;++i) {
    auto &f=out.feet[i];
    f.ankle=ankle(i);
    f.contact=footContact(i);
    if(f.contact && previousContacts_[i] && animationDt_>0) {
      const auto d=Vector3Subtract(f.ankle,previousAnkles_[i]);
      f.horizontalSpeed=std::hypot(d.x,d.z)/animationDt_;
    }
  }
  return out;
}
void SceneSession::drawPlayerCollider() const {
  const auto p=player_.position();const float height=player_.crouched()?1.3f:1.8f;
  DrawCapsuleWires(Vector3Add(p,{0,.3f,0}),Vector3Add(p,{0,height-.3f,0}),.3f,4,8,GREEN);
}
Camera3D SceneSession::camera() const {
  return camera_.view(player_.eyePosition(), scene_.solids, nullptr,
                      scene_.collisionWorld.get());
}
void SceneSession::draw(Shader shader, bool shadowPass) const {
  if (!shadowPass && !camera_.thirdPerson())
    return;
  if (character_) {
    character_->draw(shader);
    return;
  }
  if (!modelPrepared_) {
    model_.update(animator_.pose());
    modelPrepared_ = true;
  }
  model_.draw(shader);
}
void SceneSession::enableAudio(bool enabled) {
  audioEnabled_ = enabled;
  if (!enabled || audioBank_.empty()) {
    audioOutput_.reset();
    return;
  }
  if (!audioOutput_) {
    audioOutput_ = std::make_unique<engine::AudioOutput>();
    if (!audioOutput_->start())
      audioError_ = audioOutput_->error();
  }
}
void SceneSession::pauseAudio(bool value) {
  if (audioOutput_)
    audioOutput_->pause(value);
}
void SceneSession::updateAudio(float dt) {
  if (audioBank_.empty())
    return;
  engine::SceneGraph graph(runtime_);
  for (const auto &entry : audioSources_)
    audioMixer_.position(
        entry.second,
        Vector3Transform({}, graph.world(graph.index(entry.first))));
  const auto events = actionAudio_.update(
      player_.position(), player_.grounded(), player_.verticalVelocity(),
      int(player_.waterState()), dt, character_ ? int(character_->footsteps().size()) : -1);
  if (runtime_.audio)
    for (auto cue : events) {
      const bool step = cue == engine::AudioCue::Grass || cue == engine::AudioCue::Wade;
      if (cue == engine::AudioCue::Grass) {
        auto surface = runtime_.audio->terrainSurface;
        const auto id = physics_ ? physics_->groundObject(player_.position())
                                 : std::string{};
        for (const auto &o : runtime_.objects)
          if (o.id == id) {
            surface = o.boxCollider.surface;
            break;
          }
        cue = engine::AudioCue(int(surface));
      }
      const auto &c = runtime_.audio->cues[int(cue)];
      if (!c.file.empty()) {
        float gain = c.volume, rate = 1;
        if (step) {
          // Subtle, deterministic variation avoids identical repeated impacts.
          static constexpr float gains[]{.92f, 1.f, .96f, .89f, .98f, .94f, 1.f};
          static constexpr float rates[]{.98f, 1.02f, 1.f, 1.035f, .97f, 1.015f, .99f};
          const auto index = stepSerial_++ % 7;
          gain *= gains[index] * (player_.crouchAmount() > .5f ? .55f : 1.f);
          rate = rates[index];
        }
        audioMixer_.play(
            audioBank_.at(std::filesystem::weakly_canonical(c.file)), gain,
            false, false, {}, 1, 20, rate,engine::cueGroup(cue));
      }
    }
  audioMixer_.listener(camera());
  if (audioOutput_)
    audioOutput_->pump(audioMixer_);
}
void SceneSession::clear() {
  inventory_.clear();
  sceneKey_.clear();
  collected_.clear();
  inventoryView_.reset();
  inventoryOpen_ = false;
  pickupMessage_.clear();
  pickupMessageTime_ = 0;
  pickupFocus_ = false;
  audioOutput_.reset();
  audioMixer_.clear();
  audioBank_.clear();
  audioSources_.clear();
  player_.reset({});
  scene_ = {};
  runtime_ = {};
  behaviors_ = {};
  travelRequest_.reset();
  travelRollback_.reset();
  travelGrace_ = 0;
  interactionTarget_.clear();
  physics_.reset();
  character_.reset();
  modelPrepared_ = false;
}
void SceneSession::behaviorSound(const std::string &id, bool play) {
  const auto previous = audioSources_.find(id);
  if (previous != audioSources_.end()) {
    audioMixer_.stop(previous->second);
    audioSources_.erase(previous);
  }
  if (!play)
    return;
  const engine::SceneGraph graph(runtime_);
  const auto index = graph.index(id);
  const auto &options = runtime_.objects[index].audioSource;
  if (!options || !options->enabled || options->file.empty())
    return;
  const auto clip =
      audioBank_.find(std::filesystem::weakly_canonical(options->file));
  if (clip == audioBank_.end())
    throw std::runtime_error("Comportamento: som do alvo nao foi carregado: " +
                             id);
  const auto &a = *options;
  audioSources_[id] = audioMixer_.play(
      clip->second, a.volume, a.looping, a.spatial,
      Vector3Transform({}, graph.world(index)), a.minDistance, a.range,1,engine::sourceGroup(a));
}
void SceneSession::triggerBehaviors() {
  if (!physics_)
    return;
  for (const auto &e : physics_->triggerChanges())
    behaviors_.dispatch(
        runtime_, e.trigger,
        e.entered ? engine::BehaviorEvent::Enter : engine::BehaviorEvent::Exit,
        e.other, [&](const auto &id, bool play) { behaviorSound(id, play); },
        [&](const auto &action) { return requestTravel(action); },
        [&](const auto &definition) { return inventory_.hasDefinition(definition); });
}
void SceneSession::toggleBehaviorDebug() {
  behaviorDebug_=!behaviorDebug_;
  debugSource_=interactionTarget_;
  debugOffset_=0;
}
void SceneSession::browseBehaviorDebug(int objectStep,int historyStep) {
  if(!behaviorDebug_ || (!objectStep && !historyStep)) return;
  const auto &entries=behaviors_.traces();
  if(debugSource_.empty() && !entries.empty()) debugSource_=entries.back().source;
  if(objectStep) {
    std::vector<std::string> ids;
    for(const auto &o:runtime_.objects) if(o.behavior) ids.push_back(o.id);
    if(ids.empty()) return;
    auto it=std::find(ids.begin(),ids.end(),debugSource_);
    int index=it==ids.end() ? (objectStep>0?-1:0) : int(it-ids.begin());
    debugSource_=ids[(index+objectStep+int(ids.size()))%int(ids.size())];
    debugOffset_=0;
  }
  const auto count=std::count_if(entries.begin(),entries.end(),[&](const auto &e){return e.source==debugSource_;});
  debugOffset_=std::clamp(int(debugOffset_)+historyStep,0,std::max(0,int(count)-1));
}
void SceneSession::drawBehaviorHud(int width, int height) const {
  if (inventoryOpen_ || width < 200 || height < 140)
    return;
  if (!inventoryTheme_)inventoryTheme_=std::make_unique<UiTheme>();
  const auto &ui=interface();
  drawSceneInterface(ui,hudData(),*inventoryTheme_,width,height,controls);
  if (ui.interaction && !interactionTarget_.empty())
    for (const auto &o : runtime_.objects)
      if (o.id == interactionTarget_ && (o.behavior || o.collectible)) {
        const auto label =
            ("[" + engine::bindingLabel(controls.key(engine::Action::Interact)) + "] ") + (pickupFocus_ && o.collectible
                                       ? "Coletar " + o.collectible->name
                                       : o.behavior->prompt);
        const auto fitted=fitInterfaceText(label,*inventoryTheme_,18,width-48.f);
        const float textWidth=inventoryTheme_->measure(fitted.c_str(),18);
        DrawRectangle(int(width/2-textWidth/2-12),height-112,int(textWidth+24),34,ui.panel);
        inventoryTheme_->text(fitted.c_str(),{width/2-textWidth/2,float(height)-105},18,ui.text);
      }
  if (ui.notifications && pickupMessageTime_ > 0)
    inventoryTheme_->text(fitInterfaceText(pickupMessage_,*inventoryTheme_,16,width-44.f).c_str(), {22.f,float(height)-160}, 16, ui.accent);
  if (!behaviorDebug_)
    return;
  const auto &entries=behaviors_.traces();
  const auto source=debugSource_.empty() && !entries.empty() ? entries.back().source : debugSource_;
  const auto objectLabel=[&](const std::string &id) {
    const auto it=std::find_if(runtime_.objects.begin(),runtime_.objects.end(),[&](const auto &obj){return obj.id==id;});
    return it==runtime_.objects.end() || it->name==id ? id : it->name+" ("+id+")";
  };
  const int panelWidth=std::min(width-24,650);
  int y=12;
  DrawRectangle(12,y,panelWidth,128,Fade(BLACK,.84f));
  const auto line=[&](const std::string &value,Color color) {
    const auto text=fitInterfaceText(value,*inventoryTheme_,15,panelWidth-20.f);
    inventoryTheme_->text(text.c_str(),{22.f,float(y+6)},15,color);
    y+=20;
  };
  line("Comportamentos | F6 fechar",RAYWHITE);
  line("PgUp/PgDn: objeto   |   Setas esquerda/direita: anterior/recente",LIGHTGRAY);
  line("Objeto: "+(source.empty()?"Nenhum":objectLabel(source)),RAYWHITE);
  size_t index=0;
  for(auto it=entries.rbegin();it!=entries.rend();++it) {
    if(it->source!=source || index++!=debugOffset_) continue;
    const auto condition=it->condition==engine::BehaviorCondition::Always ? "Sempre" :
                         it->condition==engine::BehaviorCondition::On ? "Ligado" : "Desligado";
    line("Regra "+std::to_string(it->rule)+" | "+engine::behaviorEventName(it->event)+" | "+condition+
         " (antes: "+(it->before?"ligado)":"desligado)"),RAYWHITE);
    line(std::string(engine::behaviorActionName(it->action))+" | Alvo: "+objectLabel(it->target),LIGHTGRAY);
    line("Resultado: "+it->result,ui.accent);
    return;
  }
  line("Sem registro para este objeto.",LIGHTGRAY);
}
PlayerProgress SceneSession::progress() const {
  PlayerProgress out;
  out.player = player_.state();
  out.camera = camera_.state();
  out.forward = forward_;
  out.volume = audioMixer_.master();
  for (std::size_t n = 0; n < inventory_.capacity(); ++n)
    out.slots[n] = inventory_.slot(n);
  return out;
}
void SceneSession::refreshSolids() {
  scene_.solids.clear();
  const engine::SceneGraph graph(runtime_);
  for (const auto &o : runtime_.objects)
    if (!o.boxCollider.sensor)
      if (const auto bounds = engine::localColliderBounds(runtime_, o))
        scene_.solids.push_back(
            {engine::matrixBounds(graph.world(o.id), *bounds), GRAY, false,
             false});
}
void SceneSession::collectFocused() {
  const engine::SceneGraph graph(runtime_);
  auto &o = runtime_.objects[graph.index(interactionTarget_)];
  if (!o.collectible || !o.collectible->enabled || collected_.count(o.id))
    return;
  const auto &c = *o.collectible;
  if (!inventory_.add({c.name, c.color, c.kind, o.id, sceneKey_, c.definition})) {
    pickupMessage_ = "Inventario cheio. O item continua no chao.";
    pickupMessageTime_ = 2.5f;
    return;
  }
  collected_.insert(o.id);
  const auto parts = hidePickup(runtime_, o.id);
  physics_->removeObjects(parts);
  for (const auto &id : parts)
    behaviorSound(id, false);
  refreshSolids();
  pickupMessage_ = "Coletado: " + c.name;
  pickupMessageTime_ = 2.5f;
  interactionTarget_.clear();
  pickupFocus_ = false;
}
engine::HudData SceneSession::hudData() const {
  return {runtime_.name,camera_.thirdPerson()?"Terceira pessoa":"Primeira pessoa",
    player_.waterState()==engine::WaterState::Swimming?("Nadando | "+engine::bindingLabel(controls.key(engine::Action::Jump))+" flutuar"):
    player_.waterState()==engine::WaterState::Wading?"Agua rasa":"",
    int(inventory_.usedSlots()),int(inventory_.capacity()),int(audioVolume()*100+.5f)};
}
bool SceneSession::triggerUiBehavior(const std::string &objectId) {
  if(objectId.empty())return false;
  const auto it=std::find_if(runtime_.objects.begin(),runtime_.objects.end(),[&](const auto &o){return o.id==objectId;});
  if(it==runtime_.objects.end()||!it->behavior)return false;
  return behaviors_.dispatch(runtime_,objectId,engine::BehaviorEvent::Interact,
    "@player",[&](const auto &id,bool play){behaviorSound(id,play);},
    [&](const auto &action){return requestTravel(action);},
    [&](const auto &definition){return inventory_.hasDefinition(definition);});
}
void SceneSession::drawInventory(int width, int height, Vector2 mouse) const {
  if (inventoryOpen_) {
    if (!inventoryTheme_)
      inventoryTheme_ = std::make_unique<UiTheme>();
    const auto custom=std::find_if(interface().screens.begin(),interface().screens.end(),[&](const auto &screen){return screen.id==activeUiScreen_;});
    if(custom!=interface().screens.end())drawAuthorScreen(*custom,interface(),*inventoryTheme_,width,height,-1,&inventory_,inventoryView_.selectedSlot());
    else inventoryView_.draw(inventory_, *inventoryTheme_,
                             {float(width), float(height)}, mouse, &interface());
  }
}
void SceneSession::drawPhysicsDebug(int width, int height) const {
  if (!physicsDebug_ || !physics_ || width < 180 || height < 140)
    return;
  const auto label = [&](const std::string &id) {
    if (id == "@player")
      return std::string("Jogador");
    for (const auto &o : runtime_.objects)
      if (o.id == id)
        return o.name.empty() ? id : o.name;
    return id;
  };
  const int panelWidth = std::min(width - 24, 600),
            panelHeight = std::min(height - 50, 172);
  DrawRectangle(12, 52, panelWidth, panelHeight, Fade(BLACK, .72f));
  const auto trim = [&](std::string text) {
    while (!text.empty() && MeasureText(text.c_str(), 16) > panelWidth - 20) {
      std::size_t i = text.size() - 1;
      while (i > 0 && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
        --i;
      text.resize(i);
    }
    return text;
  };
  const auto summary = trim(
      TextFormat("Fisica (F3) | %i dinamicos / %i ativos | %i sobreposicoes",
                 int(physics_->dynamicCount()), int(physics_->activeCount()),
                 int(physics_->overlaps().size())));
  DrawText(summary.c_str(), 22, 62, 16, RAYWHITE);
  const auto &events = physics_->events();
  const auto first = events.size() > 5 ? events.size() - 5 : 0;
  int y = 88;
  if (events.empty())
    DrawText("Nenhuma entrada/saida de gatilho registrada.", 22, y, 16,
             LIGHTGRAY);
  for (std::size_t i = first; i < events.size() && y < 52 + panelHeight - 20;
       ++i) {
    const auto &e = events[i];
    auto text = (e.entered ? "Entrou: " : "Saiu: ") + label(e.other) + " / " +
                label(e.trigger);
    text = trim(text);
    DrawText(text.c_str(), 22, y, 16,
             e.entered ? Color{154, 224, 180, 255} : Color{238, 202, 147, 255});
    y += 23;
  }
}
} // namespace game
