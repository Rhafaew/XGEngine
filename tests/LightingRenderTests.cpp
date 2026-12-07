#include "engine/ProjectDocument.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneLighting.hpp"
#include "engine/SceneRenderer.hpp"
#include "raymath.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <vector>
namespace fs = std::filesystem;
using namespace engine;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Pixels {
    std::vector<Color> colors;
    Color at(Vector2 p) const {
        const int x = std::clamp(int(p.x), 0, 639), y = std::clamp(int(p.y), 0, 479);
        return colors[y * 640 + x];
    }
    Image image() { return {colors.data(), 640, 480, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}; }
};
Pixels render(SceneRenderer &r, const SceneDocument &s, Camera3D camera, bool editor = false,
              const std::function<void(Shader)> &caster = {}) {
    const auto target = LoadRenderTexture(640, 480);
    BeginDrawing();
    r.prepareLighting(s, camera, editor, caster);
    BeginTextureMode(target);
    ClearBackground(BLACK);
    BeginMode3D(camera);
    r.draw(s, camera.position, WHITE, editor);
    r.finishLighting();
    EndMode3D();
    EndTextureMode();
    EndDrawing();
    auto image = LoadImageFromTexture(target.texture);
    ImageFlipVertical(&image);
    auto data = LoadImageColors(image);
    Pixels out;
    out.colors.assign(data, data + 640 * 480);
    UnloadImageColors(data);
    UnloadImage(image);
    UnloadRenderTexture(target);
    return out;
}
int different(const Pixels &a, const Pixels &b) {
    int count = 0;
    for (std::size_t i = 0; i < a.colors.size(); ++i) {
        const auto x = a.colors[i], y = b.colors[i];
        if (std::abs(int(x.r) - y.r) + std::abs(int(x.g) - y.g) + std::abs(int(x.b) - y.b) > 10)
            ++count;
    }
    return count;
}
int energy(Color c) { return int(c.r) + c.g + c.b; }
} // namespace
int main(int argc, char **argv) {
    const auto root = fs::temp_directory_path() / ("engine-light-render-" + newSceneId());
    fs::create_directory(root);
    const auto qa = argc > 1 ? fs::absolute(fs::u8path(argv[1])) : fs::path{};
    if (!qa.empty())
        fs::create_directories(qa);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(640, 480, "Lighting GPU checks");
    if (!IsWindowReady())
        return 2;
    int failed = 0;
    {
        auto scene = basicScene(root / "Assets");
        addBox(scene, root / "Assets", false);
        scene.sun = {.5f, 1, .3f};
        scene.objects[0].position = {0, -.1f, 0};
        scene.objects[0].scale = {20, .2f, 20};
        scene.objects[1].position = {0, 1, 0};
        scene.objects[1].scale = {1, 2, 1};
        MaterialValues grey;
        grey.color = {150, 150, 150, 255};
        scene.materials.push_back({"grey", "Grey", grey});
        for (auto &o : scene.objects)
            o.materials = {{0, "grey", {}}};
        SceneRenderer renderer;
        renderer.load(scene);
        // View from the opposite side of the light, so the ground sample is not occluded by the box.
        Camera3D camera{{8, 8, -10}, {0, 0, 0}, {0, 1, 0}, 45, CAMERA_PERSPECTIVE};
        const auto sample = GetWorldToScreenEx({-1, .005f, -.6f}, camera, 640, 480);
        const auto legacy = render(renderer, scene, camera);
        const auto save = [&](Pixels p, const char *name) {
            if (!qa.empty())
                ExportImage(p.image(), (qa / name).u8string().c_str());
        };
        const std::vector<std::pair<const char *, std::function<void()>>> cases{
            {"ambiente legado e novos controles sem sombra coincidem",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowQuality = 0;
                 require(different(legacy, render(renderer, s, camera)) == 0, "Constantes legadas mudaram.");
             }},
            {"sombra do sol escurece o chao fora da geometria do obstaculo",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 24;
                 auto on = render(renderer, s, camera);
                 std::cout << "SHADOW_PIXELS changed=" << different(legacy, on)
                           << " lit=" << energy(legacy.at(sample)) << " shadow=" << energy(on.at(sample))
                           << '\n';
                 save(on, "t12-sombra.png");
                 save(legacy, "t12-sem-sombra.png");
                 require(different(legacy, on) > 500 &&
                             energy(on.at(sample)) + 45 < energy(legacy.at(sample)),
                         "Mapa nao projetou sombra sobre o chao.");
                 require(renderer.lightingStats().resolution == 2048 &&
                             renderer.lightingStats().shadowMeshes == 2,
                         "Passe de sombras incompleto.");
                 save(on, "t12-sombra.png");
             }},
            {"qualidade troca mapa e desligar recupera desenho sem estado residual",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 24;
                 for (int quality : {1, 2, 3, 0, 2, 0}) {
                     s.lighting->shadowQuality = quality;
                     auto p = render(renderer, s, camera);
                     require(renderer.lightingStats().resolution == shadowResolution(quality),
                             "Resolucao incorreta.");
                     if (!quality)
                         require(different(legacy, p) == 0, "Sombra residual apos desativar.");
                 }
             }},
            {"cor intensidade e desativacao do sol afetam pixels",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowQuality = 0;
                 s.lighting->sunColor = RED;
                 auto red = render(renderer, s, camera);
                 require(different(legacy, red) > 5000, "Cor solar sem efeito.");
                 s.lighting->sunEnabled = false;
                 auto dark = render(renderer, s, camera);
                 require(different(red, dark) > 5000, "Desativar sol sem efeito.");
                 s.lighting->ambientIntensity = 0;
                 auto black = render(renderer, s, camera);
                 require(energy(black.at(sample)) == 0, "Ambiente zero nao escureceu.");
             }},
            {"luz pontual usa cor alcance posicao mundial e visibilidade de autoria",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowQuality = 0;
                 s.lighting->sunEnabled = false;
                 s.lighting->ambientIntensity = .05f;
                 SceneObject lamp;
                 lamp.id = "lamp";
                 lamp.position = {-2, 2, 0};
                 lamp.pointLight = PointLightOptions{true, RED, 12, 8};
                 s.objects.push_back(lamp);
                 auto p = render(renderer, s, camera);
                 s.objects.back().pointLight->range = .1f;
                 auto no = render(renderer, s, camera);
                 require(different(p, no) > 5000, "Alcance sem efeito.");
                 s.objects.back().pointLight->range = 8;
                 s.objects.back().editorHidden = true;
                 require(different(no, render(renderer, s, camera, true)) == 0 &&
                             different(no, render(renderer, s, camera, false)) > 5000,
                         "Ocultacao afetou runtime ou luz nao oculta.");
                 s.objects.back().editorHidden = false;
                 s.objects.back().pointLight->enabled = false;
                 require(different(no, render(renderer, s, camera)) == 0, "Luz desativada ainda ilumina.");
                 save(p, "t12-pontual.png");
             }},
            {"hierarquia com escala nao uniforme e ocultacao concordam na sombra",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 24;
                 SceneObject parent;
                 parent.id = "parent";
                 parent.group = true;
                 parent.position = {2, 0, 0};
                 parent.scale = {2, 1, .5f};
                 s.objects.push_back(parent);
                 s.objects[1].parent = "parent";
                 auto p = render(renderer, s, camera);
                 require(renderer.lightingStats().shadowMeshes == 2, "Culling perdeu filho escalado.");
                 s.objects[1].editorHidden = true;
                 auto hidden = render(renderer, s, camera, true);
                 require(renderer.lightingStats().shadowMeshes == 1 && different(p, hidden) > 500,
                         "Ocultacao nao retirou caster.");
                 render(renderer, s, camera, false);
                 require(renderer.lightingStats().shadowMeshes == 2, "Ocultacao removeu caster no runtime.");
                 // Rotated child below a nonuniform parent requires inverse-transpose normals.
                 s.objects[1].editorHidden = false;
                 s.objects[1].position = {0, 2, 0};
                 s.objects[1].rotation = QuaternionFromAxisAngle({0, 0, 1}, PI / 4);
                 s.objects.back().scale = {2, .5f, 1};
                 s.lighting->shadowQuality = 0;
                 s.lighting->sunIntensity = 1;
                 s.lighting->ambientIntensity = 0;
                 s.materials[0].values.roughness = 1;
                 const auto world = SceneGraph(s).world(1),
                            normalMatrix = MatrixTranspose(MatrixInvert(world));
                 const auto normal = Vector3Normalize(Vector3Subtract(
                     Vector3Transform({0, 1, 0}, normalMatrix), Vector3Transform({}, normalMatrix)));
                 const float expected =
                     150 * std::max(0.f, Vector3DotProduct(normal, Vector3Normalize(s.sun)));
                 const auto point =
                     GetWorldToScreenEx(Vector3Transform({0, .5f, 0}, world), camera, 640, 480);
                 const auto pixel = render(renderer, s, camera).at(point);
                 require(std::abs(float(pixel.r) - expected) < 8,
                         "Normal incorreta sob escala nao uniforme.");
             }},
            {"recorte alfa retira caster transparente do mapa de sombras",
             [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 24;
                 auto opaque = render(renderer, s, camera);
                 auto image = GenImageColor(4, 4, Color{255, 255, 255, 0});
                 const auto png = root / "Transparent.png";
                 ExportImage(image, png.u8string().c_str());
                 UnloadImage(image);
                 MaterialValues v;
                 v.texture = png;
                 s.objects[1].materials[0].overrideValues = v;
                 renderer.load(s);
                 auto transparent = render(renderer, s, camera);
                 require(energy(transparent.at(sample)) > energy(opaque.at(sample)) + 45,
                         "PNG transparente ainda projeta sombra opaca.");
                 renderer.load(scene);
             }},
            {"caster dinamico entra no mesmo passe e sol vertical funciona",
             [&] {
                 auto s = scene;
                 s.objects.erase(s.objects.begin() + 1);
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 24;
                 const auto base = render(renderer, s, camera);
                 auto model = LoadModelFromMesh(GenMeshCube(1, 2, 1));
                 auto dynamic = render(renderer, s, camera, false, [&](Shader shader) {
                     model.materials[0].shader = shader;
                     DrawModel(model, {0, 1, 0}, 1, WHITE);
                 });
                 UnloadModel(model);
                 require(energy(dynamic.at(sample)) + 45 < energy(base.at(sample)),
                         "Caster dinamico nao projetou sombra.");
                 s.sun = {0, 1, 0};
                 render(renderer, s, camera);
                 require(renderer.lightingStats().warning.empty(), "Sol vertical falhou.");
             }},
            {"custo do passe e geometria submetida medidos por nivel de qualidade", [&] {
                 auto s = scene;
                 s.lighting.emplace();
                 s.lighting->shadowDistance = 32;
                 for (int n = 0; n < 40; ++n) {
                     auto o = s.objects[1];
                     o.id = "bench" + std::to_string(n);
                     o.position = {float(n % 8 - 4) * 2, 1, float(n / 8 - 2) * 2};
                     s.objects.push_back(o);
                 }
                 for (int quality : {1, 2, 3}) {
                     s.lighting->shadowQuality = quality;
                     double total = 0;
                     for (int n = 0; n < 4; ++n) {
                         render(renderer, s, camera);
                         total += renderer.lightingStats().shadowCpuMs;
                     }
                     std::cout << "SHADOW_CPU quality=" << quality
                               << " meshes=" << renderer.lightingStats().shadowMeshes << " map_mib="
                               << shadowResolution(quality) * shadowResolution(quality) * 4 / 1048576
                               << " mean_submit_ms=" << total / 4 << '\n';
                 }
             }}};
        for (const auto &c : cases)
            try {
                c.second();
                std::cout << "[OK] " << c.first << '\n';
            } catch (const std::exception &e) {
                ++failed;
                std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
            }
        std::cout << cases.size() - failed << '/' << cases.size()
                  << " verificacoes graficas de iluminacao passaram.\n";
    }
    CloseWindow();
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-light-render-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    return failed ? 1 : 0;
}
