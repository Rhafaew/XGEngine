#include "engine/StaticGeometry.hpp"
#include "raymath.h"

#include <cmath>

namespace engine {
StaticGeometry::~StaticGeometry() { if (model_.meshCount) UnloadModel(model_); }
void StaticGeometry::clear() { vertices_.clear(); dirty_ = true; }
void StaticGeometry::triangle(Vertex a, Vertex b, Vertex c) {
    vertices_.insert(vertices_.end(), {a, b, c});
    dirty_ = true;
}

void StaticGeometry::ellipsoid(Vector3 center, Vector3 radius, Color color, int rings, int sectors) {
    const auto vertex = [&](int row, int column) {
        const float latitude = row * PI / rings, longitude = column * 2 * PI / sectors;
        const Vector3 p{std::sin(latitude) * std::cos(longitude), std::cos(latitude), std::sin(latitude) * std::sin(longitude)};
        // Inverse scale is essential: forward-scaled normals darken stretched
        // crowns incorrectly. Positions and normals are baked in world space.
        return Vertex{Vector3Add(center, Vector3Multiply(p, radius)),
            Vector3Normalize({p.x / radius.x, p.y / radius.y, p.z / radius.z}), color};
    };
    for (int y = 0; y < rings; ++y) for (int x = 0; x < sectors; ++x) {
        const auto a = vertex(y, x), b = vertex(y, x + 1), c = vertex(y + 1, x), d = vertex(y + 1, x + 1);
        if (y > 0) triangle(a, b, c);
        if (y + 1 < rings) triangle(b, d, c);
    }
}

void StaticGeometry::cylinder(Vector3 from, Vector3 to, float bottomRadius, float topRadius, int sides, Color color) {
    const Vector3 delta = Vector3Subtract(to, from);
    const float length = Vector3Length(delta);
    if (length < 0.00001f || sides < 3) return;
    const Vector3 axis = Vector3Scale(delta, 1 / length);
    const Vector3 u = Vector3Normalize(Vector3CrossProduct(axis, std::abs(axis.z) < 0.9f ? Vector3{0, 0, 1} : Vector3{1, 0, 0}));
    const Vector3 v = Vector3CrossProduct(axis, u);
    for (int i = 0; i < sides; ++i) {
        const float a = i * 2 * PI / sides, b = (i + 1) * 2 * PI / sides;
        const Vector3 ra = Vector3Add(Vector3Scale(u, std::cos(a)), Vector3Scale(v, std::sin(a)));
        const Vector3 rb = Vector3Add(Vector3Scale(u, std::cos(b)), Vector3Scale(v, std::sin(b)));
        const Vector3 na = Vector3Normalize(Vector3Add(ra, Vector3Scale(axis, (bottomRadius - topRadius) / length)));
        const Vector3 nb = Vector3Normalize(Vector3Add(rb, Vector3Scale(axis, (bottomRadius - topRadius) / length)));
        const Vector3 p = Vector3Add(from, Vector3Scale(ra, bottomRadius)), q = Vector3Add(from, Vector3Scale(rb, bottomRadius));
        const Vector3 r = Vector3Add(to, Vector3Scale(ra, topRadius)), s = Vector3Add(to, Vector3Scale(rb, topRadius));
        triangle({p, na, color}, {q, nb, color}, {r, na, color});
        triangle({r, na, color}, {q, nb, color}, {s, nb, color});
        triangle({from, Vector3Negate(axis), color}, {q, Vector3Negate(axis), color}, {p, Vector3Negate(axis), color});
        triangle({to, axis, color}, {r, axis, color}, {s, axis, color});
    }
}

void StaticGeometry::box(Vector3 center, Vector3 size, Color color) {
    const Vector3 half = Vector3Scale(size, 0.5f);
    const Vector3 normals[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (Vector3 n : normals) {
        const Vector3 u = n.y != 0 ? Vector3{1, 0, 0} : Vector3{0, 1, 0};
        const Vector3 v = Vector3CrossProduct(n, u);
        const auto at = [&](float x, float y) {
            return Vertex{Vector3Add(center, Vector3Multiply(Vector3Add(n, Vector3Add(Vector3Scale(u, x), Vector3Scale(v, y))), half)), n, color};
        };
        const auto a = at(-1, -1), b = at(1, -1), c = at(1, 1), d = at(-1, 1);
        triangle(a, b, c); triangle(a, c, d);
    }
}

void StaticGeometry::draw(Shader shader) const {
    if (dirty_) {
        if (model_.meshCount) UnloadModel(model_);
        model_ = {};
        if (!vertices_.empty()) {
            Mesh mesh{};
            mesh.vertexCount = static_cast<int>(vertices_.size());
            mesh.triangleCount = mesh.vertexCount / 3;
            mesh.vertices = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
            mesh.normals = static_cast<float*>(MemAlloc(mesh.vertexCount * 3 * sizeof(float)));
            mesh.colors = static_cast<unsigned char*>(MemAlloc(mesh.vertexCount * 4));
            for (int i = 0; i < mesh.vertexCount; ++i) {
                const auto& vertex = vertices_[i];
                mesh.vertices[i * 3] = vertex.position.x; mesh.vertices[i * 3 + 1] = vertex.position.y; mesh.vertices[i * 3 + 2] = vertex.position.z;
                mesh.normals[i * 3] = vertex.normal.x; mesh.normals[i * 3 + 1] = vertex.normal.y; mesh.normals[i * 3 + 2] = vertex.normal.z;
                mesh.colors[i * 4] = vertex.color.r; mesh.colors[i * 4 + 1] = vertex.color.g;
                mesh.colors[i * 4 + 2] = vertex.color.b; mesh.colors[i * 4 + 3] = vertex.color.a;
            }
            UploadMesh(&mesh, false);
            model_ = LoadModelFromMesh(mesh);
        }
        dirty_ = false;
    }
    if (model_.meshCount) {
        model_.materials[0].shader = shader;
        DrawModel(model_, {}, 1, WHITE);
    }
}
} // namespace engine
