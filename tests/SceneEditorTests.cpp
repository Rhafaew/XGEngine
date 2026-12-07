#include "engine/SceneDocument.hpp"
#include "engine/CharacterController.hpp"
#include "game/MovementTuning.hpp"
#include "game/MixamoAnimator.hpp"
#include "raymath.h"
#include <fstream>
#include <algorithm>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <set>
namespace {
void require(bool ok, const char *error) {
    if (!ok)
        throw std::runtime_error(error);
}
bool near(float a, float b, float e = .001f) { return std::abs(a - b) < e; }
void rejects(const std::function<void()> &f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception &) {
        rejected = true;
    }
    require(rejected, "Dados invalidos foram aceitos.");
}
std::string bytes(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    const auto fixture = engine::SceneDocument::load(std::filesystem::u8path(argv[1]));
    const auto folder = std::filesystem::temp_directory_path() /
                        std::filesystem::u8path("first-engine-cena-ç-" + engine::newSceneId());
    std::filesystem::create_directories(folder);
    std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"cena Blender, modelos e unidades",
         [&] {
             require(fixture.objects.size() == 6 && fixture.assets.size() == 6, "Demo incompleta.");
             const auto collisions = engine::sceneCollisions(fixture);
             require(collisions.solids.size() == 4, "Colisores nao correspondem ao Blender.");
             for (const auto &o : fixture.objects)
                 if (o.name == "Plataforma 1,25 m")
                     require(near(engine::objectBounds(o, fixture.asset(o.asset)->bounds).max.y, 1.25f),
                             "Conversao de eixos ou escala incorreta.");
         }},
        {"salvar, reabrir e caminhos relativos com Unicode",
         [&] {
             auto d = fixture;
             d.source = std::filesystem::absolute(argv[1]);
             d.name = "Cena de teste ç";
             d.objects[0].position.x += .5f;
             d.objects[0].transformOverride = true;
             const auto path = folder / "editada.scene.json";
             d.save(path);
             const auto opened = engine::SceneDocument::load(path);
             require(opened.name == d.name && opened.objects[0].id == d.objects[0].id &&
                         near(opened.objects[0].position.x, d.objects[0].position.x),
                     "Estado salvo difere.");
             require(opened.assets[0].file == d.assets[0].file && opened.source == d.source &&
                         opened.objects[0].transformOverride,
                     "Referencias ou ajustes locais perdidos.");
         }},
        {"ID, referencia, escala, quaternion e limites invalidos",
         [&] {
             auto d = fixture;
             d.objects[1].id = d.objects[0].id;
             rejects([&] { d.validate(); });
             d = fixture;
             d.objects[0].asset = "ausente";
             rejects([&] { d.validate(); });
             d = fixture;
             d.objects[0].scale.x = -1;
             rejects([&] { d.validate(); });
             d = fixture;
             d.objects[0].rotation.w = 2;
             rejects([&] { d.validate(); });
             d = fixture;
             d.assets[0].bounds.min.x = std::numeric_limits<float>::infinity();
             rejects([&] { d.validate(); });
         }},
        {"gravar dados invalidos preserva arquivo anterior",
         [&] {
             const auto p = folder / "protegida.json";
             fixture.save(p);
             const auto original = bytes(p);
             auto d = fixture;
             d.objects[0].position.y = std::numeric_limits<float>::quiet_NaN();
             rejects([&] { d.save(p); });
             require(bytes(p) == original, "Cena anterior foi alterada.");
         }},
        {"arquivo corrompido e versao desconhecida",
         [&] {
             const auto p = folder / "invalida.json";
             {
                 std::ofstream f(p);
                 f << "{quebrado";
             }
             rejects([&] { engine::SceneDocument::load(p); });
             {
                 std::ofstream f(p);
                 f << "{\"version\":999}";
             }
             rejects([&] { engine::SceneDocument::load(p); });
         }},
        {"reimportar preserva ajustes e atualiza campos da fonte",
         [&] {
             auto local = fixture, incoming = fixture;
             local.objects[0].position.x = 7;
             local.objects[0].transformOverride = true;
             local.objects[1].name = "Nome local";
             local.objects[1].nameOverride = true;
             local.objects[1].collision = false;
             local.objects[1].collisionOverride = true;
             local.objects[2].asset = local.assets[3].id;
             local.objects[2].assetOverride = true;
             incoming.objects[0].position.x = 100;
             incoming.objects[1].position.z = 9;
             incoming.objects[1].name = "Nome Blender";
             incoming.objects[2].position.x = 8;
             const auto merged = local.reimport(incoming);
             require(near(merged.objects[0].position.x, 7) && merged.objects[1].name == "Nome local" &&
                         !merged.objects[1].collision,
                     "Ajustes locais perdidos.");
             require(near(merged.objects[1].position.z, 9) && merged.objects[2].asset == local.assets[3].id &&
                         near(merged.objects[2].position.x, 8),
                     "Fonte ou modelo substituido nao atualizou corretamente.");
         }},
        {"exclusoes persistem e duplicatas locais sobrevivem",
         [&] {
             auto local = fixture, incoming = fixture;
             const auto removed = local.objects[0].id;
             local.objects.erase(local.objects.begin());
             local.deleted.push_back(removed);
             auto copy = local.objects[0];
             copy.id = engine::newSceneId();
             copy.local = true;
             local.objects.push_back(copy);
             incoming.objects.erase(incoming.objects.begin() + 2);
             const auto merged = local.reimport(incoming);
             require(std::none_of(merged.objects.begin(), merged.objects.end(),
                                  [&](auto &o) { return o.id == removed; }),
                     "Objeto excluido foi recriado.");
             require(std::any_of(merged.objects.begin(), merged.objects.end(),
                                 [&](auto &o) { return o.id == copy.id; }),
                     "Duplicata local perdida.");
             require(merged.objects.size() == 5, "Objeto removido na fonte permaneceu.");
         }},
        {"transformacao de colisao com rotacao e escala",
         [&] {
             engine::SceneObject o;
             o.position = {10, 2, -4};
             o.scale = {2, 1, 3};
             o.rotation = QuaternionFromAxisAngle({0, 1, 0}, PI / 2);
             const auto b = engine::objectBounds(o, {{-1, -1, -1}, {1, 1, 1}});
             require(near(b.min.x, 7) && near(b.max.x, 13) && near(b.min.y, 1) && near(b.max.y, 3) &&
                         near(b.min.z, -6) && near(b.max.z, -2),
                     "Colisor nao acompanha transformacao.");
         }},
        {"velocidades naturais e ritmo dos clipes",
         [&] {
             const auto c = game::explorationMovement();
             const auto &walk = game::mixamoClip(game::MixamoMotion::Walk);
             const auto &run = game::mixamoClip(game::MixamoMotion::Run);
             require(c.walkSpeed * walk.duration() / walk.cycleDistance < 1.2f &&
                         c.sprintSpeed * run.duration() / run.cycleDistance < 1.25f,
                     "Animacoes continuam aceleradas artificialmente.");
             engine::CharacterController p(c);
             const auto scene = engine::sceneCollisions(fixture);
             p.reset(fixture.spawn);
             p.update({}, .01f, scene.solids);
             for (int i = 0; i < 120; ++i)
                 p.update({{1, 0, 0}}, 1.f / 60, scene.solids);
             require(near(p.position().x, 3.6f, .01f) && p.grounded(), "Caminhada natural nao usa 1,8 m/s.");
         }},
        {"pulo em 1,25 m com nova velocidade",
         [&] {
             for (int fps : {30, 60, 144}) {
                 const auto c = game::explorationMovement();
                 engine::CharacterController p(c);
                 std::vector<engine::Solid> solids{{{{-20, -1, -20}, {20, 0, 20}}, GRAY},
                                                   {{{-.8f, 0, -2}, {.8f, 1.25f, -.5f}}, GRAY}};
                 p.reset({0, 0, 0});
                 p.update({}, .01f, solids);
                 bool reached = false;
                 for (int i = 0; i < fps * 2; ++i) {
                     engine::MovementInput input{{0, 0, -1}, true, i == 0};
                     if (p.position().z < -.9f)
                         input.direction = {};
                     p.update(input, 1.f / fps, solids);
                     reached |= p.grounded() && near(p.position().y, 1.25f);
                 }
                 require(reached, "Novo ritmo impediu subir na plataforma de 1,25 m.");
             }
         }},
        {"identificadores novos nao colidem", [&] {
             std::set<std::string> ids;
             for (int i = 0; i < 1000; ++i)
                 require(ids.insert(engine::newSceneId()).second, "Identificador repetido.");
         }}};
    int failures = 0;
    for (const auto &c : cases) {
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    }
    // Remove only files created in this unique test directory, never recursively.
    for (const auto &f : std::filesystem::directory_iterator(folder))
        std::filesystem::remove(f.path());
    std::filesystem::remove(folder);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de editor passaram.\n";
    return failures ? 1 : 0;
}
