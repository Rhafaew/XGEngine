#include "engine/PhysicsOptions.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace engine {
namespace {
void check(bool ok, const char *text) {
    if (!ok)
        throw std::runtime_error(text);
}
bool range(float v, float min, float max) { return std::isfinite(v) && v >= min && v <= max; }
} // namespace
const char *collisionLayerName(int layer) {
    static const char *names[]{"Mundo",    "Objetos",  "Jogador",  "Gatilhos",
                               "Camada 4", "Camada 5", "Camada 6", "Camada 7"};
    return layer >= 0 && layer < collisionLayerCount ? names[layer] : "Invalida";
}
bool filtersInteract(CollisionFilter a, CollisionFilter b) {
    return a.layer >= 0 && a.layer < 8 && b.layer >= 0 && b.layer < 8 && a.mask >= 0 && a.mask <= 255 &&
           b.mask >= 0 && b.mask <= 255 && (a.mask & (1 << b.layer)) && (b.mask & (1 << a.layer));
}
bool sameRigidBody(const SceneObject &a, const SceneObject &b) {
    if (bool(a.rigidBody) != bool(b.rigidBody))
        return false;
    if (!a.rigidBody)
        return true;
    const auto &x = *a.rigidBody, &y = *b.rigidBody;
    return x.enabled == y.enabled && x.lockRotation == y.lockRotation && x.mass == y.mass &&
           x.gravityScale == y.gravityScale && x.friction == y.friction && x.restitution == y.restitution &&
           x.linearDamping == y.linearDamping && x.angularDamping == y.angularDamping &&
           Vector3Distance(x.velocity, y.velocity) < .00001f;
}
void validatePhysics(const SceneDocument &scene) {
    const SceneGraph graph(scene);
    int bodies = 0, sensors = 0;
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
        const auto &o = scene.objects[i];
        const auto &c = o.boxCollider;
        if (o.collision) {
            check(c.filter.layer >= 0 && c.filter.layer < 8 && c.filter.mask >= 0 && c.filter.mask <= 255,
                  "Camada ou mascara de colisao invalida.");
            if (c.sensor) {
                check(++sensors <= 128, "Limite de 128 gatilhos por cena.");
                check(c.shape != ColliderShape::StaticMesh,
                      "Gatilhos exigem caixa; uma superficie sem volume nao define uma area.");
            }
            for (auto parent = o.parent; !parent.empty();) {
                const auto &p = scene.objects[graph.index(parent)];
                check(!p.rigidBody, "Corpo fisico nao pode ter filhos com colisao. Use filhos apenas visuais "
                                    "ou separe os corpos.");
                parent = p.parent;
            }
        }
        if (!o.rigidBody)
            continue;
        check(++bodies <= 256, "Limite de 256 corpos fisicos por cena.");
        const auto &b = *o.rigidBody;
        check(o.collision && c.shape == ColliderShape::OrientedBox && !c.sensor,
              "Corpo fisico exige colisao por caixa orientada solida.");
        check(range(b.mass, .05f, 10000) && range(b.gravityScale, 0, 4) && range(b.friction, 0, 2) &&
                  range(b.restitution, 0, 1) && range(b.linearDamping, 0, 10) &&
                  range(b.angularDamping, 0, 10) && std::isfinite(Vector3Length(b.velocity)) &&
                  Vector3Length(b.velocity) <= 100,
              "Propriedades do corpo fisico fora dos limites.");
        if (!o.parent.empty()) {
            SceneObject p;
            check(decomposeTransform(graph.parentWorld(o.id), p) &&
                      std::abs(p.scale.x - p.scale.y) < .0001f * std::max(1.f, p.scale.x) &&
                      std::abs(p.scale.y - p.scale.z) < .0001f * std::max(1.f, p.scale.y),
                  "Pai de corpo fisico exige escala uniforme e transformacao sem cisalhamento.");
        }
        const auto local = localColliderBounds(scene, o, false);
        const auto size = Vector3Subtract(local->max, local->min);
        SceneObject world;
        check(decomposeTransform(graph.world(i), world),
              "Corpo fisico exige transformacao sem cisalhamento.");
        const auto full = Vector3Multiply(size, world.scale);
        check(std::min({full.x, full.y, full.z}) >= .02f && std::max({full.x, full.y, full.z}) <= 100,
              "Caixa dinamica deve medir de 2 cm a 100 m em cada eixo.");
    }
}
} // namespace engine
