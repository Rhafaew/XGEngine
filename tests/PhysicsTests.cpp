#include "RuntimeFixture.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/AssetLibrary.hpp"
#include <algorithm>
#include "engine/SceneDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/Prefab.hpp"
#include "game/MovementTuning.hpp"
#include "game/SceneSession.hpp"
#include "editor/RecoveryStore.hpp"
#include "editor/TransformTools.hpp"
#include "raymath.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool near(float a, float b, float e = .025f) { return std::abs(a - b) < e; }
template <class F> bool fails(F f) {
    try {
        f();
        return false;
    } catch (const std::exception &) {
        return true;
    }
}
SceneObject box(std::string id, Vector3 p, Vector3 size) {
    SceneObject o;
    o.id = id;
    o.name = id;
    o.position = p;
    o.collision = true;
    o.boxCollider.fitModel = false;
    o.boxCollider.shape = ColliderShape::OrientedBox;
    o.boxCollider.size = size;
    return o;
}
SceneDocument fixture() {
    SceneDocument d;
    d.name = "Fisica";
    d.objects = {box("floor", {0, -.5f, 0}, {30, 1, 30}), box("box", {0, 4, 0}, {1, 1, 1})};
    d.objects[1].rigidBody.emplace();
    d.objects[1].boxCollider.filter.layer = 1;
    return d;
}
void simulate(CollisionWorld &w, float seconds, int fps = 60) {
    for (int i = 0; i < int(seconds * fps); ++i)
        w.step(1.f / fps);
}
SceneObject sensor() {
    auto o = box("zone", {0, 1, 0}, {4, 2, 4});
    o.boxCollider.sensor = true;
    o.boxCollider.filter = {3, 6};
    return o;
}
std::size_t events(const CollisionWorld &w, bool entered, const std::string &other) {
    std::size_t n = 0;
    for (const auto &e : w.events())
        n += e.entered == entered && e.other == other;
    return n;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-physics-" + newSceneId());
    fs::create_directories(root);
    const std::vector<std::pair<const char *, std::function<void()>>> cases{
        {"massa cai e repousa estavel em 30 60 144 FPS",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = buildPhysicsWorld(fixture());
                 simulate(*w, 5, fps);
                 const auto b = w->bodyState("box");
                 require(b && b->dynamic && near(b->position.y, .5f, .012f) && b->sleeping,
                         "Caixa nao repousou.");
                 const auto p = b->position;
                 simulate(*w, 2, fps);
                 require(Vector3Distance(p, w->bodyState("box")->position) < .003f, "Repouso derivou.");
             }
         }},
        {"queda tem gravidade configurada e passo fixo",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto d = fixture();
                 d.objects[1].rigidBody->linearDamping = 0;
                 auto w = buildPhysicsWorld(d);
                 simulate(*w, .5f, fps);
                 require(near(w->bodyState("box")->position.y, 4 - .5f * 9.80665f * .25f, .03f),
                         "Trajetoria de queda incorreta.");
             }
         }},
        {"massa altera resposta a impulso sem alterar aceleracao gravitacional",
         [] {
             auto a = fixture(), b = a;
             b.objects[1].rigidBody->mass = 10;
             auto wa = buildPhysicsWorld(a), wb = buildPhysicsWorld(b);
             require(wa->applyImpulse("box", {10, 0, 0}) && wb->applyImpulse("box", {10, 0, 0}),
                     "Impulso recusado.");
             require(near(wa->bodyState("box")->velocity.x, 10) && near(wb->bodyState("box")->velocity.x, 1),
                     "Massa nao alterou impulso.");
             simulate(*wa, .3f);
             simulate(*wb, .3f);
             require(near(wa->bodyState("box")->position.y, wb->bodyState("box")->position.y, .003f),
                     "Massa alterou gravidade.");
         }},
        {"gravidade zero preserva altura e velocidade inicial move corpo",
         [] {
             auto d = fixture();
             d.objects[1].rigidBody->gravityScale = 0;
             d.objects[1].rigidBody->linearDamping = 0;
             d.objects[1].rigidBody->velocity = {2, 0, 0};
             auto w = buildPhysicsWorld(d);
             simulate(*w, 1);
             require(near(w->bodyState("box")->position.x, 2, .01f) &&
                         near(w->bodyState("box")->position.y, 4, .002f),
                     "Velocidade/gravidade ignorada.");
         }},
        {"desativar corpo congela sem remover colisao",
         [] {
             auto d = fixture();
             d.objects[1].rigidBody->enabled = false;
             auto w = buildPhysicsWorld(d);
             simulate(*w, 2);
             require(!w->bodyState("box")->dynamic && near(w->bodyState("box")->position.y, 4) &&
                         w->raycast({{0, 8, 0}, {0, -1, 0}}, 10).point.y > 4.4f,
                     "Desativar removeu caixa.");
         }},
        {"snapshot de autoria nao simula nem recebe impulso",
         [] {
             auto d = fixture();
             auto w = buildCollisionWorld(d);
             require(w->dynamicCount() == 0 && !w->bodyState("box")->dynamic, "Snapshot criou dinamica.");
             auto edit = std::make_shared<CollisionWorld>();
             require(fails([&] { edit->step(.1f); }) && !edit->applyImpulse("box", {1, 0, 0}),
                     "Autoria recebeu simulacao.");
         }},
        {"empilhamento simples permanece estavel",
         [] {
             auto d = fixture();
             d.objects[1].position = {0, 1, 0};
             for (int i = 0; i < 3; ++i) {
                 auto o = d.objects[1];
                 o.id = "stack" + std::to_string(i);
                 o.position.y = 2.1f + i * 1.1f;
                 d.objects.push_back(o);
             }
             auto w = buildPhysicsWorld(d);
             simulate(*w, 8);
             for (int i = 0; i < 3; ++i) {
                 const auto p = w->bodyState("stack" + std::to_string(i))->position;
                 require(near(p.y, 1.5f + i, .05f) && std::abs(p.x) < .05f, "Pilha desestabilizou.");
             }
         }},
        {"CCD impede atravessar piso fino em queda rapida",
         [] {
             auto d = fixture();
             d.objects[0].boxCollider.size.y = .01f;
             d.objects[0].position.y = -.005f;
             d.objects[1].rigidBody->velocity = {0, -90, 0};
             for (int fps : {30, 144}) {
                 auto w = buildPhysicsWorld(d);
                 simulate(*w, 1, fps);
                 require(w->bodyState("box")->position.y > .48f, "Corpo atravessou piso fino.");
             }
         }},
        {"rotacao livre muda pose e trava a preserva",
         [] {
             for (bool locked : {false, true}) {
                 auto d = fixture();
                 d.objects[1].rotation = QuaternionFromAxisAngle({0, 0, 1}, .4f);
                 d.objects[1].rigidBody->lockRotation = locked;
                 auto w = buildPhysicsWorld(d);
                 simulate(*w, 3);
                 const auto q = w->bodyState("box")->rotation;
                 require(locked ? std::abs(q.w) > .99999f : std::abs(q.w) < .999f,
                         "Trava de rotacao ignorada.");
             }
         }},
        {"atrito reduz deslocamento lateral",
         [] {
             float positions[2]{};
             for (int i = 0; i < 2; ++i) {
                 auto d = fixture();
                 d.objects[1].position = {0, .5f, 0};
                 d.objects[1].rigidBody->velocity = {4, 0, 0};
                 d.objects[1].rigidBody->linearDamping = 0;
                 d.objects[1].rigidBody->friction = i ? 2.f : 0.f;
                 auto w = buildPhysicsWorld(d);
                 simulate(*w, 2);
                 positions[i] = w->bodyState("box")->position.x;
             }
             require(positions[0] > 7.8f && positions[1] < positions[0] - 2,
                     "Atrito nao afetou deslizamento.");
         }},
        {"restituicao produz quique",
         [] {
             float peaks[2]{};
             for (int i = 0; i < 2; ++i) {
                 auto d = fixture();
                 d.objects[1].rigidBody->restitution = i ? .9f : 0;
                 auto w = buildPhysicsWorld(d);
                 bool landed = false;
                 for (int n = 0; n < 360; ++n) {
                     w->step(1.f / 120);
                     const float y = w->bodyState("box")->position.y;
                     if (y < .6f)
                         landed = true;
                     if (landed)
                         peaks[i] = std::max(peaks[i], y);
                 }
             }
             require(peaks[0] < .65f && peaks[1] > 1.4f, "Quique nao refletiu restituicao.");
         }},
        {"mascaras dos dois lados filtram contato entre corpos",
         [] {
             for (bool first : {false, true}) {
                 auto d = fixture();
                 if (first)
                     d.objects[0].boxCollider.filter.mask &= ~(1 << 1);
                 else
                     d.objects[1].boxCollider.filter.mask &= ~1;
                 auto w = buildPhysicsWorld(d);
                 simulate(*w, 2);
                 require(w->bodyState("box")->position.y < -10, "Filtro unilateral ainda colidiu.");
             }
         }},
        {"mascara vazia deixa corpo atravessar sem desativar simulacao",
         [] {
             auto d = fixture();
             d.objects[1].boxCollider.filter.mask = 0;
             auto w = buildPhysicsWorld(d);
             simulate(*w, 1.5f);
             require(w->bodyState("box")->dynamic && w->bodyState("box")->position.y < -5,
                     "Mascara zero desativou gravidade.");
         }},
        {"gatilho nao e parede nem piso para consultas",
         [] {
             auto d = fixture();
             d.objects[1].collision = false;
             d.objects[1].rigidBody.reset();
             d.objects.push_back(sensor());
             auto s = sceneCollisions(d);
             require(s.solids.size() == 1 &&
                         near(s.collisionWorld->raycast({{0, 5, 0}, {0, -1, 0}}, 10).point.y, 0),
                     "Sensor bloqueou raio.");
             CharacterController p;
             p.reset({0, 0, 4});
             p.update({}, .02f, {}, nullptr, nullptr, s.collisionWorld);
             for (int n = 0; n < 120; ++n)
                 p.update({{0, 0, -1}}, 1.f / 60, {}, nullptr, nullptr, s.collisionWorld);
             require(p.position().z < -3.5f, "Sensor virou parede.");
         }},
        {"entrada permanencia saida do jogador sem eventos repetidos",
         [] {
             auto d = fixture();
             d.objects.push_back(sensor());
             auto w = buildPhysicsWorld(d);
             w->updateTriggers({0, 0, 5}, .3f, 1.8f);
             w->updateTriggers({0, 0, 0}, .3f, 1.8f);
             for (int i = 0; i < 10; ++i)
                 w->updateTriggers({0, 0, 0}, .3f, 1.8f);
             require(events(*w, true, "@player") == 1 && events(*w, false, "@player") == 0,
                     "Permanencia repetiu entrada.");
             w->updateTriggers({0, 0, 5}, .3f, 1.8f);
             require(events(*w, false, "@player") == 1 && w->overlaps().empty(), "Saida nao registrada.");
         }},
        {"sobreposicao do jogador usa capsula e nao AABB",
         [] {
             auto d = fixture();
             auto z = sensor();
             z.boxCollider.size = {1, 1, 1};
             z.position = {0, .5f, 0};
             d.objects.push_back(z);
             auto w = buildPhysicsWorld(d);
             w->updateTriggers({.79f, 0, .79f}, .3f, 1.8f);
             require(events(*w, true, "@player") == 0, "Canto vazio do AABB ativou gatilho.");
             w->updateTriggers({.65f, 0, .65f}, .3f, 1.8f);
             require(events(*w, true, "@player") == 1, "Capsula intersectando nao ativou area.");
         }},
        {"corpo em queda entra no gatilho sem perder queda",
         [] {
             auto d = fixture();
             auto z = sensor();
             z.position.y = 2;
             z.boxCollider.size.y = .6f;
             d.objects.push_back(z);
             auto w = buildPhysicsWorld(d);
             for (int i = 0; i < 240; ++i) {
                 w->step(1.f / 120);
                 w->updateTriggers({20, 0, 20}, .3f, 1.8f);
             }
             require(events(*w, true, "box") == 1 && events(*w, false, "box") == 1 &&
                         near(w->bodyState("box")->position.y, .5f),
                     "Gatilho bloqueou ou perdeu corpo.");
         }},
        {"filtro do gatilho diferencia jogador e objetos",
         [] {
             auto d = fixture();
             auto z = sensor();
             z.boxCollider.filter.mask = 1 << 1;
             d.objects[1].position = {0, .5f, 0};
             d.objects.push_back(z);
             auto w = buildPhysicsWorld(d);
             w->updateTriggers({0, 0, 0}, .3f, 1.8f);
             require(events(*w, true, "box") == 1 && events(*w, true, "@player") == 0,
                     "Mascara do gatilho ignorada.");
         }},
        {"gatilho desativado nao registra contatos",
         [] {
             auto d = fixture();
             auto z = sensor();
             z.boxCollider.enabled = false;
             d.objects.push_back(z);
             auto w = buildPhysicsWorld(d);
             w->updateTriggers({0, 0, 0}, .3f, 1.8f);
             require(w->events().empty() && !w->bodyState("zone"), "Area desativada registrou evento.");
         }},
        {"historico de eventos tem limite e ordem estavel",
         [] {
             auto d = fixture();
             d.objects.push_back(sensor());
             auto w = buildPhysicsWorld(d);
             for (int n = 0; n < 100; ++n)
                 w->updateTriggers({0, 0, n % 2 ? 0.f : 5.f}, .3f, 1.8f);
             require(w->events().size() == 64 && w->events().back().entered,
                     "Historico cresceu sem limite ou perdeu ordem.");
         }},
        {"personagem empurra caixa e respeita sua superficie",
         [] {
             auto d = fixture();
             d.objects[1].position = {0, .5f, 0};
             auto w = buildPhysicsWorld(d);
             CharacterController p(game::explorationMovement());
             p.reset({0, 0, 2});
             for (int n = 0; n < 240; ++n) {
                 p.update({{0, 0, -1}}, 1.f / 120, {}, nullptr, nullptr, w);
                 w->step(1.f / 120);
             }
             const auto b = w->bodyState("box");
             require(b->position.z < -.3f && p.position().z - b->position.z > .65f,
                     "Personagem nao empurrou ou atravessou caixa.");
         }},
        {"camada excluida do jogador nao bloqueia movimento",
         [] {
             auto d = fixture();
             d.objects[1].position = {0, .5f, 0};
             d.objects[1].rigidBody->enabled = false;
             d.objects[1].boxCollider.filter.mask &= ~(1 << 2);
             auto w = buildPhysicsWorld(d);
             CharacterController p(game::explorationMovement());
             p.reset({0, 0, 2});
             for (int i = 0; i < 180; ++i)
                 p.update({{0, 0, -1}}, 1.f / 60, {}, nullptr, nullptr, w);
             require(p.position().z < -3, "Filtro do jogador ignorado.");
         }},
        {"sessao separa autoria e simulacao e reinicia corpos",
         [] {
             auto d = fixture();
             const auto before = d.serialize(fs::absolute("scene.json"));
             game::SceneSession session;
             auto collisions = sceneCollisions(d);
             session.reset(d, collisions);
             for (int n = 0; n < 180; ++n)
                 session.update(1.f / 60, {});
             require(session.renderDocument().objects[1].position.y < .6f &&
                         d.serialize(fs::absolute("scene.json")) == before,
                     "Simulacao alterou autoria.");
             session.reset(d, collisions);
             require(near(session.renderDocument().objects[1].position.y, 4) &&
                         session.physics()->events().empty(),
                     "Reiniciar manteve estado temporario.");
             session.clear();
             require(!session.physics(), "Parar manteve simulacao.");
         }},
        {"poses fisicas mantem centro manual e filhos visuais",
         [] {
             auto d = fixture();
             d.objects[1].boxCollider.center = {.4f, 0, 0};
             auto child = SceneObject{};
             child.id = "visual";
             child.name = "visual";
             child.parent = "box";
             child.position = {0, 1, 0};
             d.objects.push_back(child);
             auto w = buildPhysicsWorld(d);
             simulate(*w, 3);
             auto runtime = d;
             w->writeTransforms(runtime);
             require(near(runtime.objects[1].position.x, 0) && near(runtime.objects[1].position.y, .5f) &&
                         near(SceneGraph(runtime).world("visual").m13, 1.5f),
                     "Centro do colisor deslocou modelo ou perdeu filho.");
         }},
        {"corpos filhos de pai uniforme preservam transformacao",
         [] {
             auto d = fixture();
             SceneObject parent;
             parent.id = "parent";
             parent.group = true;
             parent.position = {2, 0, 0};
             parent.scale = {2, 2, 2};
             d.objects.push_back(parent);
             d.objects[1].parent = "parent";
             auto w = buildPhysicsWorld(d);
             simulate(*w, 4);
             auto runtime = d;
             w->writeTransforms(runtime);
             require(near(SceneGraph(runtime).world("box").m13, 1, .02f) &&
                         near(SceneGraph(runtime).world("box").m12, 2, .02f),
                     "Pai uniforme deslocou corpo.");
         }},
        {"dependencias de componentes sao transacionais",
         [] {
             auto d = fixture();
             const auto before = d.objects[1].boxCollider;
             require(fails([&] { removeComponent(d, "box", ComponentType::BoxCollider); }) &&
                         d.objects[1].rigidBody && d.objects[1].boxCollider.shape == before.shape,
                     "Remover colisao quebrou corpo.");
             removeComponent(d, "box", ComponentType::RigidBody);
             require(d.objects[1].collision && !d.objects[1].rigidBody && d.objects[1].bodyOverride,
                     "Remover corpo perdeu colisao.");
             addComponent(d, "box", ComponentType::RigidBody);
             require(d.objects[1].rigidBody && d.objects[1].boxCollider.filter.layer == 1,
                     "Adicionar nao configurou corpo.");
         }},
        {"malhas gatilhos e hierarquias incompatíveis sao recusados",
         [] {
             auto d = fixture();
             d.objects[1].boxCollider.sensor = true;
             require(fails([&] { d.validate(); }), "Corpo sensor aceito.");
             d = fixture();
             d.objects[0].parent = "box";
             require(fails([&] { d.validate(); }), "Filho colisor em corpo aceito.");
             d = fixture();
             d.objects[1].parent = "floor";
             d.objects[0].scale = {1, 2, 1};
             require(fails([&] { d.validate(); }), "Pai nao uniforme aceito.");
         }},
        {"propriedades nao finitas e mascaras invalidas sao recusadas",
         [] {
             for (float v : {0.f, -1.f, std::numeric_limits<float>::quiet_NaN(), 10001.f}) {
                 auto d = fixture();
                 d.objects[1].rigidBody->mass = v;
                 require(fails([&] { d.validate(); }), "Massa invalida aceita.");
             }
             for (int v : {-1, 8, 256}) {
                 auto d = fixture();
                 d.objects[1].boxCollider.filter.layer = v;
                 require(fails([&] { d.validate(); }), "Camada invalida aceita.");
             }
             auto d = fixture();
             d.objects[1].boxCollider.filter.mask = 256;
             require(fails([&] { d.validate(); }), "Mascara invalida aceita.");
         }},
        {"v9 persiste parametros e rejeita declaracao em formato anterior",
         [&] {
             auto d = fixture();
             d.objects.push_back(sensor());
             const auto file = root / "Physics.scene.json";
             d.save(file);
             auto loaded = SceneDocument::load(file);
             require(loaded.objects[1].rigidBody && loaded.objects[2].boxCollider.sensor &&
                         loaded.objects[2].boxCollider.filter.mask == 6,
                     "Parametros perderam persistencia.");
             auto j = nlohmann::json::parse(d.serialize(file));
             require(j["version"] == 9, "Formato incorreto.");
             j["version"] = 8;
             std::ofstream(root / "old.json") << j;
             require(fails([&] { SceneDocument::load(root / "old.json"); }),
                     "Formato antigo ignorou fisica.");
         }},
        {"remocao local de corpo persiste marcador de override",
         [&] {
             auto d = fixture();
             removeComponent(d, "box", ComponentType::RigidBody);
             const auto f = root / "Removed.scene.json";
             d.save(f);
             const auto loaded = SceneDocument::load(f);
             require(!loaded.objects[1].rigidBody && loaded.objects[1].bodyOverride &&
                         nlohmann::json::parse(d.serialize(f))["version"] == 9,
                     "Remocao perdeu marcador.");
         }},
        {"prefab carrega corpo gatilho e ajustes locais",
         [&] {
             auto d = fixture();
             d.objects.push_back(sensor());
             const auto prefab = makePrefab(d, {"box", "zone"}, "Fisica");
             const auto f = root / "Physics.prefab.json";
             prefab.save(f);
             auto loaded = loadPrefab(f);
             SceneDocument scene;
             const auto id = instantiatePrefab(scene, loaded, f);
             auto it = std::find_if(scene.objects.begin(), scene.objects.end(),
                                    [](const auto &o) { return o.rigidBody.has_value(); });
             require(it != scene.objects.end(), "Prefab perdeu corpo.");
             it->rigidBody->mass = 7;
             it->bodyOverride = true;
             updatePrefab(scene, id, loaded, true, modelFileHash(f));
             require(std::any_of(scene.objects.begin(), scene.objects.end(),
                                 [](const auto &o) { return o.rigidBody && o.rigidBody->mass == 7; }),
                     "Atualizacao perdeu ajuste de massa.");
         }},
        {"reimportacao preserva propriedades ajustadas",
         [] {
             auto incoming = fixture();
             auto d = incoming;
             d.objects[1].rigidBody->mass = 8;
             d.objects[1].bodyOverride = true;
             d.objects[1].boxCollider.filter.mask = 7;
             d.objects[1].collisionOverride = true;
             const auto merged = d.reimport(incoming);
             require(merged.objects[1].rigidBody->mass == 8 && merged.objects[1].boxCollider.filter.mask == 7,
                     "Reimportacao perdeu ajuste.");
         }},
        {"exportacao e copia portatil mantem autoria inicial",
         [&] {
             auto p = createProject(root / "Project", "Fisica");
             auto d = fixture();
             d.objects.push_back(sensor());
             d.save(p.startScene);
             std::ofstream(root / "Runtime.exe") << "runtime fixture"; prepareRuntimeFixture(root / "Runtime.exe");
             exportProject(p, root / "Runtime.exe", root / "Export");
             const auto loaded = SceneDocument::load(root / "Export/Data/Inicial.scene.json");
             auto w = buildPhysicsWorld(loaded);
             simulate(*w, 2);
             require(loaded.objects[1].position.y == 4 && loaded.objects[2].boxCollider.sensor &&
                         near(w->bodyState("box")->position.y, .5f),
                     "Exportacao perdeu parametros ou gravou estado temporario.");
         }},
        {"recuperacao preserva corpo filtro e gatilho sem tocar original",
         [&] {
             auto d = fixture();
             d.objects.push_back(sensor());
             const auto file = root / "Recovery.scene.json";
             d.save(file);
             editor::RecoveryStore store(root / "Recovery");
             auto pending = d;
             pending.objects[1].rigidBody->mass = 9;
             pending.objects[1].boxCollider.filter.mask = 7;
             store.write({pending, file, {}, false, 0, editor::fileRevision(file), {}});
             const auto recovered = store.read().scene;
             require(recovered.objects[1].rigidBody->mass == 9 &&
                         recovered.objects[1].boxCollider.filter.mask == 7 &&
                         recovered.objects[2].boxCollider.sensor &&
                         SceneDocument::load(file).objects[1].rigidBody->mass == 1,
                     "Recuperacao perdeu fisica ou sobrescreveu original.");
         }},
        {"sessoes simultaneas possuem corpos e eventos independentes",
         [] {
             auto d = fixture();
             d.objects.push_back(sensor());
             auto a = buildPhysicsWorld(d), b = buildPhysicsWorld(d);
             simulate(*a, 2);
             a->updateTriggers({0, 0, 0}, .3f, 1.8f);
             require(a->bodyState("box")->position.y < .6f && near(b->bodyState("box")->position.y, 4) &&
                         b->events().empty(),
                     "Mundos compartilharam estado temporario.");
         }},
        {"corpo adormecido acorda ao receber impulso",
         [] {
             auto w = buildPhysicsWorld(fixture());
             simulate(*w, 5);
             require(w->bodyState("box")->sleeping && w->applyImpulse("box", {4, 0, 0}),
                     "Sem repouso ou impulso.");
             w->step(1.f / 120);
             require(!w->bodyState("box")->sleeping && w->bodyState("box")->velocity.x > 3,
                     "Impulso nao acordou corpo.");
         }},
        {"corpo em queda reconhece a presenca fisica do personagem",
         [] {
             auto d = fixture();
             auto w = buildPhysicsWorld(d);
             CharacterController p(game::explorationMovement());
             p.reset({0, 0, 0});
             for (int n = 0; n < 360; ++n) {
                 p.update({}, 1.f / 120, {}, nullptr, nullptr, w);
                 w->step(1.f / 120);
             }
             require(w->bodyState("box")->position.y > 2.15f && p.position().y > -.01f,
                     "Corpo atravessou personagem ou empurrou pelo piso.");
         }},
        {"apoio no editor considera superficies filtradas para o jogador",
         [] {
             auto d = fixture();
             d.objects[1].position = {0, .5f, 0};
             d.objects[1].rigidBody->enabled = false;
             d.objects[1].boxCollider.filter.mask = 3;
             d.objects.push_back(box("moving", {0, 4, 0}, {1, 1, 1}));
             require(editor::dropSelectionToGround(d, {"moving"}) &&
                         near(d.objects.back().position.y, 1.5f, .01f),
                     "Filtro do jogador apagou apoio de edicao.");
         }},
        {"limites de corpos e gatilhos sao conferidos antes de construir", [] {
             auto d = fixture();
             for (int i = 0; i < 256; ++i) {
                 auto o = d.objects[1];
                 o.id = "b" + std::to_string(i);
                 d.objects.push_back(o);
             }
             require(fails([&] { buildPhysicsWorld(d); }), "Limite de corpos ignorado.");
             d = fixture();
             for (int i = 0; i < 129; ++i) {
                 auto o = sensor();
                 o.id = "s" + std::to_string(i);
                 d.objects.push_back(o);
             }
             require(fails([&] { d.validate(); }), "Limite de gatilhos ignorado.");
         }}};
    int failed = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failed;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-physics-", 0) == 0,
            "Pasta temporaria invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failed << '/' << cases.size()
              << " verificacoes de corpos gatilhos e camadas passaram.\n";
    return failed ? 1 : 0;
}
