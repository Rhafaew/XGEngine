#include "engine_next/world/ProceduralGenerator.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <unordered_map>

namespace nova::world {
namespace {
using Json = nlohmann::json;
const auto relativeFile = std::filesystem::path(".nova/Procedural/ScatterGraph.json");
bool valid(const ScatterSettings& s) {
    const bool parametersValid = !s.graphId.empty() && s.count > 0 && s.count <= 10000 && std::isfinite(s.extentX) && s.extentX > 0 && s.extentX <= 100000 &&
        std::isfinite(s.extentZ) && s.extentZ > 0 && s.extentZ <= 100000 && std::isfinite(s.minScale) &&
        std::isfinite(s.maxScale) && s.minScale > 0 && s.minScale <= s.maxScale && s.maxScale <= 1000 &&
        std::isfinite(s.density) && s.density >= 0.0 && s.density <= 1.0 &&
        std::isfinite(s.minSpacing) && s.minSpacing >= 0.01 && s.minSpacing <= 100000.0 &&
        std::isfinite(s.offsetX) && std::abs(s.offsetX) <= 100000 && std::isfinite(s.offsetZ) && std::abs(s.offsetZ) <= 100000;
    if (!parametersValid) return false;
    for (const double maskValue : s.densityMask)
        if (!std::isfinite(maskValue) || maskValue < 0.0 || maskValue > 1.0) return false;
    for (const auto& position : s.nodePositions)
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || position.x < 0.0 || position.x > 1.0 || position.y < 0.0 || position.y > 1.0) return false;
    return true;
}
}

ScatterResult evaluateScatter(const ScatterSettings& settings) {
    if (!valid(settings)) return {{}, "Parâmetros do gerador procedural inválidos."};
    ScatterResult result; result.points.reserve(settings.count);
    std::uint64_t state = settings.seed;
    std::vector<ScatterPoint> spacingAccepted;
    if (settings.useSpacingNode) spacingAccepted.reserve(settings.count);
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> acceptedGrid;
    const double spacingCellSize = settings.minSpacing / std::sqrt(2.0);
    const double minSpacingSquared = settings.minSpacing * settings.minSpacing;
    auto sample = [&state]() {
        state += 0x9e3779b97f4a7c15ULL;
        std::uint64_t value = state;
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        value ^= value >> 31;
        return static_cast<double>(value >> 11) * (1.0 / 9007199254740992.0);
    };
    for (std::uint32_t i = 0; i < settings.count; ++i) {
        const double x = (sample() * 2.0 - 1.0) * settings.extentX;
        const double z = (sample() * 2.0 - 1.0) * settings.extentZ;
        const double scale = settings.minScale + sample() * (settings.maxScale - settings.minScale);
        const double densityRoll = settings.useDensityNode ? sample() : 0.0;
        const double outputX = x + (settings.useOffsetNode ? settings.offsetX : 0.0);
        const double outputZ = z + (settings.useOffsetNode ? settings.offsetZ : 0.0);
        std::uint64_t bucketKey{};
        std::int64_t bucketX{}, bucketZ{};
        if (settings.useSpacingNode) {
            bucketX = static_cast<std::int64_t>(std::floor((x + settings.extentX) / spacingCellSize));
            bucketZ = static_cast<std::int64_t>(std::floor((z + settings.extentZ) / spacingCellSize));
            bool tooClose = false;
            for (std::int64_t dz = -2; dz <= 2 && !tooClose; ++dz) for (std::int64_t dx = -2; dx <= 2 && !tooClose; ++dx) {
                const std::int64_t nearbyX = bucketX + dx, nearbyZ = bucketZ + dz;
                if (nearbyX < 0 || nearbyZ < 0) continue;
                const std::uint64_t key = (static_cast<std::uint64_t>(nearbyX) << 32) | static_cast<std::uint32_t>(nearbyZ);
                const auto bucket = acceptedGrid.find(key);
                if (bucket == acceptedGrid.end()) continue;
                for (const auto acceptedIndex : bucket->second) {
                    const auto& accepted = spacingAccepted[acceptedIndex];
                    const double dxWorld = outputX - accepted.x, dzWorld = outputZ - accepted.z;
                    if (dxWorld * dxWorld + dzWorld * dzWorld < minSpacingSquared) { tooClose = true; break; }
                }
            }
            if (tooClose) continue;
            bucketKey = (static_cast<std::uint64_t>(bucketX) << 32) | static_cast<std::uint32_t>(bucketZ);
            spacingAccepted.push_back({outputX, outputZ, scale});
            acceptedGrid[bucketKey].push_back(spacingAccepted.size() - 1);
        }
        if (settings.useDensityNode) {
            const double localDensity = settings.density * sampleDensityMask(settings, x, z);
            if (densityRoll >= localDensity) continue;
        }
        result.points.push_back({outputX, outputZ, scale});
    }
    return result;
}

