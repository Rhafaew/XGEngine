#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneRenderer.hpp"
#include "raymath.h"
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
bool same(SceneRenderer::ResourceStats a, SceneRenderer::ResourceStats b) {
  return a.models == b.models && a.textures == b.textures &&
         a.meshes == b.meshes && a.triangles == b.triangles &&
         a.cpuBytes == b.cpuBytes && a.gpuBytes == b.gpuBytes;
}
void png(const fs::path &file, Color color) {
  auto image = GenImageColor(8, 8, color);
  const auto ok = ExportImage(image, file.u8string().c_str());
  UnloadImage(image);
  require(ok, "PNG de teste falhou.");
}
std::vector<Color> pixels(SceneRenderer &r, const SceneDocument &s, Camera3D c,
                          bool editor = false) {
  const auto target = LoadRenderTexture(640, 480);
  BeginDrawing();
  r.prepareLighting(s, c, editor);
  BeginTextureMode(target);
  ClearBackground(BLACK);
  BeginMode3D(c);
  r.draw(s, c.position, WHITE, editor);
  r.finishLighting();
  EndMode3D();
  EndTextureMode();
  EndDrawing();
  auto image = LoadImageFromTexture(target.texture);
  auto colors = LoadImageColors(image);
  std::vector<Color> out(colors, colors + 640 * 480);
  UnloadImageColors(colors);
  UnloadImage(image);
  UnloadRenderTexture(target);
  return out;
}
bool equalPixels(const std::vector<Color> &a, const std::vector<Color> &b) {
  return a.size() == b.size() &&
         !std::memcmp(a.data(), b.data(), a.size() * sizeof(Color));
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / ("engine-perf-gpu-" + newSceneId());
  fs::create_directories(root);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(640, 480, "T25 resources and culling");
  if (!IsWindowReady())
    return 2;
  int failed = 0;
  const auto initial = SceneRenderer::liveResources();
  {
    auto scene = basicScene(root / "Assets");
    addBox(scene, root / "Assets", false);
    scene.objects.back().position = {0, 1, 0};
    scene.objects.back().scale = {1, 2, 1};
    Camera3D camera{{8, 8, 10}, {0, 0, 0}, {0, 1, 0}, 50, CAMERA_PERSPECTIVE};
    SceneRenderer r;
    r.load(scene);
    const std::vector<std::pair<const char *, std::function<void()>>> cases{
        {"buffers e malhas estaticas sao medidos sem contar instancias",
         [&] {
           const auto a = r.resourceStats();
           require(a.models == 1 && a.meshes == 1 && a.triangles == 12 &&
                       a.cpuBytes > 0 && a.gpuBytes >= a.cpuBytes,
                   "Recursos contados por instancia.");
         }},
        {"transformar e editar material reutiliza modelos sem novo upload",
         [&] {
           auto next = scene;
           next.objects.back().position.x = 1;
           r.load(next);
           require(r.loadStats().uploaded == 0 &&
                       r.loadStats().reused == next.assets.size(),
                   "Recarregou GLB identico.");
           r.load(scene);
         }},
        {"duas identidades para mesmo arquivo compartilham recurso",
         [&] {
           auto next = scene;
           auto asset = next.assets.front();
           asset.id = "second-asset";
           next.assets.push_back(asset);
           next.objects.back().asset = asset.id;
           r.load(next);
           require(r.resourceStats().models == 1, "GLB duplicado na GPU.");
           r.load(scene);
         }},
        {"pixels coincidem com e sem descarte na perspectiva",
         [&] {
           r.cullingEnabled = false;
           const auto a = pixels(r, scene, camera);
           r.cullingEnabled = true;
           require(equalPixels(a, pixels(r, scene, camera)),
                   "Culling mudou imagem visivel.");
         }},
        {"objetos atras da camera sao descartados e ortografia conserva pixels",
         [&] {
           auto next = scene;
           auto object = next.objects.back();
           object.id = "behind";
           object.position = {80, 80, 80};
           next.objects.push_back(object);
           r.load(next);
           r.cullingEnabled = false;
           const auto a = pixels(r, next, camera);
           r.cullingEnabled = true;
           require(equalPixels(a, pixels(r, next, camera)) &&
                       r.drawStats().culled > 0,
                   "Geometria exterior desenhada ou imagem alterada.");
           auto ortho = camera;
           ortho.projection = CAMERA_ORTHOGRAPHIC;
           ortho.fovy = 18;
           r.cullingEnabled = false;
           const auto b = pixels(r, next, ortho);
           r.cullingEnabled = true;
           require(equalPixels(b, pixels(r, next, ortho)),
                   "Culling ortografico alterou imagem.");
           r.load(scene);
         }},
        {"sombras preservam pixels de oclusores fora da camera",
         [&] {
           auto next = scene;
           next.lighting.emplace();
           next.lighting->shadowDistance = 30;
           r.load(next);
           r.cullingEnabled = false;
           const auto a = pixels(r, next, camera);
           r.cullingEnabled = true;
           require(equalPixels(a, pixels(r, next, camera)),
                   "Culling alterou sombra.");
           r.load(scene);
         }},
        {"textura reutilizada e invalidada por conteudo mesmo mantendo data",
         [&] {
           auto next = scene;
           const auto file = root / "color.png";
           png(file, RED);
           next.materials.push_back({"test", "Test", {WHITE, file}});
           next.objects.back().materials = {{0, "test", {}}};
           r.load(next);
           require(r.resourceStats().textures == 1, "PNG nao contado.");
           r.load(next);
           require(r.loadStats().uploaded == 0, "PNG identico reenviado.");
           const auto date = fs::last_write_time(file);
           png(file, BLUE);
           fs::last_write_time(file, date);
           r.load(next);
           require(r.loadStats().uploaded == 1 &&
                       r.resourceStats().textures == 1,
                   "Hash nao invalidou PNG ou manteve copia velha.");
           r.load(scene);
           require(r.resourceStats().textures == 0,
                   "PNG sem referencias retido.");
         }},
        {"GLB reimportado invalida cache mesmo com tamanho e data iguais",
         [&] {
           const auto file = scene.assets.front().file;
           std::ifstream input(file, std::ios::binary);
           std::string original((std::istreambuf_iterator<char>(input)), {});
           input.close();
           auto changed = original;
           const auto pos = changed.find("0.52");
           require(pos != std::string::npos, "Fixture GLB sem cor esperada.");
           changed[pos + 2] = '7';
           const auto date = fs::last_write_time(file);
           {
             std::ofstream out(file, std::ios::binary);
             out.write(changed.data(), changed.size());
           }
           fs::last_write_time(file, date);
           r.load(scene);
           require(r.loadStats().uploaded == 1,
                   "GLB modificado reutilizou modelo velho.");
           {
             std::ofstream out(file, std::ios::binary);
             out.write(original.data(), original.size());
           }
           fs::last_write_time(file, date);
           r.load(scene);
         }},
        {"falha apos preparar candidato preserva carga e contadores anteriores",
         [&] {
           const auto before = SceneRenderer::liveResources(),
                      local = r.resourceStats();
           auto next = scene;
           auto asset = next.assets.front();
           asset.id = "invalid-bounds";
           asset.file = root / "copy.glb";
           fs::copy_file(scene.assets.front().file, asset.file);
           asset.bounds.max.x += 2;
           next.assets.push_back(asset);
           bool error = false;
           try {
             r.load(next);
           } catch (const std::exception &) {
             error = true;
           }
           require(
               error && same(before, SceneRenderer::liveResources()) &&
                   same(local, r.resourceStats()),
               "Carga parcial descartou recursos antigos ou vazou candidato.");
         }},
        {"colisoes ocultas e desligadas respeitam autoria e overlay limitado",
         [&] {
           auto next = scene;
           next.objects.front().collision = false;
           next.objects.back().editorHidden = true;
           r.load(next);
           BeginDrawing();
           BeginMode3D(camera);
           const auto edit = r.drawCollisions(next, true),
                      game = r.drawCollisions(next, false);
           EndMode3D();
           EndDrawing();
           require(edit == 0 && game == 1,
                   "Overlay nao respeitou colisor/visibilidade.");
           r.load(scene);
         }},
        {"trocas repetidas liberam recursos ao esvaziar renderer", [&] {
           SceneDocument empty;
           empty.name = "Empty";
           for (int i = 0; i < 8; ++i) {
             r.load(empty);
             require(r.resourceStats().models == 0 &&
                         same(initial, SceneRenderer::liveResources()),
                     "Recurso retido em troca.");
             r.load(scene);
           }
           require(r.resourceStats().models == 1, "Reabertura falhou.");
         }}};
    for (const auto &c : cases)
      try {
        c.second();
        std::cout << "[OK] " << c.first << '\n';
      } catch (const std::exception &e) {
        ++failed;
        std::cerr << "[FAIL] " << c.first << ": " << e.what() << '\n';
      }
  }
  if (!same(initial, SceneRenderer::liveResources())) {
    ++failed;
    std::cerr << "[FAIL] Destruicao reteve recursos.\n";
  } else
    std::cout << "[OK] destruicao retorna aos contadores iniciais\n";
  CloseWindow();
  fs::remove_all(root);
  std::cout << 12 - failed
            << "/12 verificacoes graficas de desempenho passaram.\n";
  return failed ? 1 : 0;
}
