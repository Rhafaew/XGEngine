#include "RuntimeFixture.hpp"
#include "engine/CharacterController.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/PlayerCamera.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneGraph.hpp"
#include "game/MovementTuning.hpp"
#include "raymath.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
using namespace engine;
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
    } catch (...) {
        return true;
    }
}
std::shared_ptr<CollisionWorld> floor() {
    auto w = std::make_shared<CollisionWorld>();
    w->addBox({{-100, -1, -100}, {100, 0, 100}}, MatrixIdentity(), true);
    return w;
}
void tick(CharacterController &p, const std::shared_ptr<const CollisionWorld> &w, MovementInput input = {},
          int frames = 1, int fps = 60) {
    for (int i = 0; i < frames; ++i)
        p.update(input, 1.f / fps, {}, nullptr, nullptr, w);
}
std::vector<CollisionTriangle> ramp(float rise, float length = 6) {
    return {{{0, 0, -2}, {0, 0, 2}, {length, rise, 2}}, {{0, 0, -2}, {length, rise, 2}, {length, rise, -2}}};
}
SceneDocument boxes() {
    SceneDocument s;
    SceneObject o;
    o.id = "floor";
    o.name = "Piso";
    o.collision = true;
    o.boxCollider.fitModel = false;
    o.boxCollider.center = {0, -.5f, 0};
    o.boxCollider.size = {30, 1, 30};
    o.boxCollider.shape = ColliderShape::OrientedBox;
    s.objects.push_back(o);
    return s;
}
} // namespace
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    const auto fixture = std::filesystem::absolute(argv[1]);
    const auto temp = std::filesystem::temp_directory_path() /
                      std::filesystem::u8path("first-engine-collision-" + newSceneId());
    std::filesystem::create_directories(temp);
    const std::vector<std::pair<const char *, std::function<void()>>> cases{
        {"capsula repousa sem deriva em 30 60 144 FPS",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = floor();
                 w->finish();
                 CharacterController p;
                 p.reset({0, 2, 0});
                 tick(p, w, {}, fps * 3, fps);
                 require(p.grounded() && near(p.position().y, 0, .012f), "Sem apoio estavel.");
                 const auto y = p.position().y;
                 tick(p, w, {}, fps * 3, fps);
                 require(near(p.position().y, y, .002f), "Deriva em repouso.");
             }
         }},
        {"caixa orientada nao fecha cantos vazios do AABB",
         [] {
             auto w = floor();
             w->addBox({{-2, 0, -.2f}, {2, 3, .2f}}, MatrixRotateY(45 * DEG2RAD), true);
             w->finish();
             require(!w->raycast({{1.3f, 4, 1.3f}, {0, -1, 0}}, 3).hit, "Canto vazio bloqueado.");
             require(w->raycast({{0, 4, 0}, {0, -1, 0}}, 3).hit, "Centro deixou de colidir.");
         }},
        {"capsula passa pelo canto vazio de caixa girada",
         [] {
             auto w = floor();
             w->addBox({{-2, 0, -.2f}, {2, 3, .2f}}, MatrixRotateY(45 * DEG2RAD), true);
             w->finish();
             CharacterController p;
             p.reset({1.4f, 0, 1.4f});
             tick(p, w);
             tick(p, w, {{1, 0, 0}}, 30);
             require(p.position().x > 3.3f, "AABB ainda funciona como parede.");
         }},
        {"escala nao uniforme e cisalhamento seguem oito cantos",
         [] {
             auto w = floor();
             const auto matrix = MatrixMultiply(MatrixRotateZ(.3f), MatrixScale(2, 1, 1));
             w->addBox({{-1, -.1f, -1}, {1, .1f, 1}}, MatrixMultiply(matrix, MatrixTranslate(0, 3, 0)), true);
             w->finish();
             const auto hit = w->raycast({{0, 6, 0}, {0, -1, 0}}, 6);
             require(hit.hit && hit.point.y > 3 && hit.point.y < 3.2f && hit.normal.y > .8f,
                     "Forma transformada perdeu inclinacao.");
         }},
        {"rampa de trinta graus sobe sem pulo e mantem apoio",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = floor();
                 w->addMesh(ramp(3.4641f));
                 w->finish();
                 CharacterController p;
                 p.reset({-.8f, 0, 0});
                 tick(p, w);
                 tick(p, w, {{1, 0, 0}}, int(fps * 1.5f), fps);
                 require(p.position().x > 3 && p.position().y > 1.7f && p.grounded(),
                         "Rampa caminhavel bloqueou ou perdeu apoio.");
             }
         }},
        {"rampa descendo nao alterna voo e chao",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = floor();
                 w->addMesh(ramp(3));
                 w->finish();
                 CharacterController p;
                 p.reset({5, 3.2f, 0});
                 tick(p, w, {}, fps, fps);
                 int unsupported = 0;
                 for (int i = 0; i < fps; ++i) {
                     tick(p, w, {{-1, 0, 0}}, 1, fps);
                     unsupported += !p.grounded();
                 }
                 require(p.position().x < 2 && unsupported < 3, "Descida perdeu contato.");
             }
         }},
        {"encosta acima de 48 graus nao pode ser escalada",
         [] {
             auto w = floor();
             w->addMesh(ramp(10, 4));
             w->finish();
             CharacterController p;
             p.reset({-.8f, 0, 0});
             tick(p, w);
             tick(p, w, {{1, 0, 0}}, 180);
             require(p.position().x < .8f && p.position().y < .6f, "Escalou encosta proibida.");
         }},
        {"malha curva tem alturas e normais reais",
         [] {
             auto w = std::make_shared<CollisionWorld>();
             std::vector<CollisionTriangle> t;
             for (int i = 0; i < 40; ++i) {
                 float a = i * .25f, b = a + .25f, ya = .4f * std::sin(a * .6f), yb = .4f * std::sin(b * .6f);
                 t.push_back({{a, ya, -2}, {a, ya, 2}, {b, yb, 2}});
                 t.push_back({{a, ya, -2}, {b, yb, 2}, {b, yb, -2}});
             }
             w->addMesh(t);
             w->finish();
             for (int fps : {30, 60, 144}) {
                 CharacterController p;
                 p.reset({.5f, 1, 0});
                 tick(p, w, {}, fps, fps);
                 tick(p, w, {{1, 0, 0}}, fps * 2, fps);
                 require(p.position().x > 8 && p.grounded() &&
                             std::abs(p.position().y - .4f * std::sin(p.position().x * .6f)) < .045f,
                         "Contato nao acompanha curvatura.");
             }
         }},
        {"degraus de 25 e 50 cm sobem andando",
         [] {
             for (float h : {.25f, .5f})
                 for (int fps : {30, 60, 144}) {
                     auto w = floor();
                     w->addBox({{0, 0, -2}, {3, h, 2}}, MatrixIdentity(), true);
                     w->finish();
                     CharacterController p;
                     p.reset({-.8f, 0, 0});
                     tick(p, w);
                     tick(p, w, {{1, 0, 0}}, fps / 2, fps);
                     require(p.position().x > .9f && near(p.position().y, h) && p.grounded(),
                             "Degrau baixo bloqueado.");
                 }
         }},
        {"degrau de 75 cm exige salto",
         [] {
             auto w = floor();
             w->addBox({{0, 0, -2}, {3, .75f, 2}}, MatrixIdentity(), true);
             w->finish();
             CharacterController p;
             p.reset({-.8f, 0, 0});
             tick(p, w);
             tick(p, w, {{1, 0, 0}}, 120);
             require(p.position().x < 0 && p.position().y < .1f, "Capsula escalou alem do limite.");
         }},
        {"teto impede tentativa de subir degrau",
         [] {
             auto w = floor();
             w->addBox({{0, 0, -2}, {3, .5f, 2}}, MatrixIdentity(), true);
             w->addBox({{-.8f, 1.9f, -2}, {3, 2.2f, 2}}, MatrixIdentity(), true);
             w->finish();
             CharacterController p;
             p.reset({-1.2f, 0, 0});
             tick(p, w);
             tick(p, w, {{1, 0, 0}}, 90);
             require(p.position().x < 0 && p.position().y < .15f, "Degrau atravessou teto.");
         }},
        {"salto de corrida alcança bloco de 1,25 m",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = floor();
                 w->addBox({{-.8f, 0, -2}, {.8f, 1.25f, -.5f}}, MatrixIdentity(), true);
                 w->finish();
                 CharacterController p(game::explorationMovement());
                 p.reset({0, 0, 0});
                 tick(p, w);
                 bool reached = false;
                 for (int i = 0; i < fps * 2; ++i) {
                     MovementInput input{{0, 0, -1}, true, i == 0};
                     if (p.position().z < -.95f)
                         input.direction = {};
                     tick(p, w, input, 1, fps);
                     reached |= p.grounded() && near(p.position().y, 1.25f);
                 }
                 require(reached, "Salto nao alcancou plataforma.");
             }
         }},
        {"salto parado mantém altura e corte ao soltar",
         [] {
             auto apex = [](bool cut) {
                 auto w = floor();
                 w->finish();
                 CharacterController p;
                 p.reset({0, 0, 0});
                 tick(p, w);
                 float y = 0;
                 for (int i = 0; i < 150; ++i) {
                     MovementInput input;
                     input.jumpPressed = i == 0;
                     input.jumpReleased = cut && i == 5;
                     tick(p, w, input);
                     y = std::max(y, p.position().y);
                 }
                 return y;
             };
             const float full = apex(false), shortJump = apex(true);
             require(full > 1.42f && full < 1.55f && shortJump < full - .3f, "Integracao do salto mudou.");
         }},
        {"teto cancela subida sem atravessamento",
         [] {
             auto w = floor();
             w->addBox({{-3, 2.2f, -3}, {3, 2.3f, 3}}, MatrixIdentity(), true);
             w->finish();
             CharacterController p;
             p.reset({0, 0, 0});
             tick(p, w);
             float y = 0;
             for (int i = 0; i < 120; ++i) {
                 MovementInput input;
                 input.jumpPressed = i == 0;
                 tick(p, w, input);
                 y = std::max(y, p.position().y);
             }
             require(y < .42f && p.grounded(), "Cabeca atravessou teto.");
         }},
        {"agachar respeita teto e impede levantar",
         [] {
             auto w = floor();
             w->addBox({{0, 1.45f, -2}, {4, 1.6f, 2}}, MatrixIdentity(), true);
             w->finish();
             CharacterController p;
             p.reset({-.8f, 0, 0});
             tick(p, w);
             MovementInput input;
             input.direction = {1, 0, 0};
             input.crouch = true;
             tick(p, w, input, 60);
             tick(p, w);
             require(p.crouched() && p.position().x > .5f && p.eyePosition().y < 1.4f,
                     "Postura atravessou teto.");
         }},
        {"parede fina bloqueia queda e corrida rapidas",
         [] {
             for (int fps : {30, 60, 144}) {
                 auto w = floor();
                 w->addBox({{0, 0, -3}, {.005f, 30, 3}}, MatrixIdentity(), true);
                 w->addMesh({{{-5, 4, -5}, {-5, 4, 5}, {5, 4, 5}}, {{-5, 4, -5}, {5, 4, 5}, {5, 4, -5}}});
                 w->finish();
                 CharacterController p;
                 p.reset({-2, 20, 0});
                 CharacterState state = p.state();
                 state.horizontalVelocity = {40, 0, 0};
                 state.verticalVelocity = -50;
                 state.airSpeedLimit = 40;
                 p.restore(state);
                 tick(p, w, {}, fps, fps);
                 require(p.position().x < -.29f && p.position().y > 3.99f, "Atravessou superficie fina.");
             }
         }},
        {"diagonal contra parede desliza sem perder tangente",
         [] {
             auto w = floor();
             w->addBox({{0, 0, -10}, {.1f, 4, 10}}, MatrixIdentity(), true);
             w->finish();
             CharacterController p;
             p.reset({-1, 0, 0});
             tick(p, w);
             tick(p, w, {{1, 0, 1}}, 120);
             require(p.position().x < -.29f && p.position().z > 5, "Deslizamento lateral travou.");
         }},
        {"camera consulta superficie real e reserva raio",
         [] {
             auto w = floor();
             w->addBox({{-2, 0, -.2f}, {2, 3, .2f}}, MatrixRotateY(45 * DEG2RAD), true);
             w->finish();
             const auto hit = w->raycast({{0, 1, -3}, {0, 0, 1}}, 6, .18f);
             require(hit.hit && hit.distance < 3 && hit.distance > 2, "Varredura da camera incorreta.");
             PlayerCamera c;
             c.toggleMode();
             const auto view = c.view({0, 1, -1}, {}, nullptr, w.get());
             require(std::isfinite(view.position.x), "Camera invalida.");
         }},
        {"v8 persiste forma e v3 preserva caixa antiga",
         [&] {
             auto s = boxes();
             auto text = s.serialize(fixture.parent_path() / "tmp.scene.json");
             require(nlohmann::json::parse(text)["version"] == 8, "Forma nova sem v8.");
             s.objects[0].boxCollider.shape = ColliderShape::WorldBox;
             require(
                 nlohmann::json::parse(s.serialize(fixture.parent_path() / "tmp.scene.json"))["version"] == 3,
                 "Legado mudou sem necessidade.");
         }},
        {"forma invalida e malha sem modelo sao rejeitadas",
         [] {
             auto s = boxes();
             s.objects[0].boxCollider.shape = ColliderShape(99);
             require(fails([&] { s.validate(); }), "Enum invalido aceito.");
             s.objects[0].boxCollider.shape = ColliderShape::StaticMesh;
             require(fails([&] { s.validate(); }), "Malha sem modelo aceita.");
         }},
        {"prefab preserva ajuste local da forma",
         [&] {
             auto s = boxes();
             s.objects[0].local = true;
             const auto prefab = makePrefab(s, {"floor"}, "Colisor");
             require(prefab.objects[1].boxCollider.shape == ColliderShape::OrientedBox,
                     "Prefab perdeu forma.");
         }},
        {"demo GLB CPU respeita buraco da passagem e transformacoes",
         [&] {
             const auto s = SceneDocument::load(fixture);
             const auto scene = sceneCollisions(s);
             require(scene.collisionWorld && scene.collisionWorld->triangleCount() > 100,
                     "Malhas nao foram construidas.");
             const auto hit = scene.collisionWorld->raycast({{0, 5, 0}, {0, -1, 0}}, 10);
             require(hit.hit, "Piso da demo ausente.");
             require(!scene.collisionWorld->raycast({{0, 1, 0}, {0, 0, -1}}, 4).hit,
                     "Vazio da passagem foi fechado.");
             require(scene.collisionWorld->raycast({{1.5f, 1, 0}, {0, 0, -1}}, 4).hit,
                     "Pilar da passagem desapareceu.");
         }},
        {"personagem atravessa abertura real do GLB",
         [&] {
             const auto s = SceneDocument::load(fixture);
             const auto world = sceneCollisions(s).collisionWorld;
             for (int fps : {30, 60, 144}) {
                 CharacterController p;
                 p.reset({0, 0, 0});
                 tick(p, world);
                 tick(p, world, {{0, 0, -1}}, fps, fps);
                 require(p.position().z < -3.5f, "AABB da passagem fechou abertura.");
             }
         }},
        {"salvar reabrir e copiar mantem malhas e formas",
         [&] {
             auto s = SceneDocument::load(fixture);
             const auto path = temp / "Portable/Cena.scene.json";
             savePortableScene(s, path);
             auto reopened = SceneDocument::load(path);
             require(reopened.objects[1].boxCollider.shape == ColliderShape::StaticMesh &&
                         sceneCollisions(reopened).collisionWorld->triangleCount() > 100,
                     "Copia portatil perdeu colisao.");
             auto json = nlohmann::json::parse(reopened.serialize(path));
             json["version"] = 7;
             std::ofstream(temp / "old.json") << json;
             require(fails([&] { SceneDocument::load(temp / "old.json"); }),
                     "Versao antiga ignorou formas novas.");
         }},
        {"malha desativada nao exige ler arquivo ausente",
         [&] {
             auto s = SceneDocument::load(fixture);
             for (auto &o : s.objects)
                 o.boxCollider.enabled = false;
             for (auto &a : s.assets)
                 a.file = temp / (a.id + "-ausente.glb");
             require(sceneCollisions(s).collisionWorld->bodyCount() == 0,
                     "Desativado tentou carregar malha.");
         }},
        {"exportacao inclui colisao e recusa malha ausente antes de publicar",
         [&] {
             auto p = createProject(temp / "Project", "Colisoes");
             auto s = SceneDocument::load(fixture);
             savePortableScene(s, p.startScene);
             std::ofstream(temp / "Runtime.exe") << "runtime fixture"; prepareRuntimeFixture(temp / "Runtime.exe");
             exportProject(p, temp / "Runtime.exe", temp / "Export");
             auto exported = SceneDocument::load(temp / "Export/Data/Inicial.scene.json");
             require(sceneCollisions(exported).collisionWorld->triangleCount() > 100,
                     "Exportacao perdeu superficie.");
             auto source = SceneDocument::load(p.startScene);
             source.assets[1].file = temp / "Missing.glb";
             source.save(p.startScene);
             require(fails([&] { exportProject(p, temp / "Runtime.exe", temp / "InvalidExport"); }) &&
                         !std::filesystem::exists(temp / "InvalidExport"),
                     "Falha publicou pacote incompleto.");
         }},
        {"geometria degenerada recusa sem publicar corpo",
         [] {
             auto w = floor();
             const auto count = w->bodyCount();
             require(fails([&] { w->addMesh({{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}}); }) &&
                         w->bodyCount() == count,
                     "Malha degenerada publicou corpo.");
         }},
        {"reiniciar e restaurar nao reutiliza posicao do motor", [] {
             auto w = floor();
             w->finish();
             CharacterController p;
             p.reset({0, 0, 0});
             tick(p, w);
             tick(p, w, {{1, 0, 0}}, 90);
             p.reset({-4, 0, 0});
             tick(p, w);
             require(near(p.position().x, -4), "Reset manteve motor antigo.");
             auto state = p.state();
             state.position.x = 6;
             require(p.restore(state), "Restore recusado.");
             tick(p, w);
             require(near(p.position().x, 6), "Restore manteve motor antigo.");
         }}};
    int failures = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "OK " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "FALHOU " << c.first << ": " << e.what() << '\n';
        }
    std::filesystem::remove_all(temp);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de colisao passaram.\n";
    return failures ? 1 : 0;
}
