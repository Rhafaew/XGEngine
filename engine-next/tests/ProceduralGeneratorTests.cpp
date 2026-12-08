#include "engine_next/world/ProceduralGenerator.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <cmath>
#include <fstream>
#include <iostream>

int main() {
    using namespace nova::world;
    ScatterSettings settings; settings.seed = 20261207; settings.count = 256; settings.extentX = 30; settings.extentZ = 20;
    auto first = evaluateScatter(settings), second = evaluateScatter(settings);
    if (!first || !second || first.points.size() != settings.count || first.points.size() != second.points.size()) return 1;
    for (std::size_t i = 0; i < first.points.size(); ++i) {
        const auto& a = first.points[i]; const auto& b = second.points[i];
        if (a.x != b.x || a.z != b.z || a.scale != b.scale || std::abs(a.x) > settings.extentX || std::abs(a.z) > settings.extentZ) return 2;
    }
    auto offsetSettings = settings; offsetSettings.useOffsetNode = true; offsetSettings.offsetX = 5.0; offsetSettings.offsetZ = -2.5;
    const auto shifted = evaluateScatter(offsetSettings);
    if (!shifted || shifted.points[0].x != first.points[0].x + 5.0 || shifted.points[0].z != first.points[0].z - 2.5) return 7;
    auto spacingSettings = settings; spacingSettings.useSpacingNode = true; spacingSettings.minSpacing = 2.0;
    const auto spacedA = evaluateScatter(spacingSettings), spacedB = evaluateScatter(spacingSettings);
    if (!spacedA || !spacedB || spacedA.points.empty() || spacedA.points.size() >= settings.count || spacedA.points.size() != spacedB.points.size()) return 23;
    for (std::size_t i = 0; i < spacedA.points.size(); ++i) {
        if (spacedA.points[i].x != spacedB.points[i].x || spacedA.points[i].z != spacedB.points[i].z) return 24;
        for (std::size_t j = 0; j < i; ++j) {
            const double dx = spacedA.points[i].x - spacedA.points[j].x, dz = spacedA.points[i].z - spacedA.points[j].z;
            if (dx * dx + dz * dz + 1.0e-9 < spacingSettings.minSpacing * spacingSettings.minSpacing) return 25;
        }
    }
    WorldDocument spacingWorld("Poisson spacing contract");
    const auto spacingManual = spacingWorld.createEntity("Manual");
    if (!spacingManual || replaceScatterOutput(spacingWorld, spacingSettings, spacedA).size() != spacedA.points.size() ||
        spacingWorld.entities().size() != spacedA.points.size() + 1) return 26;
    auto movedLayout = settings; movedLayout.nodePositions[1] = {0.91, 0.08};
    if (!(movedLayout == settings) || evaluateScatter(movedLayout).points[12].x != first.points[12].x) return 8;
    auto densitySettings = settings; densitySettings.useDensityNode = true; densitySettings.density = 0.4;
    const auto sparseA = evaluateScatter(densitySettings), sparseB = evaluateScatter(densitySettings);
    if (!sparseA || !sparseB || sparseA.points.empty() || sparseA.points.size() >= settings.count || sparseA.points.size() != sparseB.points.size()) return 11;
    for (std::size_t i = 0; i < sparseA.points.size(); ++i)
        if (sparseA.points[i].x != sparseB.points[i].x || sparseA.points[i].z != sparseB.points[i].z || sparseA.points[i].scale != sparseB.points[i].scale) return 12;
    auto maskSettings = settings; maskSettings.useDensityNode = true; maskSettings.density = 1.0;
    const auto fullMask = evaluateScatter(maskSettings);
    const auto& firstCandidate = fullMask.points.front();
    const auto maskX = static_cast<std::size_t>((firstCandidate.x / (2.0 * maskSettings.extentX) + 0.5) * scatterDensityMaskSide);
    const auto maskZ = static_cast<std::size_t>((firstCandidate.z / (2.0 * maskSettings.extentZ) + 0.5) * scatterDensityMaskSide);
    const auto zeroedCell = std::min(scatterDensityMaskSide - 1, maskZ) * scatterDensityMaskSide + std::min(scatterDensityMaskSide - 1, maskX);
    maskSettings.densityMask[zeroedCell] = 0.0;
    const auto paintedMaskA = evaluateScatter(maskSettings), paintedMaskB = evaluateScatter(maskSettings);
    if (!fullMask || !paintedMaskA || !paintedMaskB || paintedMaskA.points.size() >= fullMask.points.size() ||
        paintedMaskA.points.size() != paintedMaskB.points.size()) return 16;
    for (std::size_t i = 0; i < paintedMaskA.points.size(); ++i)
        if (paintedMaskA.points[i].x != paintedMaskB.points[i].x || paintedMaskA.points[i].z != paintedMaskB.points[i].z) return 17;
    auto interpolationMask = settings; interpolationMask.densityMask.fill(0.0);
    constexpr std::size_t maskRow = 8, maskColumn = 8;
    interpolationMask.densityMask[maskRow * scatterDensityMaskSide + maskColumn] = 1.0;
    const double cellWidthX = 2.0 * interpolationMask.extentX / scatterDensityMaskSide;
    const double cellWidthZ = 2.0 * interpolationMask.extentZ / scatterDensityMaskSide;
    const double centerX = ((static_cast<double>(maskColumn) + 0.5) / scatterDensityMaskSide * 2.0 - 1.0) * interpolationMask.extentX;
    const double centerZ = ((static_cast<double>(maskRow) + 0.5) / scatterDensityMaskSide * 2.0 - 1.0) * interpolationMask.extentZ;
    if (sampleDensityMask(interpolationMask, centerX, centerZ) != 1.0 ||
        std::abs(sampleDensityMask(interpolationMask, centerX + cellWidthX * 0.5, centerZ) - 0.5) > 1.0e-9 ||
        std::abs(sampleDensityMask(interpolationMask, centerX + cellWidthX * 0.5, centerZ + cellWidthZ * 0.5) - 0.25) > 1.0e-9 ||
        sampleDensityMask(interpolationMask, centerX + cellWidthX * 2.0, centerZ) != 0.0) return 22;
    auto hardBrush = settings; hardBrush.densityMask.fill(1.0);
    if (!paintDensityMask(hardBrush, 8.5, 8.5, 1.5, 0.0, 0.0) || hardBrush.densityMask[8 * scatterDensityMaskSide + 8] != 0.0 ||
        hardBrush.densityMask[8 * scatterDensityMaskSide + 10] != 1.0) return 20;
    auto softBrush = settings; softBrush.densityMask.fill(1.0);
    if (!paintDensityMask(softBrush, 8.5, 8.5, 3.0, 0.0, 0.5) || softBrush.densityMask[8 * scatterDensityMaskSide + 8] != 0.0 ||
        !(softBrush.densityMask[8 * scatterDensityMaskSide + 10] > 0.0 && softBrush.densityMask[8 * scatterDensityMaskSide + 10] < 1.0) ||
        softBrush.densityMask[8 * scatterDensityMaskSide + 12] != 1.0 || paintDensityMask(softBrush, 8.0, 8.0, 0.0, 1.0, 0.0)) return 21;
    WorldDocument densityWorld("Density output contract");
    const auto densityManual = densityWorld.createEntity("Manual");
    const auto densityOutput = replaceScatterOutput(densityWorld, densitySettings, sparseA);
    if (!densityManual || densityOutput.size() != sparseA.points.size() || densityWorld.entities().size() != sparseA.points.size() + 1) return 14;
    densitySettings.density = 0.0;
    const auto emptyDensity = evaluateScatter(densitySettings);
    if (!emptyDensity || !emptyDensity.points.empty() || !replaceScatterOutput(densityWorld, densitySettings, emptyDensity).empty() ||
        densityWorld.entities().size() != 1 || densityWorld.findEntity(*densityManual)->name != "Manual") return 13;
    WorldDocument world("Scatter contract");
    const auto manual = world.createEntity("Manual");
    const auto firstOutput = replaceScatterOutput(world, settings, first);
    const auto secondOutput = replaceScatterOutput(world, settings, second);
    if (!manual || firstOutput.size() != settings.count || secondOutput.size() != settings.count ||
        world.entities().size() != settings.count + 1 || world.findEntity(*manual)->name != "Manual" ||
        firstOutput.front() == secondOutput.front()) return 6;
    settings.count = 0;
    if (evaluateScatter(settings)) return 3;
    settings.count = 256;
    auto invalidMask = settings; invalidMask.densityMask[0] = 1.01;
    auto invalidSpacing = settings; invalidSpacing.useSpacingNode = true; invalidSpacing.minSpacing = 0.0;
    if (evaluateScatter(invalidMask) || evaluateScatter(invalidSpacing)) return 18;
    settings.useOffsetNode = true; settings.offsetX = 5.0; settings.offsetZ = -2.5;
    settings.useSpacingNode = true; settings.minSpacing = 1.75;
    settings.useDensityNode = true; settings.density = 0.37;
    settings.densityMask[21] = 0.23;
    settings.nodePositions[4] = {0.83, 0.17};
    const auto root = std::filesystem::temp_directory_path() / "nova-f6-t07-procedural";
    std::error_code ignored; std::filesystem::remove_all(root, ignored);
    std::string error;
    if (!saveScatterSettings(root, settings, error)) { std::cerr << error << '\n'; return 4; }
    settings.seed += 1;
    if (!saveScatterSettings(root, settings, error)) { std::cerr << error << '\n'; return 4; }
    const auto reopened = loadScatterSettings(root, error);
    if (!error.empty() || reopened.seed != settings.seed || reopened.count != settings.count || reopened.extentZ != settings.extentZ ||
        !reopened.useOffsetNode || !reopened.useDensityNode || !reopened.useSpacingNode || reopened.minSpacing != settings.minSpacing || reopened.density != settings.density ||
        reopened.offsetX != settings.offsetX || reopened.offsetZ != settings.offsetZ ||
        reopened.nodePositions[4].x != 0.83 || reopened.nodePositions[4].y != 0.17 || reopened.densityMask[21] != 0.23) return 5;
    for (const bool spacingEnabled : {false, true}) for (const bool densityEnabled : {false, true}) for (const bool offsetEnabled : {false, true}) {
        settings.useSpacingNode = spacingEnabled; settings.useDensityNode = densityEnabled; settings.useOffsetNode = offsetEnabled;
        if (!saveScatterSettings(root, settings, error)) { std::cerr << error << '\n'; return 9; }
        const auto roundTrip = loadScatterSettings(root, error);
        if (!error.empty() || roundTrip.useSpacingNode != spacingEnabled || roundTrip.useDensityNode != densityEnabled || roundTrip.useOffsetNode != offsetEnabled) return 10;
    }
    const auto graphPath = root / ".nova/Procedural/ScatterGraph.json";
    nlohmann::json legacy;
    { std::ifstream in(graphPath); in >> legacy; }
    auto legacyV6 = legacy;
    legacyV6["version"] = 6;
    legacyV6.erase("use_spacing_node"); legacyV6.erase("minimum_spacing");
    legacyV6["node_positions"] = nlohmann::json::array({legacy["node_positions"][0], legacy["node_positions"][1],
        legacy["node_positions"][3], legacy["node_positions"][4], legacy["node_positions"][5]});
    legacyV6["connections"] = nlohmann::json::array({nlohmann::json::array({"scatter", "density"}),
        nlohmann::json::array({"density", "offset"}), nlohmann::json::array({"offset", "output"})});
    { std::ofstream out(graphPath, std::ios::trunc); out << legacyV6.dump(2); }
    const auto migratedV6 = loadScatterSettings(root, error);
    if (!error.empty() || migratedV6.useSpacingNode || !migratedV6.useDensityNode || !migratedV6.useOffsetNode || migratedV6.densityMask[21] != 0.23) return 27;
    auto legacyV5 = legacy;
    legacyV5["version"] = 5;
    legacyV5.erase("density_mask");
    legacyV5.erase("use_spacing_node"); legacyV5.erase("minimum_spacing");
    legacyV5["node_positions"] = legacyV6["node_positions"];
    legacyV5["connections"] = legacyV6["connections"];
    { std::ofstream out(graphPath, std::ios::trunc); out << legacyV5.dump(2); }
    const auto migratedV5 = loadScatterSettings(root, error);
    if (!error.empty() || migratedV5.useSpacingNode || !migratedV5.useDensityNode || !migratedV5.useOffsetNode || migratedV5.densityMask[21] != 1.0) return 19;
    legacy["version"] = 4;
    legacy.erase("use_density_node"); legacy.erase("density"); legacy.erase("density_mask");
    legacy.erase("use_spacing_node"); legacy.erase("minimum_spacing");
    legacy["use_offset_node"] = true;
    legacy["node_positions"] = nlohmann::json::array({legacy["node_positions"][0], legacy["node_positions"][1],
        legacy["node_positions"][4], legacy["node_positions"][5]});
    legacy["connections"] = nlohmann::json::array({nlohmann::json::array({"scatter", "offset"}), nlohmann::json::array({"offset", "output"})});
    { std::ofstream out(graphPath, std::ios::trunc); out << legacy.dump(2); }
    const auto migrated = loadScatterSettings(root, error);
    if (!error.empty() || migrated.useSpacingNode || migrated.useDensityNode || !migrated.useOffsetNode || migrated.nodePositions[4].x != settings.nodePositions[4].x ||
        migrated.densityMask[21] != 1.0) return 15;
    std::filesystem::remove_all(root, ignored);
    std::cout << "Scatter procedural determinístico, limites e persistência passaram.\n";
    return 0;
}
