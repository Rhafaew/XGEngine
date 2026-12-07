#include "engine/EditableTerrainMesh.hpp"
#include "raymath.h"
#include <cmath>
namespace engine {
EditableTerrainMesh::~EditableTerrainMesh() {
  clear();
}
void EditableTerrainMesh::clear() {
  if (model_.meshCount)
    UnloadModel(model_);
  model_={};signature_=0;
}
void EditableTerrainMesh::draw(const SceneTerrain &t, Shader shader,
                               Color tint) const {
  const auto signature = t.signature();
  if (!model_.meshCount || signature != signature_) {
    t.validate();
    Mesh mesh{};
    mesh.vertexCount = int(t.heights.size());
    mesh.triangleCount = t.cells * t.cells * 2;
    mesh.vertices =
        static_cast<float *>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    mesh.normals =
        static_cast<float *>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    mesh.texcoords =
        static_cast<float *>(MemAlloc(mesh.vertexCount * 2 * sizeof(float)));
    mesh.colors = static_cast<unsigned char *>(MemAlloc(mesh.vertexCount * 4));
    mesh.indices = static_cast<unsigned short *>(
        MemAlloc(mesh.triangleCount * 3 * sizeof(unsigned short)));
    for (int z = 0; z <= t.cells; ++z)
      for (int x = 0; x <= t.cells; ++x) {
        const int i = z * (t.cells + 1) + x;
        const auto p = t.vertex(x, z), n = t.normal(x, z), c = t.colors[i];
        mesh.vertices[i * 3] = p.x;
        mesh.vertices[i * 3 + 1] = p.y;
        mesh.vertices[i * 3 + 2] = p.z;
        mesh.normals[i * 3] = n.x;
        mesh.normals[i * 3 + 1] = n.y;
        mesh.normals[i * 3 + 2] = n.z;
        mesh.texcoords[i * 2] = p.x;
        mesh.texcoords[i * 2 + 1] = p.z;
        mesh.colors[i * 4] = static_cast<unsigned char>(std::round(c.x * 255));
        mesh.colors[i * 4 + 1] =
            static_cast<unsigned char>(std::round(c.y * 255));
        mesh.colors[i * 4 + 2] =
            static_cast<unsigned char>(std::round(c.z * 255));
        mesh.colors[i * 4 + 3] = 255;
      }
    int index = 0;
    for (int z = 0; z < t.cells; ++z)
      for (int x = 0; x < t.cells; ++x) {
        const int a = z * (t.cells + 1) + x, b = a + 1, c = a + t.cells + 1,
                  d = c + 1;
        for (const auto v : {a, c, b, b, c, d})
          mesh.indices[index++] = static_cast<unsigned short>(v);
      }
    UploadMesh(&mesh, false);
    auto next = LoadModelFromMesh(mesh);
    if (model_.meshCount)
      UnloadModel(model_);
    model_ = next;
    signature_ = signature;
  }
  auto material = model_.materials[0];
  material.shader = shader;
  MaterialMap maps[12];
  for (int i = 0; i < 12; ++i)
    maps[i] = material.maps[i];
  material.maps = maps;
  maps[MATERIAL_MAP_ALBEDO].color = tint;
  DrawMesh(model_.meshes[0], material, MatrixIdentity());
}
} // namespace engine