double sampleDensityMask(const ScatterSettings& settings, double worldX, double worldZ) {
    if (!std::isfinite(worldX) || !std::isfinite(worldZ) || !std::isfinite(settings.extentX) ||
        !std::isfinite(settings.extentZ) || settings.extentX <= 0.0 || settings.extentZ <= 0.0) return 0.0;
    struct AxisSample { std::size_t low{}, high{}; double blend{}; };
    const auto axisSample = [](double coordinate, double extent) {
        const double normalized = std::clamp((coordinate / extent + 1.0) * 0.5, 0.0, 1.0);
        const double gridPosition = normalized * static_cast<double>(scatterDensityMaskSide) - 0.5;
        const double base = std::floor(gridPosition);
        const int maximum = static_cast<int>(scatterDensityMaskSide) - 1;
        const int low = std::clamp(static_cast<int>(base), 0, maximum);
        const int high = std::clamp(static_cast<int>(base) + 1, 0, maximum);
        return AxisSample{static_cast<std::size_t>(low), static_cast<std::size_t>(high),
                          std::clamp(gridPosition - base, 0.0, 1.0)};
    };
    const auto x = axisSample(worldX, settings.extentX);
    const auto z = axisSample(worldZ, settings.extentZ);
    const double top = settings.densityMask[z.low * scatterDensityMaskSide + x.low] * (1.0 - x.blend) +
                       settings.densityMask[z.low * scatterDensityMaskSide + x.high] * x.blend;
    const double bottom = settings.densityMask[z.high * scatterDensityMaskSide + x.low] * (1.0 - x.blend) +
                          settings.densityMask[z.high * scatterDensityMaskSide + x.high] * x.blend;
    return top * (1.0 - z.blend) + bottom * z.blend;
}

bool paintDensityMask(ScatterSettings& settings, double centerCellX, double centerCellZ,
                      double radiusCells, double value, double softness) {
    if (!std::isfinite(centerCellX) || !std::isfinite(centerCellZ) || centerCellX < 0.0 || centerCellX > scatterDensityMaskSide ||
        centerCellZ < 0.0 || centerCellZ > scatterDensityMaskSide || !std::isfinite(radiusCells) || radiusCells <= 0.0 ||
        radiusCells > scatterDensityMaskSide || !std::isfinite(value) || value < 0.0 || value > 1.0 ||
        !std::isfinite(softness) || softness < 0.0 || softness > 1.0) return false;
    bool changed = false;
    const double featherWidth = radiusCells * softness;
    const double fullStrengthRadius = radiusCells - featherWidth;
    for (std::size_t z = 0; z < scatterDensityMaskSide; ++z) {
        for (std::size_t x = 0; x < scatterDensityMaskSide; ++x) {
            const double dx = static_cast<double>(x) + 0.5 - centerCellX;
            const double dz = static_cast<double>(z) + 0.5 - centerCellZ;
            const double distance = std::sqrt(dx * dx + dz * dz);
            if (distance > radiusCells) continue;
            double influence = 1.0;
            if (softness > 0.0 && distance > fullStrengthRadius) {
                const double t = std::clamp((radiusCells - distance) / featherWidth, 0.0, 1.0);
                influence = t * t * (3.0 - 2.0 * t);
            }
            const auto index = z * scatterDensityMaskSide + x;
            const double updated = settings.densityMask[index] + (value - settings.densityMask[index]) * influence;
            if (updated != settings.densityMask[index]) { settings.densityMask[index] = updated; changed = true; }
        }
    }
    return changed;
}

std::vector<EntityId> replaceScatterOutput(WorldDocument& world, const ScatterSettings& settings,
                                           const ScatterResult& result) {
    if (!valid(settings) || !result || result.points.size() > settings.count ||
        (!settings.useDensityNode && !settings.useSpacingNode && result.points.size() != settings.count)) return {};
    std::vector<EntityId> previous;
    for (const auto& entity : world.entities())
        if (entity.proceduralGraphId == settings.graphId) previous.push_back(entity.id);
    for (const auto id : previous) world.removeEntity(id);
    std::vector<EntityId> created;
    created.reserve(result.points.size());
    for (std::size_t i = 0; i < result.points.size(); ++i) {
        const auto id = world.createEntity("Scatter " + std::to_string(i + 1));
        if (!id) break;
        auto* entity = world.findEntity(*id);
        const auto& point = result.points[i];
        entity->transform.position = {point.x, 0.0, point.z};
        entity->transform.scale = {point.scale, point.scale, point.scale};
        entity->proceduralGraphId = settings.graphId;
        created.push_back(*id);
    }
    return created;
}

