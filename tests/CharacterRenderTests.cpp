#include "CharacterFixture.hpp"
#include "engine/CharacterController.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneRenderer.hpp"
#include "game/CharacterPlayer.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
namespace fs = std::filesystem;
using namespace engine;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> bool fails(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
struct Pixels {
    std::vector<Color> colors;
    Image image() { return {colors.data(), 640, 480, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}; }
};
Pixels capture(SceneRenderer &renderer, const SceneDocument &scene, game::CharacterPlayer &avatar,
               bool shadows = false, bool collisions = false) {
    const auto target = LoadRenderTexture(640, 480);
    Camera3D camera{{3, 2.1f, 4}, {0, .9f, 0}, {0, 1, 0}, 40, CAMERA_PERSPECTIVE};
    BeginDrawing();
    renderer.prepareLighting(scene, camera, false,
                             shadows
                                 ? std::function<void(Shader)>([&](Shader shader) { avatar.draw(shader); })
                                 : std::function<void(Shader)>{});
    BeginTextureMode(target);
    ClearBackground(scene.background);
    BeginMode3D(camera);
    renderer.draw(scene, camera.position);
    avatar.draw(renderer.shader());
    if (collisions) {
        const SceneGraph graph(scene);
        for (std::size_t i = 0; i < scene.objects.size(); ++i)
            renderer.drawCollider(scene, scene.objects[i], graph.world(i),
                                  scene.objects[i].boxCollider.sensor ? VIOLET : SKYBLUE);
    }
    renderer.finishLighting();
    renderer.drawWater(scene,camera,.5f);
    EndMode3D();
    renderer.waterOverlay(scene,camera,640,480);
    EndTextureMode();
    EndDrawing();
    auto image = LoadImageFromTexture(target.texture);
    ImageFlipVertical(&image);
    const auto colors = LoadImageColors(image);
    Pixels out;
    out.colors.assign(colors, colors + 640 * 480);
    UnloadImageColors(colors);
    UnloadImage(image);
    UnloadRenderTexture(target);
    return out;
}
int difference(const Pixels &a, const Pixels &b) {
    int n = 0;
    for (std::size_t i = 0; i < a.colors.size(); ++i) {
        auto x = a.colors[i], y = b.colors[i];
        if (std::abs(int(x.r) - y.r) + std::abs(int(x.g) - y.g) + std::abs(int(x.b) - y.b) > 12)
            ++n;
    }
    return n;
}
} // namespace
int main(int argc, char **argv) {
    const auto root = fs::temp_directory_path() / ("engine-character-render-" + newSceneId());
    fs::create_directory(root);
    const auto glb =
        fs::path(__FILE__).parent_path().parent_path() / "assets/character/editable-mannequin.character.glb";
    const auto qa = argc > 1 ? fs::absolute(fs::u8path(argv[1])) : fs::path{};
    if (!qa.empty())
        fs::create_directories(qa);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(640, 480, "Character resource checks");
    if (!IsWindowReady())
        return 2;
    int failed = 0;
    try {
        auto settings = defaultCharacterSettings(glb, inspectCharacter(glb));
        auto scene = basicScene(root / "Assets");
        SceneRenderer renderer;
        renderer.load(scene);
        game::CharacterPlayer avatar(settings);
        const auto ground = renderer.collisions(scene);
        const auto &info = avatar.info();
        const auto save = [&](Pixels p, const char *name) {
            if (!qa.empty())
                ExportImage(p.image(), (qa / name).u8string().c_str());
        };
        const std::vector<std::pair<const char *, std::function<void()>>> cases{
            {"GLB humanoide carrega malha esqueleto e sete clipes na GPU",
             [&] {
                 require(info.bones.size() == 20 && info.clips.size() == 7 && info.vertices > 30000,
                         "Recurso nao conservou os dados.");
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 auto p = capture(renderer, scene, avatar);
                 int blue = 0;
                 for (auto c : p.colors)
                     if (c.b > c.r * 1.3f && c.g > c.r * 1.15f)
                         ++blue;
                 require(blue > 1000, "Malha do personagem nao foi desenhada.");
                 save(p, "t13-repouso.png");
             }},
            {"clipes e ritmo mudam a malha sem recompilar",
             [&] {
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const auto idle = capture(renderer, scene, avatar);
                 avatar.preview(1, .23f, {0, 0, 0}, ground);
                 const auto walk = capture(renderer, scene, avatar);
                 require(difference(idle, walk) > 300, "Trocar clip nao alterou malha.");
                 auto fast = settings;
                 fast.states[1].rate = 2;
                 avatar.configure(fast);
                 avatar.preview(1, .23f, {0, 0, 0}, ground);
                 require(difference(walk, capture(renderer, scene, avatar)) > 200, "Ritmo nao alterou pose.");
                 avatar.configure(settings);
                 avatar.previewClip("CrouchDown", .2f, {0, 0, 0}, ground);
                 require(difference(walk, capture(renderer, scene, avatar)) > 200,
                         "Clip livre nao alterou previa.");
                 avatar.preview(1, .23f, {0, 0, 0}, ground);
                 require(difference(walk, capture(renderer, scene, avatar)) == 0,
                         "Previa livre alterou os vinculos configurados.");
                 save(walk, "t13-caminhada.png");
             }},
            {"passos acompanham os dois pes em caminhada corrida e agachamento a 30 60 144 FPS", [&] {
                 for (int state : {1, 2, 5}) {
                     std::vector<float> reference;
                     for (int fps : {60, 30, 144}) {
                         game::CharacterPlayer actor(settings);
                         const float speed = state == 2 ? settings.runSpeed : settings.walkSpeed;
                         std::vector<float> times;
                         int sides[2]{};
                         for (int n = 1; n <= fps * 4; ++n) {
                             const float t = float(n) / fps;
                             actor.update({0, 0, speed * t}, {0, 0, 1}, {0, 0, speed}, true,
                                          state == 5 ? 1.f : 0.f, 1.f / fps, ground);
                             for (int side : actor.footsteps()) {
                                 ++sides[side];
                                 times.push_back(t);
                             }
                         }
                         require(sides[0] >= 3 && sides[1] >= 3 && times.size() < 30,
                                 "Contatos ausentes ou repetidos na mesma passada.");
                         if (reference.empty()) reference = times;
                         else {
                             require(std::abs(int(reference.size()) - int(times.size())) <= 1,
                                     "Cadencia depende do FPS.");
                             for (std::size_t n = 0; n < std::min(times.size(), reference.size()); ++n)
                                 require(std::abs(times[n] - reference[n]) < .04f,
                                         "Evento nao acompanha tempo do clip.");
                         }
                     }
                 }
             }},
            {"evento de passo coincide com fase baixa do pe antes do IK", [&] {
                 auto s = settings; s.footIK = false;
                 for (int state : {1, 2}) {
                     game::CharacterPlayer actor(s), probe(s);
                     const auto clip = std::find_if(info.clips.begin(), info.clips.end(),
                         [&](const auto &c) { return c.name == s.states[state].clip; });
                     float low[2]{INFINITY, INFINITY}, high[2]{-INFINITY, -INFINITY};
                     for (int frame = 0; frame < 240; ++frame) {
                         probe.preview(state, clip->duration * frame / 240, {}, ground);
                         for (int side = 0; side < 2; ++side) {
                             const float y = probe.boneWorld(info.leg[side][2]).y;
                             low[side] = std::min(low[side], y); high[side] = std::max(high[side], y);
                         }
                     }
                     const float speed = state == 2 ? s.runSpeed : s.walkSpeed;
                     int contacts = 0;
                     for (int n = 0; n < 360; ++n) {
                         actor.update({}, {0, 0, 1}, {0, 0, speed}, true, 0, 1.f / 120, ground);
                         if (n < 60) continue; // Blend from idle must finish first.
                         for (int side : actor.footsteps()) {
                             ++contacts;
                             require(actor.boneWorld(info.leg[side][2]).y < low[side] + .32f * (high[side] - low[side]),
                                     "Som disparou com o pe no alto.");
                         }
                     }
                     require(contacts >= 4, "Teste nao atravessou contatos.");
                 }
             }},
            {"curvas nao duplicam passos e repouso salto natacao e previa sao silenciosos", [&] {
                 game::CharacterPlayer straight(settings), turning(settings);
                 for (int n = 0; n < 240; ++n) {
                     const float angle = n * .03f;
                     straight.update({}, {0, 0, 1}, {0, 0, 4.8f}, true, 0, 1.f / 60, ground);
                     turning.update({}, {std::sin(angle), 0, std::cos(angle)}, {0, 0, 4.8f}, true, 0, 1.f / 60, ground);
                     require(straight.footsteps() == turning.footsteps(), "IK de curva inventou contato.");
                 }
                 for (int mode = 0; mode < 3; ++mode)
                     for (int n = 0; n < 120; ++n) {
                         turning.update({}, {0, 0, 1}, mode == 0 ? Vector3{} : Vector3{0, 2, 2},
                                        mode != 1, 0, 1.f / 60, ground, mode == 2);
                         require(turning.footsteps().empty(), "Contato fora de locomocao terrestre.");
                     }
                 turning.preview(1, .3f, {}, ground);
                 require(turning.footsteps().empty(), "Previa emitiu contato antigo.");
             }},
            {"ritmo configurado do clip controla igualmente pose e cadencia", [&] {
                 int counts[2]{};
                 for (int rate = 1; rate <= 2; ++rate) {
                     auto s = settings; s.states[1].rate = float(rate);
                     game::CharacterPlayer actor(s);
                     for (int n = 0; n < 600; ++n) {
                         actor.update({}, {0, 0, 1}, {0, 0, s.walkSpeed}, true, 0, 1.f / 60, ground);
                         counts[rate - 1] += int(actor.footsteps().size());
                     }
                 }
                 require(std::abs(counts[1] - counts[0] * 2) <= 2,
                         "Cadencia nao acompanha ritmo editado.");
             }},
            {"movimento do clip nao desloca o controlador no mundo",
             [&] {
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const float originalHeight = avatar.boneWorld(info.head).y;
                 auto smaller = settings;
                 smaller.height = 1.6f;
                 avatar.configure(smaller);
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 require(std::abs(avatar.boneWorld(info.head).y / originalHeight - 1.6f / 1.8f) < .001f,
                         "Normalizacao de altura deformou o esqueleto.");
                 avatar.configure(settings);
                 for (float t : {0.f, .25f, 1.f, 4.f}) {
                     avatar.preview(1, t, {2, 0, 3}, ground);
                     const auto p = avatar.boneWorld(info.hips);
                     require(std::abs(p.x - 2) < .001f && std::abs(p.z - 3) < .001f,
                             "Root motion duplicou deslocamento.");
                 }
             }},
            {"corrida curvas e transicoes preservam comprimentos das pernas",
             [&] {
                 for (int fps : {30, 60, 144}) {
                     game::CharacterPlayer actor(settings);
                     float first[2][2]{};
                     actor.update({0, 0, 0}, {0, 0, 1}, {0, 0, 0}, true, 0, 1.f / fps, ground);
                     for (int side = 0; side < 2; ++side)
                         for (int n = 0; n < 2; ++n)
                             first[side][n] = Vector3Distance(actor.boneWorld(info.leg[side][n]),
                                                              actor.boneWorld(info.leg[side][n + 1]));
                     for (int n = 0; n < fps * 3; ++n) {
                         const float t = float(n) / fps, angle = t * 2;
                         const Vector3 f{std::sin(angle), 0, std::cos(angle)};
                         actor.update({std::sin(t), 0, std::cos(t)}, f, Vector3Scale(f, 4.8f), true,
                                      t > 2 ? 1.f : 0.f, 1.f / fps, ground);
                         for (int side = 0; side < 2; ++side)
                             for (int k = 0; k < 2; ++k) {
                                 const float length = Vector3Distance(actor.boneWorld(info.leg[side][k]),
                                                                      actor.boneWorld(info.leg[side][k + 1]));
                                 require(std::isfinite(length) && std::abs(length - first[side][k]) < .015f,
                                         "Perna esticou durante mistura ou IK.");
                             }
                     }
                 }
             }},
            {"apoio dos pes e agachamento respeitam piso e altura visual",
             [&] {
                 for (int n = 0; n < 60; ++n)
                     avatar.update({0, 0, 0}, {0, 0, 1}, {}, true, 1, 1.f / 60, ground);
                 require(avatar.state() == 4 && avatar.boneWorld(info.head).y < 1.35f,
                         "Agachamento nao baixou corpo.");
                 for (int side = 0; side < 2; ++side)
                     require(avatar.boneWorld(info.leg[side][2]).y > .02f, "Pe atravessou piso.");
                 save(capture(renderer, scene, avatar), "t13-agachado.png");
             }},
            {"salto acompanha subida descida e retorna ao estado de chao",
             [&] {
                 avatar.update({0, 0, 0}, {0, 0, 1}, {0, 0, 0}, true, 0, .016f, ground);
                 avatar.update({0, .7f, 0}, {0, 0, 1}, {0, 4, 0}, false, 0, .1f, ground);
                 const auto up = avatar.boneWorld(info.leg[0][2]);
                 require(avatar.state() == 3 && avatar.boneWorld(info.hips).y < 2,
                         "Animacao acrescentou altura ao salto fisico.");
                 avatar.update({0, .7f, 0}, {0, 0, 1}, {0, -4, 0}, false, 0, .1f, ground);
                 require(Vector3Distance(up, avatar.boneWorld(info.leg[0][2])) > .01f,
                         "Fase descendente nao alterou pose.");
                 avatar.update({0, 0, 0}, {0, 0, 1}, {}, true, 0, .1f, ground);
                 require(avatar.state() == 0, "Pouso nao retornou ao repouso.");
             }},
            {"falha de clip ou arquivo nao invalida personagem carregado",
             [&] {
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const auto before = capture(renderer, scene, avatar);
                 auto invalid = settings;
                 invalid.states[0].clip = "Ausente";
                 require(fails([&] { avatar.configure(invalid); }), "Clip ausente aceito.");
                 require(difference(before, capture(renderer, scene, avatar)) == 0,
                         "Falha alterou malha carregada.");
                 invalid = settings;
                 invalid.model = root / "Missing.glb";
                 require(fails([&] { game::CharacterPlayer bad(invalid); }), "Arquivo ausente aceito.");
             }},
            {"outro GLB com textura embutida substitui a aparencia sem alterar a "
             "origem",
             [&] {
                 const auto file = root / "Textured.character.glb";
                 character_fixture::textured(glb, file);
                 auto config = defaultCharacterSettings(file, inspectCharacter(file));
                 game::CharacterPlayer textured(config);
                 textured.preview(0, 0, {0, 0, 0}, ground);
                 auto p = capture(renderer, scene, textured);
                 int red = 0;
                 for (auto c : p.colors)
                     if (c.r > c.g * 1.8f && c.r > c.b * 1.8f)
                         ++red;
                 require(red > 1000, "Textura embutida nao apareceu no personagem.");
                 save(p, "t13-texturizado.png");
             }},
            {"personagem animado projeta e recebe luz e sombra compartilhadas",
             [&] {
                 avatar.preview(1, .25f, {0, 0, 0}, ground);
                 const auto off = capture(renderer, scene, avatar);
                 auto lit = scene;
                 lit.lighting.emplace();
                 lit.lighting->shadowDistance = 12;
                 const auto on = capture(renderer, lit, avatar, true);
                 require(difference(off, on) > 200, "Personagem nao participou do passe de sombra.");
                 save(on, "t13-sombra.png");
             }},
            {"T14 ray de apoio acompanha caixa inclinada e escala nao uniforme",
             [&] {
                 auto ramp = scene;
                 ramp.objects.resize(1);
                 auto &o = ramp.objects[0];
                 o.scale = {6, .2f, 4};
                 o.position = {0, 1, 0};
                 o.rotation = QuaternionFromEuler(0, .3f, .3f);
                 o.boxCollider.shape = ColliderShape::OrientedBox;
                 renderer.load(ramp);
                 const auto collision = renderer.collisions(ramp);
                 for (float x : {-.5f, 0.f, .5f}) {
                     const Ray ray{{x, 5, 0}, {0, -1, 0}};
                     const auto visual = renderer.raycast(ramp, ray);
                     const auto physical = collision.collisionWorld->raycast(ray, 10);
                     require(visual.hit && physical.hit &&
                                 Vector3Distance(visual.point, physical.point) < .003f &&
                                 Vector3DotProduct(visual.normal, physical.normal) > .995f,
                             "Ray do editor diverge do plano fisico.");
                 }
                 renderer.load(scene);
             }},
            {"T14 pes e pernas usam superficie inclinada real",
             [&] {
                 auto ramp = scene;
                 ramp.objects.resize(1);
                 auto &o = ramp.objects[0];
                 o.scale = {6, .2f, 4};
                 o.position = {0, 0, 0};
                 o.rotation = QuaternionFromAxisAngle({0, 0, 1}, .35f);
                 o.boxCollider.shape = ColliderShape::OrientedBox;
                 renderer.load(ramp);
                 const auto collision = renderer.collisions(ramp);
                 game::CharacterPlayer actor(settings);
                 CharacterController player;
                 player.reset({0, 1, 0});
                 for (int i = 0; i < 120; ++i)
                     player.update({}, 1.f / 60, {}, nullptr, nullptr, collision.collisionWorld);
                 require(player.grounded(), "Capsula nao apoiou na rampa.");
                 actor.preview(0, 0, player.position(), collision);
                 for (int side = 0; side < 2; ++side) {
                     const auto foot = actor.boneWorld(info.leg[side][2]);
                     const auto hit = collision.collisionWorld->raycast({{foot.x, 2, foot.z}, {0, -1, 0}}, 4);
                     require(hit.hit && foot.y >= hit.point.y + .005f && foot.y < hit.point.y + .23f,
                             "Pe usou topo do AABB ou atravessou rampa.");
                 }
                 save(capture(renderer, ramp, actor), "t14-pes-rampa.png");
                 renderer.load(scene);
             }},
            {"T14 superficies GLB da demo concordam com malha renderizada",
             [&] {
                 const auto demo = SceneDocument::load(fs::path(__FILE__).parent_path().parent_path() /
                                                       "assets/physics-demo/Colisoes.scene.json");
                 renderer.load(demo);
                 const auto collision = renderer.collisions(demo);
                 for (float x : {-5.f, -3.f, 0.f, 1.5f}) {
                     const Ray ray{{x, 5, -6}, {0, -1, 0}};
                     const auto a = renderer.raycast(demo, ray);
                     const auto b = collision.collisionWorld->raycast(ray, 10);
                     require(a.hit && b.hit && Vector3Distance(a.point, b.point) < .003f,
                             "GLB fisico nao coincide com vertices da GPU.");
                 }
                 require(!renderer.raycast(demo, {{0, 1, 0}, {0, 0, -1}}).hit &&
                             !collision.collisionWorld->raycast({{0, 1, 0}, {0, 0, -1}}, 4).hit,
                         "Ray de apoio fechou passagem.");
                 renderer.load(scene);
             }},
            {"T15 pose dinamica desenhada coincide com consulta fisica",
             [&] {
                 auto test = scene;
                 auto o = test.objects[0];
                 o.id = "dynamic";
                 o.name = "Caixa dinamica";
                 o.position = {1.3f, 2, 0};
                 o.scale = {1, 1, 1};
                 o.boxCollider.shape = ColliderShape::OrientedBox;
                 o.rigidBody.emplace();
                 o.boxCollider.filter.layer = 1;
                 test.objects.push_back(o);
                 renderer.load(test);
                 auto world = buildPhysicsWorld(test);
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const auto before = capture(renderer, test, avatar);
                 for (int n = 0; n < 360; ++n)
                     world->step(1.f / 120);
                 auto runtime = test;
                 world->writeTransforms(runtime);
                 const auto after = capture(renderer, runtime, avatar);
                 require(difference(before, after) > 500 && test.objects[1].position.y == 2,
                         "Render nao acompanhou queda ou alterou autoria.");
                 const Ray ray{{1.3f, 5, 0}, {0, -1, 0}};
                 const auto a = renderer.raycast(runtime, ray), b = world->raycast(ray, 10);
                 require(a.hit && b.hit && Vector3Distance(a.point, b.point) < .004f,
                         "Mesh desenhada diverge do corpo movido.");
                 save(after, "t15-corpo-em-repouso.png");
                 renderer.load(scene);
             }},
            {"T15 corpo movido participa da sombra na pose simulada",
             [&] {
                 auto test = scene;
                 auto o = test.objects[0];
                 o.id = "dynamic";
                 o.name = "Caixa dinamica";
                 o.position = {1.2f, 3, -.8f};
                 o.scale = {1, 1, 1};
                 o.boxCollider.shape = ColliderShape::OrientedBox;
                 o.rigidBody.emplace();
                 test.objects.push_back(o);
                 test.lighting.emplace();
                 test.lighting->shadowDistance = 12;
                 renderer.load(test);
                 auto world = buildPhysicsWorld(test);
                 for (int n = 0; n < 360; ++n)
                     world->step(1.f / 120);
                 world->writeTransforms(test);
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const auto shadow = capture(renderer, test, avatar);
                 auto off = test;
                 off.lighting->shadowQuality = 0;
                 const auto plain = capture(renderer, off, avatar);
                 require(difference(shadow, plain) > 100, "Sombra nao acompanhou corpo fisico.");
                 save(shadow, "t15-sombra-corpo.png");
                 renderer.load(scene);
             }},
            {"T15 volume de gatilho e visivel na depuracao sem bloquear raios", [&] {
                 auto test = scene;
                 auto zone = test.objects[0];
                 zone.id = "zone";
                 zone.name = "Area";
                 zone.position = {1.4f, 1, 0};
                 zone.scale = {1.5f, 2, 1.5f};
                 zone.modelEnabled = false;
                 zone.boxCollider.shape = ColliderShape::OrientedBox;
                 zone.boxCollider.sensor = true;
                 zone.boxCollider.filter = {3, 6};
                 test.objects.push_back(zone);
                 renderer.load(test);
                 avatar.preview(0, 0, {0, 0, 0}, ground);
                 const auto plain = capture(renderer, test, avatar);
                 const auto debug = capture(renderer, test, avatar, false, true);
                 require(difference(plain, debug) > 30, "Volume do sensor nao desenhado.");
                 const Ray ray{{1.4f, 5, 0}, {0, -1, 0}};
                 const auto a = renderer.raycast(test, ray);
                 const auto w = buildPhysicsWorld(test);
                 const auto b = w->raycast(ray, 10);
                 require(a.hit && b.hit && a.point.y < .01f && b.point.y < .01f,
                         "Sensor virou superficie para raios.");
                 save(debug, "t15-gatilho-debug.png");
                 renderer.load(scene);
             }},
            {"T16 elevar e pintar atualizam geometria e cores na GPU",[&]{
                SceneDocument d;d.terrain=SceneTerrain::flat(16,.5f);renderer.load(d);const auto initial=capture(renderer,d,avatar);for(int n=0;n<12;++n)brushTerrain(*d.terrain,{0,0,0},TerrainBrush::Raise,2,1,.1f,WHITE);const auto raised=capture(renderer,d,avatar);require(difference(initial,raised)>1000,"Malha nao mudou na GPU.");
                for(int n=0;n<20;++n)brushTerrain(*d.terrain,{0,0,0},TerrainBrush::Paint,4,3,.1f,{195,140,75,255});const auto painted=capture(renderer,d,avatar);require(difference(raised,painted)>1000,"Pintura nao chegou ao shader.");const Ray ray{{.3f,5,.1f},{0,-1,0}};const auto a=renderer.raycast(d,ray),b=renderer.collisions(d).collisionWorld->raycast(ray,10);require(a.hit&&b.hit&&std::abs(a.point.y-b.point.y)<.004f,"Fisica diverge da malha.");save(painted,"t16-pintura-relevo.png");renderer.load(scene);
            }},
            {"T16 cache de colisao ignora pintura e acompanha desfazer",[&]{
                SceneDocument d;d.terrain=SceneTerrain::flat(16,.5f);renderer.load(d);const auto before=*d.terrain;auto initial=renderer.collisions(d).collisionWorld;brushTerrain(*d.terrain,{},TerrainBrush::Paint,2,2,.1f,RED);require(initial==renderer.collisions(d).collisionWorld,"Pintura refez fisica.");brushTerrain(*d.terrain,{},TerrainBrush::Raise,2,2,.1f,WHITE);require(initial!=renderer.collisions(d).collisionWorld,"Alturas nao invalidaram fisica.");const auto raised=capture(renderer,d,avatar);d.terrain=before;const auto restored=capture(renderer,d,avatar);require(difference(raised,restored)>100,"Restaurar nao atualizou GPU.");renderer.load(scene);
            }},
            {"T16 terreno recebe e projeta sombras",[&]{
                auto d=scene;d.objects.clear();d.terrain=SceneTerrain::flat(32,.5f);d.lighting.emplace();renderer.load(d);const auto lit=capture(renderer,d,avatar,true);const auto stats=renderer.lightingStats();d.lighting->shadowQuality=0;const auto unshadowed=capture(renderer,d,avatar,true);require(stats.shadowMeshes>=1&&difference(lit,unshadowed)>100,"Terreno sem sombra compartilhada.");save(lit,"t16-sombras.png");renderer.load(scene);
            }},
            {"T17 agua aparece respeita terreno e muda cor",[&]{
                SceneDocument d;d.terrain=SceneTerrain::flat(16,.5f);std::fill(d.terrain->heights.begin(),d.terrain->heights.end(),-2);renderer.load(d);const auto dry=capture(renderer,d,avatar);d.water.emplace();d.water->surface.level=0;const auto wet=capture(renderer,d,avatar);require(difference(dry,wet)>5000,"Agua nao foi desenhada.");d.water->shallow={180,40,30,255};d.water->deep={140,20,30,255};const auto red=capture(renderer,d,avatar);require(difference(wet,red)>5000,"Cores ignoradas.");save(wet,"t17-agua.png");renderer.load(scene);
            }},
            {"T17 margem seca e nivel editado atualizam recorte",[&]{
                SceneDocument d;d.terrain=SceneTerrain::flat(16,.5f);d.water.emplace();d.water->surface.level=-1;d.water->surface.size={6,6};renderer.load(d);const auto below=capture(renderer,d,avatar);d.water->enabled=false;const auto dry=capture(renderer,d,avatar);require(difference(below,dry)==0,"Agua apareceu sobre terra seca.");d.water->enabled=true;d.water->surface.level=.3f;const auto flood=capture(renderer,d,avatar);require(difference(flood,dry)>1000,"Nivel nao inundou terreno.");renderer.load(scene);
            }},
            {"T17 aparencia de agua nao recria colisao",[&]{
                SceneDocument d;d.terrain=SceneTerrain::flat(16,.5f);d.water.emplace();renderer.load(d);const auto a=renderer.collisions(d).collisionWorld;d.water->surface.level=2;d.water->waves=3;require(a==renderer.collisions(d).collisionWorld,"Agua entrou na colisao solida.");renderer.load(scene);
            }},
            {"T17 personagem importado nada sem alterar comprimentos",[&]{
                game::CharacterPlayer swimmer(settings);swimmer.update({}, {0,0,1},{},true,0,0,ground);const auto idle=capture(renderer,scene,swimmer);for(int n=0;n<120;++n)swimmer.update({}, {0,0,1},{1,0,0},false,0,1.f/60,ground,true);const auto swimming=capture(renderer,scene,swimmer);require(difference(idle,swimming)>1000,"Pose de natacao ausente.");const auto &info=swimmer.info();for(int side=0;side<2;++side)require(Vector3Distance(swimmer.boneWorld(info.leg[side][0]),swimmer.boneWorld(info.leg[side][1]))<.65f,"Perna esticou.");save(swimming,"t17-natacao-rig.png");
            }}};       for (const auto &c : cases)
            try {
                c.second();
                std::cout << "[OK] " << c.first << '\n';
            } catch (const std::exception &e) {
                ++failed;
                std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
            }
        std::cout << cases.size() - failed << '/' << cases.size()
                  << " verificacoes graficas de personagens passaram.\n";
    } catch (const std::exception &e) {
        ++failed;
        std::cerr << "[FALHOU] carregar fixture: " << e.what() << '\n';
    }
    CloseWindow();
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-character-render-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    return failed ? 1 : 0;
}
