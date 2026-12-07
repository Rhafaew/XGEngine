#include "RuntimeFixture.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneDocument.hpp"
#include "game/SceneSession.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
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
bool near(float a, float b, float e = .002f) { return std::abs(a - b) < e; }
SceneDocument fixture() {
  SceneDocument d;
  d.terrain = SceneTerrain::flat(16, 1);
  return d;
}
bool brush(SceneTerrain &t, TerrainBrush b, float dt = .1f,
           Vector3 p = {0, 0, 0}) {
  return brushTerrain(t, p, b, 3, 2, dt, {198, 181, 128, 255});
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-terrain-" + newSceneId());
  fs::create_directories(root);
  int failures = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"grade centrada e normais",
       [] {
         auto t = SceneTerrain::flat();
         t.validate();
         require(t.heights.size() == 4225 && near(t.vertex(64, 64).x, 16) &&
                     near(t.normal(0, 0).y, 1),
                 "Grade incorreta.");
       }},
      {"limites antes de alocar",
       [] {
         require(fails([] { SceneTerrain::flat(100000, 1); }) &&
                     fails([] { SceneTerrain::flat(4, NAN); }),
                 "Aceitou dimensoes invalidas.");
       }},
      {"validacao de amostras e cores",
       [] {
         auto t = SceneTerrain::flat();
         t.heights.pop_back();
         require(fails([&] { t.validate(); }), "Aceitou grade truncada.");
         t = SceneTerrain::flat();
         t.colors[0].x = NAN;
         require(fails([&] { t.validate(); }), "Aceitou cor nao finita.");
       }},
      {"limite de alturas e origem",
       [] {
         auto t = SceneTerrain::flat();
         t.heights[0] = 101;
         require(fails([&] { t.validate(); }), "Aceitou altura.");
         t.heights[0] = 0;
         t.origin.z = INFINITY;
         require(fails([&] { t.validate(); }), "Aceitou origem.");
       }},
      {"elevar e abaixar",
       [] {
         auto t = *fixture().terrain;
         brush(t, TerrainBrush::Raise);
         require(near(t.vertex(8, 8).y, .2f), "Nao elevou.");
         brush(t, TerrainBrush::Lower);
         require(near(t.vertex(8, 8).y, 0), "Nao abaixou.");
       }},
      {"queda suave do pincel",
       [] {
         auto t = *fixture().terrain;
         brush(t, TerrainBrush::Raise);
         require(t.vertex(8, 8).y > t.vertex(9, 8).y &&
                     t.vertex(9, 8).y > t.vertex(10, 8).y &&
                     near(t.vertex(11, 8).y, 0),
                 "Raio sem transicao.");
       }},
      {"pincel na borda",
       [] {
         auto t = *fixture().terrain;
         require(brush(t, TerrainBrush::Raise, .1f, {-8, 0, -8}) &&
                     t.heights.front() > 0 && t.heights.back() == 0,
                 "Borda incorreta.");
         t.validate();
       }},
      {"fora do terreno nao modifica",
       [] {
         auto t = *fixture().terrain;
         const auto key = t.signature();
         require(!brush(t, TerrainBrush::Raise, .1f, {100, 0, 100}) &&
                     key == t.signature(),
                 "Alterou fora da grade.");
       }},
      {"pincel recusa valores invalidos",
       [] {
         auto t = *fixture().terrain;
         require(
             !brush(t, TerrainBrush::Raise, 0) &&
                 !brush(t, TerrainBrush::Raise, .2f) &&
                 !brushTerrain(t, {}, TerrainBrush::Raise, NAN, 2, .1f, WHITE),
             "Pincel invalido aplicado.");
       }},
      {"pincel satura alturas",
       [] {
         auto t = *fixture().terrain;
         std::fill(t.heights.begin(), t.heights.end(), 100);
         require(!brush(t, TerrainBrush::Raise), "Excedeu teto.");
         std::fill(t.heights.begin(), t.heights.end(), -100);
         require(!brush(t, TerrainBrush::Lower), "Excedeu piso.");
       }},
      {"suavizar reduz pico e preserva constante",
       [] {
         auto t = *fixture().terrain;
         t.heights[8 * 17 + 8] = 5;
         brush(t, TerrainBrush::Smooth);
         require(t.vertex(8, 8).y < 5 && t.vertex(9, 8).y > 0, "Nao suavizou.");
         std::fill(t.heights.begin(), t.heights.end(), 3);
         require(!brush(t, TerrainBrush::Smooth), "Constante mudou.");
       }},
      {"suavizar nao inclina plano interior",
       [] {
         auto t = *fixture().terrain;
         for (int z = 0; z <= 16; ++z)
           for (int x = 0; x <= 16; ++x)
             t.heights[z * 17 + x] = x * .1f + z * .2f;
         const auto old = t.heights;
         brush(t, TerrainBrush::Smooth);
         for (int z = 5; z <= 11; ++z)
           for (int x = 5; x <= 11; ++x)
             require(near(old[z * 17 + x], t.heights[z * 17 + x], .00001f),
                     "Plano deformado.");
       }},
      {"elevar em 30 60 144 FPS",
       [] {
         float expected = 0;
         for (int fps : {30, 60, 144}) {
           auto t = *fixture().terrain;
           for (int n = 0; n < fps; ++n)
             brush(t, TerrainBrush::Raise, 1.f / fps);
           if (!expected)
             expected = t.vertex(8, 8).y;
           require(near(expected, t.vertex(8, 8).y, .0001f),
                   "Elevacao varia com FPS.");
         }
       }},
      {"pintura independente de FPS e altura",
       [] {
         Vector3 expected{};
         for (int fps : {30, 60, 144}) {
           auto t = *fixture().terrain;
           for (int n = 0; n < fps; ++n)
             brush(t, TerrainBrush::Paint, 1.f / fps);
           const auto c = t.colors[8 * 17 + 8];
           if (!expected.x)
             expected = c;
           require(Vector3Distance(c, expected) < .00001f &&
                       near(t.vertex(8, 8).y, 0),
                   "Cor varia com FPS ou alterou altura.");
         }
       }},
      {"pintura nao invalida colisao",
       [] {
         auto t = *fixture().terrain;
         const auto a = t.signature(), b = t.signature(false);
         brush(t, TerrainBrush::Paint);
         require(a != t.signature() && b == t.signature(false),
                 "Assinatura de geometria inclui pintura.");
       }},
      {"raios interpolam triangulos e origem",
       [] {
         auto t = SceneTerrain::flat(4, 1);
         t.origin = {1, 2, 3};
         t.heights[1] = 1;
         const auto a = t.raycast({{1.25f, 10, 3.25f}, {0, -1, 0}});
         const auto b = t.raycast({{1.75f, 10, 3.75f}, {0, -1, 0}});
         require(a.hit && b.hit && near(a.point.y, 2.25f) &&
                     near(b.point.y, 2.25f),
                 "Diagonal ou origem incorreta.");
       }},
      {"raios fora e limite",
       [] {
         auto t = *fixture().terrain;
         require(!t.raycast({{30, 10, 30}, {0, -1, 0}}).hit &&
                     !t.raycast({{0, 10, 0}, {0, -1, 0}}, 2).hit,
                 "Raio fora atingiu.");
       }},
      {"colisao coincide com superficie",
       [] {
         auto d = fixture();
         for (int n = 0; n < 10; ++n)
           brush(*d.terrain, TerrainBrush::Raise);
         auto w = buildCollisionWorld(d);
         for (float x : {-2.7f, -.25f, .8f, 2.1f}) {
           Ray r{{x, 10, .2f}, {0, -1, 0}};
           const auto a = d.terrain->raycast(r), b = w->raycast(r, 20);
           require(a.hit && b.hit && near(a.point.y, b.point.y, .005f),
                   "Desenho e fisica diferem.");
         }
         require(w->triangleCount() == 512, "Contagem incorreta.");
       }},
      {"capsula pousa e caminha no terreno",
       [] {
         auto d = fixture();
         auto w = buildCollisionWorld(d);
         CapsuleMotor c(w, {0, 2, 0}, .3f, 1.8f, 1.1f, 50);
         CapsuleMove m;
         for (int n = 0; n < 240; ++n)
           m = c.move({.5f, -2, 0}, 1.f / 120, .5f, true);
         require(m.grounded && std::abs(m.position.y) < .05f &&
                     m.position.x > .8f,
                 "Personagem nao apoiou.");
       }},
      {"corpo dinamico repousa no relevo",
       [] {
         auto d = fixture();
         std::fill(d.terrain->heights.begin(), d.terrain->heights.end(), 1);
         SceneObject o;
         o.id = "caixa";
         o.name = "Caixa";
         o.collision = true;
         o.boxCollider.fitModel = false;
         o.boxCollider.shape = ColliderShape::OrientedBox;
         o.rigidBody.emplace();
         o.position = {0, 4, 0};
         d.objects.push_back(o);
         auto w = buildPhysicsWorld(d);
         for (int n = 0; n < 600; ++n)
           w->step(1.f / 120);
         require(near(w->bodyState("caixa")->position.y, 1.5f, .01f),
                 "Corpo nao pousou no terreno.");
       }},
      {"salvar reabrir v10 e cores",
       [&] {
         auto d = fixture();
         brush(*d.terrain, TerrainBrush::Raise);
         brush(*d.terrain, TerrainBrush::Paint);
         d.save(root / "Terreno.scene.json");
         const auto copy = SceneDocument::load(root / "Terreno.scene.json");
         require(copy.terrain->signature() == d.terrain->signature() &&
                     nlohmann::json::parse(d.serialize(root / "x.json"))
                             .at("version") == 10,
                 "Persistencia perdeu amostras.");
       }},
      {"terreno exige v10",
       [&] {
         auto d = fixture();
         auto j = nlohmann::json::parse(d.serialize(root / "x.json"));
         j["version"] = 9;
         std::ofstream(root / "bad.json") << j;
         require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                 "Aceitou terreno em v9.");
       }},
      {"grade JSON fracionaria ou truncada recusada",
       [&] {
         auto j = nlohmann::json::parse(fixture().serialize(root / "x.json"));
         j["terrain"]["cells"] = 16.5;
         std::ofstream(root / "bad.json") << j;
         require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                 "Aceitou fracao.");
         j["terrain"]["cells"] = 16;
         j["terrain"]["heights"] = nlohmann::json::array();
         std::ofstream(root / "bad.json") << j;
         require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                 "Aceitou grade truncada.");
       }},
      {"cena antiga conserva versao",
       [&] {
         SceneDocument d;
         require(nlohmann::json::parse(d.serialize(root / "x.json"))
                         .at("version") == 3,
                 "Cena vazia migrou sem necessidade.");
       }},
      {"terreno nao pertence a prefab",
       [] {
         auto d = fixture();
         d.prefabId = "prefab";
         require(fails([&] { d.validate(); }), "Prefab recebeu terreno.");
       }},
      {"reimportacao preserva terreno local",
       [] {
         auto d = fixture();
         brush(*d.terrain, TerrainBrush::Raise);
         auto next = d.reimport(SceneDocument{});
         require(next.terrain &&
                     next.terrain->signature() == d.terrain->signature(),
                 "Reimportacao apagou terreno.");
       }},
      {"recuperacao preserva alturas e pintura",
       [&] {
         auto d = fixture();
         brush(*d.terrain, TerrainBrush::Raise);
         brush(*d.terrain, TerrainBrush::Paint);
         editor::RecoveryStore s(root / "Recovery");
         editor::RecoverySnapshot snap;
         snap.scene = d;
         snap.scenePath = root / "Recover.scene.json";
         snap.needsLocation = true;
         s.write(snap);
         require(s.read().scene.terrain->signature() == d.terrain->signature(),
                 "Recuperacao perdeu terreno.");
       }},
      {"sessao separa autoria e reinicia",
       [] {
         auto d = fixture();
         const auto hash = d.terrain->signature();
         game::SceneSession session;
         session.reset(d, sceneCollisions(d));
         for (int n = 0; n < 120; ++n)
           session.update(1.f / 60, {});
         require(session.renderDocument().terrain->signature() == hash &&
                     d.terrain->signature() == hash,
                 "Simulacao alterou terreno.");
         session.clear();
         session.reset(d, sceneCollisions(d));
         require(session.physics()->triangleCount() == 512,
                 "Reiniciar perdeu terreno.");
       }},
      {"exportacao portatil inclui alturas e pintura",
       [&] {
         auto p = createProject(root / "Project", "Terreno");
         auto d = fixture();
         brush(*d.terrain, TerrainBrush::Raise);
         brush(*d.terrain, TerrainBrush::Paint);
         d.save(p.startScene);
         std::ofstream(root / "Runtime.exe") << "runtime fixture"; prepareRuntimeFixture(root / "Runtime.exe");
         exportProject(p, root / "Runtime.exe", root / "Export");
         const auto copy =
             SceneDocument::load(root / "Export/Data/Inicial.scene.json");
         require(copy.terrain->signature() == d.terrain->signature() &&
                     buildCollisionWorld(copy)->triangleCount() == 512,
                 "Exportacao perdeu terreno.");
       }},
      {"grade maxima serializa no orcamento", [&] {
         auto d = fixture();
         d.terrain = SceneTerrain::flat(128, 4);
         d.save(root / "Max.scene.json");
         require(
             fs::file_size(root / "Max.scene.json") <
                     SceneDocument::maxFileBytes &&
                 SceneDocument::load(root / "Max.scene.json").terrain->cells ==
                     128,
             "Grade maxima nao e portatil.");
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
            << " verificacoes de terreno passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-terrain-", 0) == 0)
    fs::remove_all(root);
  return failures ? 1 : 0;
}
