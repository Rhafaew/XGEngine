#include "engine_next/world/WorldDocument.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>

namespace {
int fail(const char* message) { std::cerr << message << '\n'; return 1; }
}

int main() {
    using nova::world::WorldDocument;
    using Json = nlohmann::json;

    WorldDocument world("Test World");
    const auto first = world.createEntity("Terrain");
    const auto second = world.createEntity("Light");
    if (!first || !second || *first != 1 || *second != 2) return fail("IDs não foram alocados de forma estável.");
    auto* terrain = world.findEntity(*first);
    terrain->transform.position = {2.5, -1.0, 7.25};
    terrain->transform.rotation = {std::sqrt(0.5), 0.0, std::sqrt(0.5), 0.0};
    terrain->transform.scale = {2.0, 1.0, 0.5};
    world.findEntity(*second)->enabled = false;

    const auto encoded = world.serialize();
    const auto decoded = WorldDocument::deserialize(encoded);
    if (!decoded || decoded.world->entities().size() != 2) return fail("Roundtrip JSON falhou.");
    const auto* restored = decoded.world->findEntity(*first);
    if (!restored || restored->transform.position.y != -1.0 || std::abs(restored->transform.rotation.y - std::sqrt(0.5)) > 1e-10 ||
        restored->transform.scale.z != 0.5 || decoded.world->findEntity(*second)->enabled)
        return fail("Transform ou estado da entidade não foi preservado.");

    if (!world.removeEntity(*first) || world.createEntity("After deletion") != 3)
        return fail("Remover entidade reutilizou um ID antigo.");

    Json version2 = Json::parse(encoded);
    version2["version"] = 2;
    for (auto& entity : version2["entities"]) { entity.erase("material_id"); entity.erase("procedural_graph_id"); }
    auto migrated = WorldDocument::deserialize(version2.dump());
    if (!migrated || !migrated.world->findEntity(*first) || !migrated.world->findEntity(*first)->materialId.empty())
        return fail("Documento v2 não foi migrado para material vazio.");
    world.findEntity(*second)->materialId = "material-test-guid";
    world.findEntity(*second)->proceduralGraphId = "scatter-main";
    const auto materialRoundtrip = WorldDocument::deserialize(world.serialize());
    if (!materialRoundtrip || materialRoundtrip.world->findEntity(*second)->materialId != "material-test-guid" ||
        materialRoundtrip.world->findEntity(*second)->proceduralGraphId != "scatter-main")
        return fail("Referência de material ou graph procedural não foi preservada no documento v4.");
    Json version3 = Json::parse(encoded); version3["version"] = 3;
    for (auto& entity : version3["entities"]) entity.erase("procedural_graph_id");
    const auto migratedV3 = WorldDocument::deserialize(version3.dump());
    if (!migratedV3 || !migratedV3.world->findEntity(*first)->proceduralGraphId.empty())
        return fail("Documento v3 não migrou para referência procedural vazia.");

    Json malformed = Json::parse(encoded);
    malformed["entities"][1]["id"] = malformed["entities"][0]["id"];
    if (WorldDocument::deserialize(malformed.dump())) return fail("ID duplicado foi aceito.");
    malformed = Json::parse(encoded);
    malformed["version"] = 999;
    if (WorldDocument::deserialize(malformed.dump())) return fail("Versão desconhecida foi aceita.");
    malformed = Json::parse(encoded);
    malformed["entities"][0]["transform"]["position"][0] = std::numeric_limits<double>::infinity();
    if (WorldDocument::deserialize(malformed.dump())) return fail("Transformação não finita foi aceita.");
    if (WorldDocument::deserialize("{\"format\":\"NovaWorld\",\"format\":\"NovaWorld\"}"))
        return fail("Chave JSON duplicada foi aceita.");

    const auto file = std::filesystem::temp_directory_path() / "nova-world-f6-t02" / "Main.world";
    std::string error;
    if (!world.save(file, error)) { std::cerr << error << '\n'; return 1; }
    auto loaded = WorldDocument::load(file);
    if (!loaded || loaded.world->entities().size() != 2 || loaded.world->nextEntityId() != 4)
        return fail("Salvar e carregar documento de mundo falhou.");
    world.findEntity(*second)->transform.position.x = std::numeric_limits<double>::quiet_NaN();
    if (world.save(file, error)) return fail("Salvar transformação inválida deveria falhar.");
    loaded = WorldDocument::load(file);
    if (!loaded || loaded.world->entities().size() != 2)
        return fail("Falha de gravação corrompeu o arquivo anterior.");
    std::error_code ignored;
    std::filesystem::remove_all(file.parent_path(), ignored);
    std::cout << "Mundo versionado: IDs, transformações, validação, salvamento atômico e roundtrip aprovados.\n";
    return 0;
}
