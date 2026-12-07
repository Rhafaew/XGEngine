#include "game/SandboxLevel.hpp"

#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace game {
namespace {
float smooth(float a, float b, float value) {
    const float t = std::clamp((value - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float landscape(float x, float z) {
    const float west = 3.8f * std::exp(-((x + 15) * (x + 15) / 80 + (z + 12) * (z + 12) / 90));
    const float east = 2.8f * std::exp(-((x - 15) * (x - 15) / 75 + (z + 12) * (z + 12) / 70));
    const float corridor = smooth(2.0f, 5.0f, std::abs(x));
    const float ravine = -1.25f * std::exp(-(z + 6) * (z + 6) / 3.0f) * std::exp(-std::pow(x / 12.0f, 6));
    const float ripples = (std::sin(x * 0.38f) * std::cos(z * 0.29f) * 0.11f + std::sin(x * 0.83f + z * 0.55f) * 0.025f) * corridor;
    float h = (west + east) * corridor + ravine + ripples;
    const float camp = smooth(6.0f, 10.0f, Vector2Distance({x, z}, {0, 11}));
    const float ruins = smooth(4.0f, 6.0f, std::max(std::abs(x), std::abs(z + 14.5f)));
    h *= camp * ruins;
    // Costa irregular com praia e fundo marinho continuo. Nenhuma parede
    // delimita a ilha; a mesma superficie serve ao desenho e a colisao.
    const float coast = std::sqrt(x * x / (30 * 30) + z * z / (28 * 28)) +
        std::sin(x * 0.17f + z * 0.13f) * 0.035f;
    h = Lerp(h, -5.0f, smooth(0.78f, 1.38f, coast));
    return h;
}
}

void SandboxLevel::addBox(Vector3 min, Vector3 max, Color color, bool outlined, bool visible) {
    scene.solids.push_back({{min, max}, color, visible, false});
    (void)outlined;
}

float SandboxLevel::groundHeight(float x, float z) const {
    return scene.terrain->heightAt(x, z);
}

void SandboxLevel::build() {
    decorationsBuilt_ = false;
    scene.solids.clear();
    scene.items.clear();
    trees.clear();
    rocks.clear();
    landmarks.clear();
    scene.terrain = std::make_shared<engine::HeightField>(192, 176, 0.5f, Vector2{-48, -44});
    for (int z = 0; z <= scene.terrain->rows(); ++z) for (int x = 0; x <= scene.terrain->columns(); ++x) {
        const auto p = scene.terrain->vertex(x, z);
        scene.terrain->setSample(x, z, landscape(p.x, p.z));
    }

    // Ponte: tabuleiro e corrimaos tambem participam da colisao.
    addBox({-1.3f, 0.06f, -10.0f}, {1.3f, 0.25f, -2.0f}, {127, 90, 58, 255}, false);
    addBox({-1.45f, 0.25f, -9.5f}, {-1.30f, 1.15f, -2.5f}, {99, 73, 53, 255}, false);
    addBox({1.30f, 0.25f, -9.5f}, {1.45f, 1.15f, -2.5f}, {99, 73, 53, 255}, false);

    // Acampamento: caixas e bancada, com recursos ao redor.
    addBox({-5.2f, 0.0f, 8.2f}, {-3.8f, 0.8f, 9.6f}, {140, 103, 62, 255});
    addBox({-5.0f, 0.8f, 8.4f}, {-4.0f, 1.4f, 9.4f}, {161, 121, 74, 255});
    addBox({3.5f, 0.0f, 8.0f}, {5.3f, 1.0f, 8.9f}, {114, 84, 58, 255}, false);

    // Saltos de teste: cada plataforma e separada das demais.
    for (int i = 0; i < 4; ++i) {
        const float x = 6.5f + i * 2.2f;
        const float height = i == 0 ? 0.25f : (i == 1 ? 0.50f : (i == 2 ? 1.0f : 1.25f));
        addBox({x, 0.0f, 11.0f}, {x + 1.2f, height, 12.4f}, {118, 137, 135, 255});
        landmarks.push_back({{x + 0.6f, height + 0.24f, 11.7f}, i == 0 ? "25 cm" : (i == 1 ? "50 cm" : (i == 2 ? "1.00 m" : "1.25 m"))});
    }

    // Ruinas com escada de 40 cm e passagem sob o arco.
    addBox({-4.0f, 0.0f, -17.0f}, {4.0f, 1.2f, -13.0f}, {144, 146, 125, 255}, false);
    addBox({-2.0f, 0.0f, -13.0f}, {2.0f, 0.8f, -11.5f}, {157, 157, 135, 255}, false);
    addBox({-2.0f, 0.0f, -11.5f}, {2.0f, 0.4f, -10.0f}, {170, 168, 143, 255}, false);
    for (float side : {-1.0f, 1.0f}) addBox({side * 2.75f - 0.40f, 1.2f, -15.9f},
        {side * 2.75f + 0.40f, 3.3f, -15.1f}, GRAY, false, false);
    for (int i = 0; i < 24; ++i) {
        const float a = i * PI / 24, b = (i + 1) * PI / 24;
        const Vector3 p{std::cos(a) * 2.75f, 3.3f + std::sin(a) * 2.75f, -15.5f};
        const Vector3 q{std::cos(b) * 2.75f, 3.3f + std::sin(b) * 2.75f, -15.5f};
        addBox({std::min(p.x, q.x) - 0.34f, std::min(p.y, q.y) - 0.34f, -15.84f},
            {std::max(p.x, q.x) + 0.34f, std::max(p.y, q.y) + 0.34f, -15.16f}, GRAY, false, false);
    }

    const Vector2 treePositions[] = {{-9, 13}, {-14, 9}, {-18, 15}, {-20, 3}, {-16, -3}, {-21, -10},
        {-17, -17}, {-10, -18}, {-6, -20}, {8, -18}, {14, -17}, {20, -12}, {19, -4}, {16, 4}, {18, 15}, {7, 18}, {-4, 18}};
    for (int i = 0; i < 17; ++i) {
        const Vector2 p = treePositions[i];
        const float y = groundHeight(p.x, p.y);
        trees.push_back({{p.x, y, p.y}, 3.6f + (i % 3) * 0.5f, 0.95f + (i % 2) * 0.18f});
        addBox({p.x - 0.17f, y, p.y - 0.17f}, {p.x + 0.17f, y + 2.5f, p.y + 0.17f}, BROWN, false, false);
    }
    const Vector2 rockPositions[] = {{-10, 5}, {-19, -6}, {-10, -11}, {9, -3}, {18, 0}, {12, 16}, {-19, 18}};
    for (int i = 0; i < 7; ++i) {
        const Vector2 p = rockPositions[i];
        const float y = groundHeight(p.x, p.y);
        const Vector3 size{1.2f + (i % 2) * 0.5f, 0.65f + (i % 3) * 0.18f, 0.9f};
        rocks.push_back({{p.x, y + size.y * 0.5f, p.y}, size});
        addBox({p.x - size.x * 0.5f, y, p.y - size.z * 0.5f},
            {p.x + size.x * 0.5f, y + size.y, p.y + size.z * 0.5f}, GRAY, false, false);
    }

    using engine::ItemKind;
    const auto item = [this](const char* id, float x, float z, const char* name, Color color, ItemKind kind, float surface = -100.0f) {
        const float y = surface < -99.0f ? groundHeight(x, z) : surface;
        scene.items.push_back({{x, y + 0.22f, z}, name, color, false, kind, id});
    };
    item("camp-core", 0.0f, 9.2f, "Nucleo ambar", {244, 183, 80, 255}, ItemKind::Module);
    item("camp-wood", -3.0f, 10.3f, "Madeira seca", {183, 119, 67, 255}, ItemKind::Wood);
    item("camp-herb", 3.0f, 7.0f, "Erva medicinal", {76, 196, 108, 255}, ItemKind::Herb);
    item("west-ore", -8.0f, 3.0f, "Minerio de ferro", {129, 151, 164, 255}, ItemKind::Ore);
    item("jade-core", 7.0f, 2.0f, "Modulo jade", {66, 191, 151, 255}, ItemKind::Module);
    item("hill-crystal", -15.0f, -12.0f, "Cristal da colina", {93, 191, 231, 255}, ItemKind::Crystal);
    item("west-branch", -13.0f, -3.0f, "Galho resistente", {166, 106, 59, 255}, ItemKind::Wood);
    item("ravine-ore", 6.0f, -6.0f, "Pedra da ravina", {184, 166, 128, 255}, ItemKind::Ore);
    item("east-flower", 15.0f, -11.0f, "Flor silvestre", {195, 130, 188, 255}, ItemKind::Herb);
    item("ruin-relic", 0.0f, -15.0f, "Reliquia antiga", {225, 201, 111, 255}, ItemKind::Module, 1.2f);
    item("jump-crystal", 11.5f, 11.7f, "Cristal do salto", {182, 146, 230, 255}, ItemKind::Crystal, 1.0f);
    item("sky-fragment", -7.0f, -18.0f, "Fragmento celeste", {123, 200, 212, 255}, ItemKind::Crystal);

    landmarks.push_back({{-4.5f, 1.8f, 8.9f}, "ACAMPAMENTO"});
    landmarks.push_back({{-15.0f, groundHeight(-15, -12) + 1.0f, -12.0f}, "COLINAS"});
    landmarks.push_back({{0.0f, 1.5f, -5.0f}, "PONTE"});
    landmarks.push_back({{0.0f, 6.6f, -15.5f}, "RUINAS"});
}

void SandboxLevel::buildDecorations() const {
    decorations_.clear();
    for (const auto& tree : trees) {
        const Vector3 p = tree.position;
        decorations_.cylinder(p, Vector3Add(p, {0, tree.height * 0.75f, 0}), 0.17f, 0.08f, 24, {103, 76, 53, 255});
        for (int tier = 0; tier < 3; ++tier) {
            decorations_.ellipsoid({p.x + std::sin(tier * 2.4f) * 0.48f, p.y + tree.height * (0.58f + tier * 0.12f),
                p.z + std::cos(tier * 2.4f) * 0.35f}, {tree.crownRadius * 1.18f, tree.height * 0.25f, tree.crownRadius},
                tier == 0 ? Color{54, 106, 74, 255} : (tier == 1 ? Color{70, 126, 83, 255} : Color{92, 146, 95, 255}));
        }
    }
    for (const auto& rock : rocks) {
        decorations_.ellipsoid(rock.position, Vector3Scale(rock.size, 0.5f), {123, 137, 132, 255}, 16);
    }
    for (float side : {-1.0f, 1.0f}) decorations_.cylinder({side * 2.75f, 1.2f, -15.5f},
        {side * 2.75f, 3.3f, -15.5f}, 0.43f, 0.38f, 32, {142, 151, 133, 255});
    for (int i = 0; i < 32; ++i) {
        const float a = i * PI / 32, b = (i + 1) * PI / 32;
        decorations_.cylinder({std::cos(a) * 2.75f, 3.3f + std::sin(a) * 2.75f, -15.5f},
            {std::cos(b) * 2.75f, 3.3f + std::sin(b) * 2.75f, -15.5f}, 0.34f, 0.34f, 20, {153, 158, 140, 255});
    }
    for (int i = 0; i < 16; ++i) {
        decorations_.box({0.0f, 0.253f, -9.75f + i * 0.5f}, {2.55f, 0.012f, 0.45f},
            i % 2 == 0 ? Color{162, 120, 76, 255} : Color{148, 104, 66, 255});
    }
    // Detalhes da bancada e ferragens das caixas.
    decorations_.box({4.4f, 1.03f, 8.45f}, {2.0f, 0.08f, 1.05f}, {170, 125, 75, 255});
    for (float z : {8.35f, 9.45f}) decorations_.box({-4.5f, 0.43f, z}, {1.43f, 0.12f, 0.06f}, {72, 76, 67, 255});
    // Marcos de pedra espalhados no caminho ajudam a perceber a escala.
    for (int i = 0; i < 5; ++i) {
        const float z = 6.0f - i * 2.0f;
        decorations_.box({-0.5f, groundHeight(-0.5f, z) + 0.01f, z}, {0.65f, 0.02f, 0.35f}, {198, 184, 144, 255});
    }
    decorationsBuilt_ = true;
}

void SandboxLevel::drawDecorations(Shader shader) const {
    if (!decorationsBuilt_) buildDecorations();
    decorations_.draw(shader);
}

} // namespace game
