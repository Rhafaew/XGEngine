#include "engine/ProjectDocument.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneResources.hpp"
#include <algorithm>
#include <cstring>
#include <array>
#include "engine/SceneRenderer.hpp"
#include "raymath.h"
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
template <class F> bool fails(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
struct Pixels {
    int width = 512, height = 384;
    std::vector<Color> colors;
    Image image() { return {colors.data(), width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}; }
};
Pixels render(SceneRenderer &renderer, const SceneDocument &scene, Camera3D camera) {
    const auto target = LoadRenderTexture(512, 384);
    BeginDrawing();
    renderer.prepareLighting(scene,camera);
    BeginTextureMode(target);
    ClearBackground({12, 16, 20, 255});
    BeginMode3D(camera);
    renderer.draw(scene, camera.position);
    renderer.finishLighting();
    EndMode3D();
    EndTextureMode();
    EndDrawing();
    auto image = LoadImageFromTexture(target.texture);
    ImageFlipVertical(&image);
    const auto colors = LoadImageColors(image);
    Pixels pixels;
    pixels.colors.assign(colors, colors + pixels.width * pixels.height);
    UnloadImageColors(colors);
    UnloadImage(image);
    UnloadRenderTexture(target);
    return pixels;
}
// Time a warmed batch and wait for completion with a single readback at each boundary.
double batchMilliseconds(SceneRenderer &renderer, const SceneDocument &scene, Camera3D camera) {
    const auto target = LoadRenderTexture(512,384);
    renderer.prepareLighting(scene,camera);
    auto draw = [&] {
        BeginTextureMode(target);
        ClearBackground(BLACK);
        BeginMode3D(camera);
        renderer.draw(scene,camera.position);
        EndMode3D();
        EndTextureMode();
    };
    auto sync = [&] { auto image = LoadImageFromTexture(target.texture); UnloadImage(image); };
    for(int i=0;i<8;++i) draw();
    std::array<double,5> times{};
    for(auto &time : times) {
        sync();
        const double start=GetTime();
        for(int i=0;i<24;++i) draw();
        sync();
        time=(GetTime()-start)*1000/24;
    }
    renderer.finishLighting();
    UnloadRenderTexture(target);
    std::sort(times.begin(),times.end());
    return times[times.size()/2];
}
bool identical(const Pixels &a, const Pixels &b) {
    return a.colors.size()==b.colors.size() &&
           std::memcmp(a.colors.data(),b.colors.data(),a.colors.size()*sizeof(Color))==0;
}
int different(const Pixels &a, const Pixels &b) {
    int count = 0;
    for (std::size_t i = 0; i < a.colors.size(); ++i) {
        const auto x = a.colors[i], y = b.colors[i];
        if (std::abs(int(x.r) - y.r) + std::abs(int(x.g) - y.g) + std::abs(int(x.b) - y.b) > 8)
            ++count;
    }
    return count;
}
int colorCount(const Pixels &p, bool red, bool left) {
    int count = 0;
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            if ((x < p.width / 2) != left)
                continue;
            const auto c = p.colors[y * p.width + x];
            if (red ? c.r > c.b * 1.6f && c.r > c.g * 1.6f : c.b > c.r * 1.6f && c.b > c.g * 1.6f)
                ++count;
        }
    return count;
}
} // namespace
int main(int argc, char **argv) {
    const auto root = fs::temp_directory_path() / ("engine-material-render-" + newSceneId());
    fs::create_directories(root);
    const auto qa = argc > 1 ? fs::absolute(argv[1]) : fs::path{};
    if (!qa.empty())
        fs::create_directories(qa);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(512, 384, "Material rendering tests");
    if (!IsWindowReady())
        return 2;
    int failed = 0;
    {
        auto base = basicScene(root / "Assets");
        addBox(base, root / "Assets", false);
        base.objects[0].position = {-1.2f, 0, 0};
        base.objects[0].scale = {1.3f, 1.3f, 1.3f};
        base.objects[1].position = {1.2f, 0, 0};
        base.objects[1].scale = {1.3f, 1.3f, 1.3f};
        base.sun = {0, 0, 1};
        Camera3D camera{{0, 0, 7}, {0, 0, 0}, {0, 1, 0}, 45, CAMERA_PERSPECTIVE};
        SceneRenderer renderer;
        renderer.load(base);
        const auto legacy = render(renderer, base, camera);
        auto scene = base;
        scene.materials.push_back({"red", "Vermelho", {}});
        scene.materials.back().values.color = RED;
        scene.materials.push_back({"blue", "Azul", {}});
        scene.materials.back().values.color = BLUE;
        assignMaterial(scene, scene.objects[0].id, 0, "red");
        assignMaterial(scene, scene.objects[1].id, 0, "blue");
        const auto png = root / "Xadrez.png";
        auto checker = GenImageChecked(32, 32, 8, 8, RED, BLUE);
        require(ExportImage(checker, png.u8string().c_str()), "PNG nao exportado.");
        UnloadImage(checker);
        const std::vector<std::pair<std::string, std::function<void()>>> cases{
            {"cores por objeto nao vazam entre instancias do mesmo GLB",
             [&] {
                 renderer.load(scene);
                 auto image = render(renderer, scene, camera);
                 require(colorCount(image, true, true) > 1000 && colorCount(image, false, false) > 1000 &&
                             colorCount(image, false, true) == 0 && colorCount(image, true, false) == 0,
                         "Cores nao foram aplicadas por instancia.");
                 if (!qa.empty())
                     ExportImage(image.image(), (qa / "materiais-cores.png").u8string().c_str());
             }},
            {"voltar ao GLB restaura desenho original sem recarregar modelos",
             [&] {
                 auto original = scene;
                 for (auto &o : original.objects)
                     o.materials.clear();
                 require(different(render(renderer, original, camera), legacy) == 0,
                         "Material compartilhado ou shader ficaram alterados.");
             }},
            {"textura PNG e repeticao mudam pixels da superficie",
             [&] {
                 auto textured = scene;
                 auto &v = textured.materials[0].values;
                 v.color = WHITE;
                 v.texture = png;
                 renderer.load(textured);
                 const auto first = render(renderer, textured, camera);
                 require(colorCount(first, true, true) > 200 && colorCount(first, false, true) > 200,
                         "Textura nao foi amostrada.");
                 v.tiling = {3, 3};
                 const auto tiled = render(renderer, textured, camera);
                 require(different(first, tiled) > 1000, "Repeticao de textura nao teve efeito.");
                 if (!qa.empty()) {
                     auto image = tiled;
                     ExportImage(image.image(), (qa / "materiais-textura.png").u8string().c_str());
                 }
             }},
            {"rugosidade e metalicidade tem efeito real no shader",
             [&] {
                 auto surface = scene;
                 auto &v = surface.materials[0].values;
                 v.color = {80, 90, 100, 255};
                 v.metallic = .8f;
                 v.roughness = .04f;
                 renderer.load(surface);
                 const auto smooth = render(renderer, surface, camera);
                 v.roughness = 1;
                 const auto rough = render(renderer, surface, camera);
                 require(different(smooth, rough) > 500, "Rugosidade sem efeito.");
                 v.metallic = 0;
                 require(different(rough, render(renderer, surface, camera)) > 500,
                         "Metalicidade sem efeito.");
             }},
            {"slot inexistente falha e preserva recursos GPU anteriores",
             [&] {
                 renderer.load(scene);
                 const auto before = render(renderer, scene, camera);
                 auto invalid = scene;
                 invalid.objects[0].materials[0].slot = 1;
                 require(fails([&] { renderer.load(invalid); }) &&
                             different(before, render(renderer, scene, camera)) == 0,
                         "Falha deixou renderizador parcial.");
             }},
            {"modelo antigo sem UV recebe projecao simples sem alterar o GLB",
             [&] {
                 auto fallback = scene;
                 fallback.assets[0].file = fs::path(__FILE__).parent_path().parent_path() /
                                           "assets/editor-demo/resources/primitives/engine-unit-box-v1.glb";
                 fallback.materials[0].values.color = WHITE;
                 fallback.materials[0].values.texture = png;
                 renderer.load(fallback);
                 const auto image = render(renderer, fallback, camera);
                 require(colorCount(image, true, true) > 200 && colorCount(image, false, true) > 200,
                         "Projepcao de textura ausente em GLB sem UV.");
             }},
            {"T30 normal e ORM na cena reaberta e no pacote com a mesma camera", [&] {
                 const auto demo=fs::path(__FILE__).parent_path().parent_path()/"assets/material-demo";
                 // Work on a copy so authoring resources can be removed before reading the package.
                 const auto author=root/"Oficina";
                 fs::copy(demo,author,fs::copy_options::recursive);
                 const auto project=ProjectDocument::load(author/"Projeto.engine.json");
                 auto sample=SceneDocument::load(project.startScene);
                 auto &v=sample.materials.back().values;
                 const auto normal=v.normalMap, orm=v.ormMap;
                 require(!normal.empty() && !orm.empty(),"Amostra sem mapas.");
                 const Camera3D view{{4,3,6},{.6f,.6f,0},{0,1,0},43,CAMERA_PERSPECTIVE};
                 renderer.load(sample);
                 const auto mapped=render(renderer,sample,view);
                 const auto stats=renderer.resourceStats();
                 require(stats.textures==2,"Recursos de mapas duplicados ou ausentes.");
                 const auto mappedMs=batchMilliseconds(renderer,sample,view);
                 v.normalMap.clear();
                 const auto ormOnly=render(renderer,sample,view);
                 require(different(mapped,ormOnly)>100,"Normal nao alterou o relevo iluminado.");
                 v.ormMap.clear();
                 const auto plain=render(renderer,sample,view);
                 require(different(plain,ormOnly)>100,"O ORM nao foi amostrado.");
                 const auto plainMs=batchMilliseconds(renderer,sample,view);
                 if (!qa.empty()) {
                     auto before=plain, after=mapped;
                     ExportImage(before.image(),(qa/"bronze-liso.png").u8string().c_str());
                     ExportImage(after.image(),(qa/"bronze-gravado.png").u8string().c_str());
                 }
                 renderer.load(sample);
                 const auto plainStats=renderer.resourceStats();
                 std::cout<<"T30 512x384 | ms/quadro liso="<<plainMs<<" mapas="<<mappedMs
                          <<" | bytes GPU estimados adicionais="<<(stats.gpuBytes-plainStats.gpuBytes)<<"\n";
                 v.normalMap=normal;
                 v.ormMap=orm;
                 sample.save(project.startScene);
                 auto reopened=SceneDocument::load(project.startScene);
                 renderer.load(reopened);
                 require(identical(mapped,render(renderer,reopened,view)),"Reabertura mudou os pixels.");
                 const auto out=root/"Pacote";
                 exportProject(project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",out);
                 fs::rename(author,root/"Origem movida");
                 auto shipped=SceneDocument::load(out/"Data/Inicial.scene.json");
                 preflightResources(shipped);
                 SceneRenderer runtimeRenderer;
                 runtimeRenderer.load(shipped);
                 require(identical(mapped,render(runtimeRenderer,shipped,view)),"O pacote mudou os pixels.");
             }},
            {"textura ausente falha sem perder cena carregada", [&] {
                 auto textured = scene;
                 textured.materials[0].values.texture = png;
                 renderer.load(textured);
                 const auto before = render(renderer, textured, camera);
                 fs::remove(png);
                 require(fails([&] { renderer.load(textured); }) &&
                             different(before, render(renderer, textured, camera)) == 0,
                         "Falha de textura perdeu recursos existentes.");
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
                  << " verificacoes graficas de materiais passaram.\n";
    }
    CloseWindow();
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-material-render-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    return failed ? 1 : 0;
}
