#include "editor/MaterialComparison.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneRenderer.hpp"
#include <algorithm>
#include <iostream>
#include <vector>
using namespace engine;
namespace fs = std::filesystem;
int main(int argc, char **argv) {
  const auto root =
      fs::temp_directory_path() / ("engine-performance-" + newSceneId());
  fs::create_directories(root);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(1280, 720, "T25 reference");
  if (!IsWindowReady())
    return 2;
  SetTargetFPS(0);
  int result = 0;
  try {
    if (argc == 2 && std::string(argv[1]) == "--compare-materials") {
      const auto path = fs::path(__FILE__).parent_path().parent_path() / "assets/material-demo/Scenes/Inicial.scene.json";
      const auto workshop = SceneDocument::load(path);
      Camera3D camera{{4,3,7},{0,1,0},{0,1,0},45,CAMERA_PERSPECTIVE};
      for (bool orm : {false,true}) {
        auto result = editor::compareMaterials(workshop, camera, orm);
        const auto &passes = result->passes;
        if (!passes[1].changedPixels || passes[2].changedPixels ||
            passes[0].memory.gpuBytes <= passes[1].memory.gpuBytes ||
            passes[0].memory.gpuBytes != passes[2].memory.gpuBytes)
          throw std::runtime_error("Imagens ou recursos inesperados na comparacao " + result->map);
        for (const auto &pass : passes) {
          if (pass.frames.count != 24 || pass.frames.p95Ms <= 0)
            throw std::runtime_error("Amostragem incompleta.");
          std::cout << result->map << " pixels=" << pass.changedPixels << " media_ms="
                    << pass.frames.averageMs << " p95_ms=" << pass.frames.p95Ms
                    << " gpu_bytes_est=" << pass.memory.gpuBytes << '\n';
        }
      }
    } else {
    auto scene = basicScene(root / "Assets");
    const auto box = scene.objects.front();
    scene.objects.clear();
    for (int i = 0; i < 2000; ++i) {
      auto o = box;
      o.id = "bench-" + std::to_string(i);
      o.name = o.id;
      o.position = {float(i % 50 - 25) * 3, 0, float(i / 50 - 20) * 3};
      o.scale = {1, 1, 1};
      scene.objects.push_back(std::move(o));
    }
    if (argc == 3 && std::string(argv[1]) == "--create-project") {
      const auto destination = fs::absolute(fs::u8path(argv[2]));
      if (fs::exists(destination))
        throw std::runtime_error("Pasta de referencia ja existe.");
      auto project =
          createProject(destination, "Referencia de desempenho — 2000 modelos");
      auto reference = basicScene(destination / "Assets/Primitives");
      reference.name = "Referencia T25";
      reference.spawn = {0, 1, 8};
      reference.objects.front().position = {0, -1, 0};
      reference.objects.front().scale = {160, 1, 130};
      for (int i = 0; i < 2000; ++i) {
        auto o = reference.objects.front();
        o.id = "reference-" + std::to_string(i);
        o.name = "Instancia " + std::to_string(i);
        o.position = {float(i % 50 - 25) * 3, 0, float(i / 50 - 20) * 3};
        o.scale = {1, 1, 1};
        o.collision = false;
        reference.objects.push_back(std::move(o));
      }
      reference.save(project.startScene);
      project.version = FIRST_ENGINE_VERSION;
      project.save();
      std::cout << "REFERENCE_PROJECT: " << project.file.u8string() << '\n';
    }
    SceneRenderer renderer;
    renderer.load(scene);
    Camera3D camera{{0, 3, 8}, {0, 1, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
    std::vector<double> samples;
    for (int frame = 0; frame < 110; ++frame) {
      BeginDrawing();
      ClearBackground(BLACK);
      const auto start = GetTime();
      renderer.prepareLighting(scene, camera);
      BeginMode3D(camera);
      renderer.draw(scene, camera.position);
      renderer.finishLighting();
      EndMode3D();
      const auto ms = (GetTime() - start) * 1000;
      EndDrawing();
      if (frame >= 20)
        samples.push_back(ms);
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "T25_REFERENCE objects=2000 meshes_per_object=1 size=1280x720 "
                 "samples="
              << samples.size()
              << " cpu_submit_median_ms=" << samples[samples.size() / 2]
              << " cpu_submit_p95_ms="
              << samples[std::size_t(samples.size() * .95)] << '\n';
    std::cout << "T25_RENDER visible=" << renderer.drawStats().visible
              << " culled=" << renderer.drawStats().culled
              << " meshes=" << renderer.drawStats().meshes << '\n';
    }
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    result = 1;
  }
  CloseWindow();
  fs::remove_all(root);
  return result;
}