ScatterSettings loadScatterSettings(const std::filesystem::path& projectRoot, std::string& error) {
    std::ifstream in(projectRoot / relativeFile, std::ios::binary);
    if (!in) return {};
    Json json;
    try { in >> json; } catch (const std::exception& e) { error = std::string("Graph procedural inválido: ") + e.what(); return {}; }
    ScatterSettings s;
    try {
        const int version = json.is_object() ? json.value("version", 0) : 0;
        if (!json.is_object() || (version < 1 || version > 7) || json.value("type", std::string{}) != "ScatterGraph")
            throw std::runtime_error("formato ou versão não reconhecidos");
        if (json.contains("graph_id")) s.graphId = json.at("graph_id").get<std::string>();
        s.seed = json.at("seed").get<std::uint64_t>(); s.count = json.at("count").get<std::uint32_t>();
        s.extentX = json.at("extent_x").get<double>(); s.extentZ = json.at("extent_z").get<double>();
        s.minScale = json.at("min_scale").get<double>(); s.maxScale = json.at("max_scale").get<double>();
        if (version >= 2) {
            s.useOffsetNode = json.at("use_offset_node").get<bool>();
            s.offsetX = json.at("offset_x").get<double>(); s.offsetZ = json.at("offset_z").get<double>();
        }
        if (version >= 5) {
            s.useDensityNode = json.at("use_density_node").get<bool>();
            s.density = json.at("density").get<double>();
        }
        if (version >= 7) {
            s.useSpacingNode = json.at("use_spacing_node").get<bool>();
            s.minSpacing = json.at("minimum_spacing").get<double>();
        }
        if (version >= 6) {
            const auto& mask = json.at("density_mask");
            if (!mask.is_array() || mask.size() != scatterDensityMaskCellCount)
                throw std::runtime_error("a máscara de densidade deve conter 256 células");
            for (std::size_t i = 0; i < scatterDensityMaskCellCount; ++i) s.densityMask[i] = mask.at(i).get<double>();
        }
        if (version >= 3) {
            const auto& positions = json.at("node_positions");
            const std::size_t expectedCount = version >= 7 ? s.nodePositions.size() : version >= 5 ? 5 : 4;
            if (!positions.is_array() || positions.size() != expectedCount)
                throw std::runtime_error("layout de nós contém quantidade inesperada de posições");
            for (std::size_t i = 0; i < expectedCount; ++i) {
                const auto& position = positions.at(i);
                if (!position.is_array() || position.size() != 2) throw std::runtime_error("posição de nó inválida");
                const std::size_t destination = version >= 7 ? i : version >= 5 ? (i < 2 ? i : i + 1) : (i < 2 ? i : i + 2);
                s.nodePositions[destination] = {position.at(0).get<double>(), position.at(1).get<double>()};
            }
        }
        if (version == 4) {
            const auto& connections = json.at("connections");
            const auto direct = Json::array({Json::array({"scatter", "output"})});
            const auto offset = Json::array({Json::array({"scatter", "offset"}), Json::array({"offset", "output"})});
            if (connections == direct) s.useOffsetNode = false;
            else if (connections == offset) s.useOffsetNode = true;
            else throw std::runtime_error("conexões não suportadas para este ScatterGraph");
        }
        if (version >= 5 && version < 7) {
            const auto& connections = json.at("connections");
            bool matched = false;
            for (const bool densityEnabled : {false, true}) for (const bool offsetEnabled : {false, true}) {
                std::vector<std::string> chain{"scatter"};
                if (densityEnabled) chain.emplace_back("density");
                if (offsetEnabled) chain.emplace_back("offset");
                chain.emplace_back("output");
                Json expected = Json::array();
                for (std::size_t i = 0; i + 1 < chain.size(); ++i) expected.push_back(Json::array({chain[i], chain[i + 1]}));
                if (connections == expected) { s.useDensityNode = densityEnabled; s.useOffsetNode = offsetEnabled; matched = true; break; }
            }
            if (!matched) throw std::runtime_error("conexões não suportadas para este ScatterGraph");
        }
        if (version >= 7) {
            const auto& connections = json.at("connections");
            bool matched = false;
            for (const bool spacingEnabled : {false, true}) for (const bool densityEnabled : {false, true})
                for (const bool offsetEnabled : {false, true}) {
                    std::vector<std::string> chain{"scatter"};
                    if (spacingEnabled) chain.emplace_back("poisson");
                    if (densityEnabled) chain.emplace_back("density");
                    if (offsetEnabled) chain.emplace_back("offset");
                    chain.emplace_back("output");
                    Json expected = Json::array();
                    for (std::size_t i = 0; i + 1 < chain.size(); ++i) expected.push_back(Json::array({chain[i], chain[i + 1]}));
                    if (connections == expected) {
                        s.useSpacingNode = spacingEnabled; s.useDensityNode = densityEnabled; s.useOffsetNode = offsetEnabled;
                        matched = true; break;
                    }
                }
            if (!matched) throw std::runtime_error("conexões não suportadas para este ScatterGraph");
        }
    } catch (const std::exception& e) { error = std::string("Campos do graph procedural inválidos: ") + e.what(); return {}; }
    if (!valid(s)) error = "Graph procedural contém parâmetros fora dos limites.";
    for (const auto& position : s.nodePositions) {
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || position.x < 0.0 || position.x > 1.0 || position.y < 0.0 || position.y > 1.0) {
            error = "Graph procedural contém posições de nó fora dos limites.";
            return {};
        }
    }
    return s;
}

