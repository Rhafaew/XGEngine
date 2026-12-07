#include "RuntimeFixture.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneEnvironment.hpp"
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
void require(bool v, const char *s) {
  if (!v)
    throw std::runtime_error(s);
}
template <class F> bool fails(F f) {
  try {
    f();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
bool near(float a, float b, float e = .04f) { return std::abs(a - b) < e; }
SceneDocument shore() {
  SceneDocument d;
  d.terrain = SceneTerrain::flat(32, 1);
  for (int z = 0; z <= 32; ++z)
    for (int x = 0; x <= 32; ++x)
      d.terrain->heights[z * 33 + x] =
          std::clamp(1 - (x - 16) * .4f, -3.f, 1.f);
  d.water.emplace();
  d.water->surface.level = 0;
  d.spawn = {-2, 1, 0};
  return d;
}
void advance(CharacterController &c, std::shared_ptr<const CollisionWorld> w,
             const WaterSurface *s, float seconds, MovementInput input = {},
             int fps = 60) {
  for (int i = 0; i < int(seconds * fps); ++i)
    c.update(input, 1.f / fps, {}, nullptr, s, w);
}
SceneObject box(std::string id, Vector3 p, Vector3 size) {
  SceneObject o;
  o.id = id;
  o.name = id;
  o.position = p;
  o.collision = true;
  o.boxCollider.shape = ColliderShape::OrientedBox;
  o.boxCollider.fitModel = false;
  o.boxCollider.size = size;
  return o;
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-water-" + newSceneId());
  fs::create_directories(root);
  int failures = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"validacao de agua e limites",
       [] {
         SceneWater w;
         w.validate();
         w.surface.size.x = 0;
         require(fails([&] { w.validate(); }), "Aceitou area vazia.");
         w.surface.size.x = 64;
         w.surface.level = NAN;
         require(fails([&] { w.validate(); }), "Aceitou nivel invalido.");
       }},
      {"velocidades cores e flutuacao invalidas",
       [] {
         SceneWater w;
         w.surface.fastSwimSpeed = 1;
         require(fails([&] { w.validate(); }), "Rapida menor que normal.");
         w.surface.fastSwimSpeed = 4;
         w.surface.floatDepth = 2;
         require(fails([&] { w.validate(); }), "Flutuacao insegura.");
         w.surface.floatDepth = 1;
         w.shallow.a = 0;
         require(fails([&] { w.validate(); }), "Cor transparente.");
       }},
      {"area finita e mar legado",
       [] {
         WaterSurface sea;
         require(sea.contains({10000, 0, 10000}), "Mar original limitado.");
         SceneWater w;
         w.surface.center = {10, -5};
         w.surface.size = {4, 6};
         require(w.surface.contains({12, 100, -2}) &&
                     !w.surface.contains({12.1f, 0, -2}),
                 "Limites incorretos.");
       }},
      {"queda estabiliza na agua em 30 60 144 FPS",
       [] {
         for (int fps : {30, 60, 144}) {
           auto d = shore();
           auto w = buildCollisionWorld(d);
           CharacterController c;
           c.reset({10, 5, 0});
           advance(c, w, &d.water->surface, 5, {}, fps);
           require(c.waterState() == WaterState::Swimming &&
                       near(c.position().y, -1.08f) && !c.grounded(),
                   "Nao flutuou.");
         }
       }},
      {"agua rasa apoia no fundo",
       [] {
         auto d = shore();
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({3, 1, 0});
         advance(c, w, &d.water->surface, 3);
         require(c.waterState() == WaterState::Wading && c.grounded() &&
                     near(c.position().y, -.2f),
                 "Raso virou natacao.");
       }},
      {"praia entrada e saida em taxas diferentes",
       [] {
         for (int fps : {30, 60, 144}) {
           auto d = shore();
           auto w = buildCollisionWorld(d);
           CharacterController c;
           c.reset(d.spawn);
           advance(c, w, &d.water->surface, .5f);
           advance(c, w, &d.water->surface, 4, {{1, 0, 0}}, fps);
           require(c.waterState() == WaterState::Swimming && c.position().x > 6,
                   "Nao entrou nadando.");
           advance(c, w, &d.water->surface, 6, {{-1, 0, 0}}, fps);
           require(c.waterState() == WaterState::Dry && c.grounded() &&
                       c.position().x < 0,
                   "Nao saiu pela margem.");
         }
       }},
      {"velocidade de natacao configurada",
       [] {
         auto d = shore();
         auto w = buildCollisionWorld(d);
         d.water->surface.swimSpeed = 1.6f;
         d.water->surface.fastSwimSpeed = 3.6f;
         for (bool fast : {false, true}) {
           CharacterController c;
           c.reset({10, -1.08f, 0});
           advance(c, w, &d.water->surface, 1);
           const auto z = c.position().z;
           MovementInput input;
           input.direction = {0, 0, 1};
           input.sprint = fast;
           advance(c, w, &d.water->surface, 1, input);
           require(near(c.position().z - z, fast ? 3.6f : 1.6f),
                   "Velocidade incorreta.");
         }
       }},
      {"espaco eleva flutuacao sem voo",
       [] {
         auto d = shore();
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, -1.08f, 0});
         MovementInput i;
         i.swimUp = true;
         i.jumpPressed = true;
         advance(c, w, &d.water->surface, 4, i);
         require(c.waterState() == WaterState::Swimming &&
                     near(c.position().y, -.86f),
                 "Espaco lancou ou nao elevou.");
         advance(c, w, &d.water->surface, 4);
         require(near(c.position().y, -1.08f), "Nao voltou a flutuar.");
       }},
      {"limite de agua nao forma parede",
       [] {
         auto d = shore();
         d.water->surface.size = {12, 12};
         d.water->surface.center = {10, 0};
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, -1.08f, 0});
         advance(c, w, &d.water->surface, 5, {{0, 0, 1}});
         require(c.position().z > 6 && c.waterState() == WaterState::Dry,
                 "Limite bloqueou ou molhou fora.");
       }},
      {"sem agua continua caindo",
       [] {
         auto d = shore();
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, 4, 0});
         advance(c, w, nullptr, 3);
         require(c.waterState() == WaterState::Dry && c.grounded() &&
                     near(c.position().y, -3),
                 "Sem agua alterou queda.");
       }},
      {"ponte seca acima do mar",
       [] {
         auto d = shore();
         d.objects.push_back(box("ponte", {10, .5f, 0}, {4, .4f, 4}));
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, 2, 0});
         advance(c, w, &d.water->surface, 3);
         require(c.waterState() == WaterState::Dry && c.grounded() &&
                     near(c.position().y, .7f),
                 "Ponte virou agua.");
       }},
      {"teto submerso limita subida",
       [] {
         auto d = shore();
         d.objects.push_back(box("teto", {10, .6f, 0}, {4, .4f, 4}));
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, -1.6f, 0});
         MovementInput i;
         i.swimUp = true;
         advance(c, w, &d.water->surface, 3, i);
         require(c.position().y + 1.8f <= .43f &&
                     c.waterState() == WaterState::Swimming,
                 "Atravessou teto.");
       }},
      {"parede submersa bloqueia natacao",
       [] {
         auto d = shore();
         d.objects.push_back(box("parede", {10, -1, 2}, {4, 4, .2f}));
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, -1.08f, 0});
         advance(c, w, &d.water->surface, 3, {{0, 0, 1}});
         require(c.position().z < 1.65f &&
                     c.waterState() == WaterState::Swimming,
                 "Atravessou parede.");
       }},
      {"F3-T08 margem visivel e colisao cruzam o mesmo nivel",
       [] {
         auto d = shore();
         auto world = buildCollisionWorld(d);
         for (float x : {2.25f,2.5f,2.75f}) {
           const Ray ray{{x,4,.17f},{0,-1,0}};
           const auto visual=d.terrain->raycast(ray), physical=world->raycast(ray,10);
           require(visual.hit && physical.hit && near(visual.point.y,physical.point.y,.005f) &&
                   near(d.water->surface.level-physical.point.y,(x-2.5f)*.4f,.005f),
                   "Margem do terreno diverge da colisao.");
         }
       }},
      {"agua nao adiciona colisor ou bloqueia raios",
       [] {
         auto d = shore();
         auto a = buildCollisionWorld(d);
         d.water.reset();
         auto b = buildCollisionWorld(d);
         Ray ray{{10, 4, 0}, {0, -1, 0}};
         require(
             a->bodyCount() == b->bodyCount() &&
                 near(a->raycast(ray, 10).point.y, b->raycast(ray, 10).point.y),
             "Agua criou parede.");
       }},
      {"flutuacao responde a configuracao",
       [] {
         auto d = shore();
         d.water->surface.floatDepth = 1.25f;
         auto w = buildCollisionWorld(d);
         CharacterController c;
         c.reset({10, 2, 0});
         advance(c, w, &d.water->surface, 5);
         require(near(c.position().y, -1.25f), "Profundidade ignorada.");
       }},
      {"sessao usa agua desativada e reinicia",
       [] {
         auto d = shore();
         d.spawn = {10, 2, 0};
         game::SceneSession s;
         s.reset(d, sceneCollisions(d));
         for (int n = 0; n < 240; ++n)
           s.update(1.f / 60, {});
         require(s.waterState() == WaterState::Swimming, "Sessao nao nada.");
         d.water->enabled = false;
         s.reset(d, sceneCollisions(d));
         for (int n = 0; n < 240; ++n)
           s.update(1.f / 60, {});
         require(s.waterState() == WaterState::Dry && near(s.position().y, -3),
                 "Agua desativada atuou.");
       }},
      {"serializacao v11 e portabilidade",
       [&] {
         auto d = shore();
         d.water->deep = RED;
         d.save(root / "Agua.scene.json");
         const auto copy = SceneDocument::load(root / "Agua.scene.json");
         require(copy.serialize(root / "Agua.scene.json") ==
                         d.serialize(root / "Agua.scene.json") &&
                     copy.water->deep.r == RED.r,
                 "Dados perdidos.");
       }},
      {"agua exige v11 e cores inteiras",
       [&] {
         auto j = nlohmann::json::parse(shore().serialize(root / "a.json"));
         j["version"] = 10;
         std::ofstream(root / "bad.json") << j;
         require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                 "Aceitou v10.");
         j["version"] = 11;
         j["water"]["deep"][0] = .5;
         std::ofstream(root / "bad.json") << j;
         require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                 "Aceitou canal fracionario.");
       }},
      {"recuperacao e reimportacao preservam agua",
       [&] {
         auto d = shore();
         d.water->waves = 2;
         editor::RecoveryStore s(root / "Recovery");
         editor::RecoverySnapshot snap;
         snap.scene = d;
         snap.scenePath = root / "recover.json";
         s.write(snap);
         require(s.read().scene.water->waves == 2 &&
                     d.reimport(SceneDocument{}).water->waves == 2,
                 "Recuperacao ou reimportacao perdeu agua.");
       }},
      {"agua nao pertence a prefab",
       [] {
         auto d = shore();
         d.prefabId = "prefab";
         require(fails([&] { d.validate(); }), "Prefab recebeu agua.");
       }},
      {"exportacao inclui ambiente e fisica",
       [&] {
         auto p = createProject(root / "Project", "Agua");
         auto d = shore();
         d.save(p.startScene);
         std::ofstream(root / "Runtime.exe") << "runtime fixture"; prepareRuntimeFixture(root / "Runtime.exe");
         exportProject(p, root / "Runtime.exe", root / "Export");
         auto copy =
             SceneDocument::load(root / "Export/Data/Inicial.scene.json");
         require(copy.water && copy.terrain && copy.water->surface.bounded,
                 "Pacote perdeu ambiente.");
         CharacterController c;
         c.reset({10, 3, 0});
         advance(c, buildCollisionWorld(copy), &copy.water->surface, 5);
         require(c.waterState() == WaterState::Swimming, "Pacote nao nada.");
       }},
      {"recursos de ambiente validos",
       [] {
         for (bool rock : {false, true}) {
           auto f = environmentTemplate(rock);
           validateStaticGlb(f);
           require(fs::file_size(f) > 1000, "Modelo vazio.");
         }
       }},
      {"demonstracao abre com terreno agua e vegetacao", [] {
         const auto path = fs::path(__FILE__).parent_path().parent_path() /
                           "assets/water-demo/Margens.scene.json";
         auto d = SceneDocument::load(path);
         require(d.water && d.terrain && d.objects.size() == 12,
                 "Demo incompleta.");
         auto w = buildCollisionWorld(d);
         require(w->triangleCount() > 8192 && w->bodyCount() == 13,
                 "Vegetacao sem colisao.");
       }},
      {"flutuacao minima com Espaco nao oscila entre estados", [] {
         auto d=shore();d.water->surface.floatDepth=.8f;auto w=buildCollisionWorld(d);CharacterController c;c.reset({10,-1.2f,0});MovementInput input;input.swimUp=true;
         advance(c,w,&d.water->surface,3,input);
         for(int n=0;n<300;++n){c.update(input,1.f/60,{},nullptr,&d.water->surface,w);require(c.waterState()==WaterState::Swimming&&c.position().y<-.65f,"Flutuacao saiu da histerese.");}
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
            << " verificacoes de agua passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-water-", 0) == 0)
    fs::remove_all(root);
  return failures ? 1 : 0;
}
