#include "game/ExplorerModel.hpp"
#include "game/ExplorerAssets.hpp"
#include "game/NeutralIdle.hpp"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace game {
namespace {
class Reader {
public:
    const unsigned char* cursor = assets::explorerMesh;
    const unsigned char* end = assets::explorerMesh + assets::explorerMeshSize;
    void bytes(void* target, std::size_t size) {
        if (size > static_cast<std::size_t>(end - cursor)) throw std::runtime_error("Malha do explorador incompleta.");
        std::memcpy(target, cursor, size); cursor += size;
    }
    std::uint32_t number() { std::uint32_t n; bytes(&n, sizeof(n)); return n; }
};
} // namespace

ExplorerModel::~ExplorerModel() {
    if (model_.meshCount) UnloadModel(model_);
    if (normal_.id) UnloadTexture(normal_);
}

void ExplorerModel::load() const {
    if (model_.meshCount) return;
    Reader input;
    char magic[8]; input.bytes(magic, 8);
    if (std::memcmp(magic, "VALEXP01", 8) || input.number() != rest_.size())
        throw std::runtime_error("Formato da malha do explorador invalido.");
    const auto count = input.number();
    if (count == 0 || count > 16) throw std::runtime_error("Partes da malha invalidas.");
    input.bytes(rest_.data(), sizeof(rest_));
    model_.transform = MatrixIdentity();
    model_.meshCount = static_cast<int>(count);
    model_.meshes = static_cast<Mesh*>(MemAlloc(count * sizeof(Mesh)));
    std::memset(model_.meshes, 0, count * sizeof(Mesh));
    model_.meshMaterial = static_cast<int*>(MemAlloc(count * sizeof(int)));
    parts_.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto& part = parts_[i];
        part.material = static_cast<int>(input.number());
        const auto vertices = input.number(), indices = input.number();
        if (part.material < 0 || part.material > 1 || vertices == 0 || vertices > 65535 || indices % 3 || indices > 200000)
            throw std::runtime_error("Dimensoes da malha do explorador invalidas.");
        auto& mesh = model_.meshes[i];
        mesh.vertexCount = static_cast<int>(vertices); mesh.triangleCount = static_cast<int>(indices / 3);
        part.restPosition.resize(vertices); part.restNormal.resize(vertices); part.influences.resize(vertices);
        input.bytes(part.restPosition.data(), vertices * sizeof(Vector3));
        input.bytes(part.restNormal.data(), vertices * sizeof(Vector3));
        mesh.vertices = static_cast<float*>(MemAlloc(vertices * sizeof(Vector3)));
        mesh.normals = static_cast<float*>(MemAlloc(vertices * sizeof(Vector3)));
        std::memcpy(mesh.vertices, part.restPosition.data(), vertices * sizeof(Vector3));
        std::memcpy(mesh.normals, part.restNormal.data(), vertices * sizeof(Vector3));
        mesh.texcoords = static_cast<float*>(MemAlloc(vertices * sizeof(Vector2)));
        input.bytes(mesh.texcoords, vertices * sizeof(Vector2));
        for (auto& influence : part.influences) input.bytes(influence.joints.data(), 4);
        for (auto& influence : part.influences) input.bytes(influence.weights.data(), 4 * sizeof(float));
        mesh.indices = static_cast<unsigned short*>(MemAlloc(indices * sizeof(unsigned short)));
        input.bytes(mesh.indices, indices * sizeof(unsigned short));
        UploadMesh(&mesh, true);
        model_.meshMaterial[i] = part.material;
    }
    Image flat = GenImageColor(1,1,{128,128,255,255});
    normal_ = LoadTextureFromImage(flat);UnloadImage(flat);
    if (!normal_.id) throw std::runtime_error("Nao foi possivel preparar o material do manequim.");
    model_.materialCount = 2;
    model_.materials = static_cast<Material*>(MemAlloc(2 * sizeof(Material)));
    const Color colors[]{{109,126,129,255},{88,172,190,255}};
    for (int i=0;i<2;++i) {
        model_.materials[i] = LoadMaterialDefault();
        model_.materials[i].maps[MATERIAL_MAP_ALBEDO].color = colors[i];
        SetMaterialTexture(&model_.materials[i],MATERIAL_MAP_NORMAL,normal_);
    }
}

void ExplorerModel::update(const ExplorerPose& pose) const {
    load();
    const auto skin = characterSkinPose(pose,rest_);
    for (int i = 0; i < model_.meshCount; ++i) {
        const auto& part = parts_[i];
        auto& mesh = model_.meshes[i];
        for (int v = 0; v < mesh.vertexCount; ++v) {
            Vector3 position{}, normal{};
            const auto& influence = part.influences[v];
            for (int w = 0; w < 4; ++w) {
                const int joint = influence.joints[w];
                const float weight = influence.weights[w];
                if (weight <= 0) continue;
                const auto local = Vector3Subtract(part.restPosition[v], rest_[joint]);
                position = Vector3Add(position, Vector3Scale(Vector3Add(skin[joint].position, Vector3RotateByQuaternion(local, skin[joint].rotation)), weight));
                normal = Vector3Add(normal, Vector3Scale(Vector3RotateByQuaternion(part.restNormal[v], skin[joint].rotation), weight));
            }
            normal = Vector3Normalize(normal);
            mesh.vertices[v*3] = position.x; mesh.vertices[v*3+1] = position.y; mesh.vertices[v*3+2] = position.z;
            mesh.normals[v*3] = normal.x; mesh.normals[v*3+1] = normal.y; mesh.normals[v*3+2] = normal.z;
        }
        UpdateMeshBuffer(mesh, 0, mesh.vertices, mesh.vertexCount * sizeof(Vector3), 0);
        UpdateMeshBuffer(mesh, 2, mesh.normals, mesh.vertexCount * sizeof(Vector3), 0);
    }
}

void ExplorerModel::draw(Shader shader) const {
    for (int i = 0; i < model_.materialCount; ++i) model_.materials[i].shader = shader;
    DrawModel(model_, {}, 1.0f, WHITE);
}
} // namespace game
