#pragma once
#include "engine/SceneRenderer.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <stdexcept>
namespace editor {
struct ComparisonPass {
  Texture2D preview{};
  engine::FrameSummary frames;
  engine::SceneRenderer::ResourceStats memory;
  size_t changedPixels = 0;
  ~ComparisonPass() { if (preview.id) UnloadTexture(preview); }
  ComparisonPass() = default;
  ComparisonPass(const ComparisonPass &) = delete;
};
struct MaterialComparison {
  static constexpr int width = 640, height = 360;
  std::array<ComparisonPass, 3> passes;
  std::string scene, map;

};
inline std::unique_ptr<MaterialComparison> compareMaterials(const engine::SceneDocument &original,
                                                            Camera3D base, bool orm) {
  auto variant = original;
  bool found = false;
  auto disable = [&](engine::MaterialValues &v) {
    auto &path = orm ? v.ormMap : v.normalMap;
    if (!path.empty()) { path.clear(); found = true; }
  };
  for (auto &m : variant.materials) disable(m.values);
  for (auto &o : variant.objects)
    for (auto &binding : o.materials)
      if (binding.overrideValues) disable(*binding.overrideValues);
  if (!found) throw std::runtime_error("A cena nao possui o mapa escolhido.");
  const auto finish = reinterpret_cast<void (*)()>(rlGetProcAddress("glFinish"));
  if (!finish) throw std::runtime_error("Sincronizacao OpenGL indisponivel.");
  auto result = std::make_unique<MaterialComparison>();
  result->scene = original.name;
  result->map = orm ? "ORM" : "normal";
  struct Target {
    RenderTexture2D value = LoadRenderTexture(MaterialComparison::width, MaterialComparison::height);
    ~Target() { if (value.id) UnloadRenderTexture(value); }
  } target;
  if (!IsRenderTextureValid(target.value)) throw std::runtime_error("Falha no alvo de captura.");
  std::vector<unsigned char> reference;
  for (int index = 0; index < 3; ++index) {
    auto &pass = result->passes[index];
    const auto &scene = index == 1 ? variant : original;
    engine::SceneRenderer renderer;
    renderer.load(scene);
    engine::FrameHistory history;
    for (int frame = -6; frame < 24; ++frame) {
      auto camera = base;
      // Approach the target over the same path, ending at the editor camera.
      float offset = (23 - std::max(0, frame)) / 23.f * .10f;
      camera.position = Vector3Add(base.position, Vector3Scale(Vector3Subtract(base.position, base.target), offset));
      const double start = GetTime();
      renderer.prepareLighting(scene, camera, true);
      BeginTextureMode(target.value);
      ClearBackground(scene.background);
      BeginMode3D(camera);
      renderer.draw(scene, camera.position, WHITE, true);
      renderer.finishLighting();
      renderer.drawWater(scene, camera, 0);
      EndMode3D();
      EndTextureMode();
      const double submitted = GetTime();
      finish();
      const double end = GetTime();
      if (frame >= 0) history.record({(end-start)*1000,0,(submitted-start)*1000,(end-submitted)*1000});
    }
    pass.frames = history.summary();
    pass.memory = renderer.resourceStats();
    struct Snapshot {
      Image image;
      ~Snapshot() { if (image.data) UnloadImage(image); }
    } snapshot{LoadImageFromTexture(target.value.texture)};
    if (!snapshot.image.data) throw std::runtime_error("Falha ao ler captura.");
    ImageFlipVertical(&snapshot.image);
    ImageFormat(&snapshot.image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    auto *data = static_cast<unsigned char *>(snapshot.image.data);
    if (index == 0) reference.assign(data, data + snapshot.image.width * snapshot.image.height * 4);
    else for (size_t i = 0; i < reference.size(); i += 4)
      if (reference[i] != data[i] || reference[i+1] != data[i+1] || reference[i+2] != data[i+2])
        ++pass.changedPixels;
    pass.preview = LoadTextureFromImage(snapshot.image);
    if (!IsTextureValid(pass.preview)) throw std::runtime_error("Falha na previa de comparacao.");
  }
  return result;
}
}
