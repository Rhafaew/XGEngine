#pragma once
#include "engine/EditableTerrainMesh.hpp"
#include "engine/Performance.hpp"
#include "engine/Scene.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneWaterRenderer.hpp"
#include <functional>
#include <map>
#include <memory>
namespace engine {
class SceneRenderer {
public:
  struct ResourceStats {
    std::size_t models = 0, textures = 0, meshes = 0, triangles = 0;
    std::uint64_t cpuBytes = 0, gpuBytes = 0;
  };
  struct ResourceInfo {
    std::filesystem::path file;
    ResourceStats stats;
  };
  struct LoadStats {
    double milliseconds = 0;
    std::size_t uploaded = 0, reused = 0;
  };
  struct DrawStats {
    std::size_t considered = 0, visible = 0, culled = 0, meshes = 0,
                triangles = 0;
    double cpuMs = 0;
  };
  SceneRenderer();
  ~SceneRenderer();
  void load(const SceneDocument &document);
  void draw(const SceneDocument &document, Vector3 eye, Color tint = WHITE,
            bool editorView = false) const;
  // Exact visible mesh surfaces of collidable objects, including transforms.
  RayCollision raycast(const SceneDocument &document, Ray ray,
                       bool editorView = false) const;
  void drawWater(const SceneDocument &d, Camera3D camera, float time) const {
    waterRenderer_.draw(d, camera, time);
  }
  void waterOverlay(const SceneDocument &d, Camera3D camera, int width,
                    int height) const {
    waterRenderer_.overlay(d, camera, width, height);
  }
  Shader shader() const { return shader_; }
  Scene collisions(const SceneDocument &document) const;
  BoundingBox inspect(const std::filesystem::path &file, int *slotCount = nullptr) const;
  void drawCollider(const SceneDocument &document, const SceneObject &object,
                    Matrix world, Color tint) const;
  int materialSlots(const std::string &asset) const;
  // Call before binding the main view target/BeginMode3D. Callback draws
  // dynamic casters.
  void
  prepareLighting(const SceneDocument &document, Camera3D camera,
                  bool editorView = false,
                  const std::function<void(Shader)> &dynamicCasters = {}) const;
  void finishLighting() const;
  struct LightingStats {
    int resolution = 0, shadowMeshes = 0;
    double shadowCpuMs = 0;
    std::string warning;
  };
  const LightingStats &lightingStats() const { return lightingStats_; }
  const DrawStats &drawStats() const { return drawStats_; }
  const LoadStats &loadStats() const { return loadStats_; }
  ResourceStats resourceStats() const;
  std::vector<ResourceInfo> resourceInfo() const;
  static ResourceStats liveResources();
  // Diagnostic switches are transient and never written into scene data.
  bool cullingEnabled = true;
  // Bounded inspection overlay; returns the number drawn (maximum 256).
  std::size_t drawCollisions(const SceneDocument &,
                             bool editorView = false) const;

private:
  struct Resource {
    Model model{};
    std::filesystem::path file;
    std::string hash;
    ResourceStats stats;
    std::vector<int> slots; // logical parts -> used raylib materials (excludes
                            // unused default)
    ~Resource();
  };
  std::map<std::string, std::shared_ptr<Resource>> resources_;
  struct TextureResource {
    Texture2D texture{};
    std::filesystem::path file;
    std::string hash;
    ResourceStats stats;
    ~TextureResource();
  };
  std::map<std::filesystem::path, std::shared_ptr<TextureResource>> textures_;
  EditableTerrainMesh terrainMesh_;
  SceneWaterRenderer waterRenderer_;
  mutable std::string collisionKey_;
  mutable Scene collisionCache_;
  Shader shader_{};
  Shader depthShader_{};
  mutable RenderTexture2D shadow_{};
  mutable Matrix lightVP_{};
  mutable bool shadowReady_ = false;
  mutable int failedShadowResolution_ = 0;
  mutable LightingStats lightingStats_;
  mutable DrawStats drawStats_;
  LoadStats loadStats_;
  mutable std::map<std::pair<unsigned int, std::string>, int> uniforms_;
  int uniform(Shader shader, const char *name) const;
  void drawGeometry(const SceneDocument &document, Color tint, bool editorView,
                    bool depth, const class SceneGraph &graph) const;
  void releaseShadow() const;
};
} // namespace engine
