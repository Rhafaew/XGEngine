#include "engine/TerrainMesh.hpp"

namespace engine {
TerrainMesh::~TerrainMesh() {
    if (model_.meshCount > 0) UnloadModel(model_);
}
void TerrainMesh::rebuild(const HeightField& terrain) const {
    if (model_.meshCount > 0) UnloadModel(model_);
    Mesh mesh{};
    mesh.vertexCount = terrain.columns() * terrain.rows() * 6;
    mesh.triangleCount = mesh.vertexCount / 3;
    mesh.vertices = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    mesh.normals = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
    mesh.texcoords = static_cast<float*>(MemAlloc(mesh.vertexCount * 2 * sizeof(float)));
    int index = 0;
    const auto emit = [&](Vector3 p) {
        const Vector3 n = terrain.normalAt(p.x, p.z);
        mesh.vertices[index * 3] = p.x; mesh.vertices[index * 3 + 1] = p.y; mesh.vertices[index * 3 + 2] = p.z;
        mesh.normals[index * 3] = n.x; mesh.normals[index * 3 + 1] = n.y; mesh.normals[index * 3 + 2] = n.z;
        mesh.texcoords[index * 2] = p.x * 0.25f; mesh.texcoords[index * 2 + 1] = p.z * 0.25f;
        ++index;
    };
    for (int z = 0; z < terrain.rows(); ++z) for (int x = 0; x < terrain.columns(); ++x) {
        const auto a = terrain.vertex(x, z), b = terrain.vertex(x + 1, z);
        const auto c = terrain.vertex(x, z + 1), d = terrain.vertex(x + 1, z + 1);
        emit(a); emit(c); emit(b); emit(b); emit(c); emit(d);
    }
    UploadMesh(&mesh, false);
    model_ = LoadModelFromMesh(mesh);
    revision_ = terrain.revision();
    source_ = &terrain;
}
void TerrainMesh::draw(const HeightField& terrain, Shader shader) const {
    if (source_ != &terrain || revision_ != terrain.revision()) rebuild(terrain);
    model_.materials[0].shader = shader;
    DrawModel(model_, {}, 1.0f, WHITE);
}
} // namespace engine
