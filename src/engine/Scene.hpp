#pragma once

#include "engine/HeightField.hpp"
#include "raylib.h"
#include <memory>

#include <string>
#include <vector>

namespace engine {
class CollisionWorld;

struct Solid {
    BoundingBox bounds;
    Color color;
    bool visible = true;
    bool outlined = true;
    Color topColor{0, 0, 0, 0};
};

enum class ItemKind { Module, Wood, Ore, Herb, Crystal };

struct Collectible {
    Vector3 position;
    std::string name;
    Color color;
    bool collected = false;
    ItemKind kind = ItemKind::Module;
    std::string id{}; // Identidade persistente; independente do nome exibido.

    BoundingBox bounds() const;
};

class Scene {
  public:
    std::vector<Solid> solids;
    std::vector<Collectible> items;
    std::shared_ptr<HeightField> terrain;
    std::shared_ptr<const CollisionWorld> collisionWorld;

    // Retorna o item mais proximo no raio, respeitando alcance e paredes.
    int findCollectible(Ray ray, float maxDistance) const;
    // A mira pode estar atras do personagem; o alcance continua partindo dele.
    int findReachableCollectible(Ray sight, Vector3 eyePosition, float reach) const;
    bool collect(int index);
    int collectedCount() const;
    void draw(int highlightedItem = -1) const;
};

} // namespace engine