bool saveScatterSettings(const std::filesystem::path& projectRoot, const ScatterSettings& s, std::string& error) {
    if (!valid(s)) { error = "Parâmetros do gerador procedural inválidos."; return false; }
    const auto path = projectRoot / relativeFile;
    std::error_code ec; std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) { error = "Não foi possível criar a pasta do graph: " + ec.message(); return false; }
    auto temporary = path; temporary += ".tmp";
    { std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
      if (!out) { error = "Não foi possível salvar o graph procedural."; return false; }
      Json positions = Json::array();
      for (const auto& position : s.nodePositions) positions.push_back(Json::array({position.x, position.y}));
      Json densityMask = Json::array();
      for (const double value : s.densityMask) densityMask.push_back(value);
      std::vector<std::string> chain{"scatter"};
      if (s.useSpacingNode) chain.emplace_back("poisson");
      if (s.useDensityNode) chain.emplace_back("density");
      if (s.useOffsetNode) chain.emplace_back("offset");
      chain.emplace_back("output");
      Json connections = Json::array();
      for (std::size_t i = 0; i + 1 < chain.size(); ++i) connections.push_back(Json::array({chain[i], chain[i + 1]}));
      out << Json{{"version",7},{"type","ScatterGraph"},{"graph_id",s.graphId},{"seed",s.seed},{"count",s.count},
                  {"extent_x",s.extentX},{"extent_z",s.extentZ},{"min_scale",s.minScale},{"max_scale",s.maxScale},
                  {"use_spacing_node",s.useSpacingNode},{"minimum_spacing",s.minSpacing},
                  {"use_density_node",s.useDensityNode},{"density",s.density},{"density_mask",densityMask},{"use_offset_node",s.useOffsetNode},
                  {"offset_x",s.offsetX},{"offset_z",s.offsetZ},{"node_positions",positions},
                  {"connections",connections}}.dump(2) << '\n';
      if (!out) { error = "Falha ao gravar o graph procedural."; return false; } }
    auto backup = path; backup += ".previous";
    const bool hadPrevious = std::filesystem::exists(path, ec);
    if (ec) { error = "Não foi possível verificar o graph anterior: " + ec.message(); return false; }
    if (hadPrevious) {
        std::filesystem::remove(backup, ec); ec.clear();
        std::filesystem::rename(path, backup, ec);
        if (ec) { error = "Não foi possível preservar o graph anterior: " + ec.message(); return false; }
    }
    std::filesystem::rename(temporary, path, ec);
    if (ec && hadPrevious) {
        std::error_code restoreError; std::filesystem::rename(backup, path, restoreError);
        if (restoreError) error = "Falha ao atualizar o graph e restaurar a cópia anterior: " + restoreError.message();
    }
    if (ec) { if (error.empty()) error = "Não foi possível substituir o graph procedural: " + ec.message(); return false; }
    if (hadPrevious) { std::error_code ignored; std::filesystem::remove(backup, ignored); }
    return true;
}
}
