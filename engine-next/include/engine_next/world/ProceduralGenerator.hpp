#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <filesystem>
#include <string>
#include <vector>
#include "engine_next/world/WorldDocument.hpp"

namespace nova::world {

// Normalized top-left coordinate in the graph canvas. Layout is editor metadata,
// deliberately excluded from ScatterSettings equality (which tracks evaluation inputs).
struct GraphNodePosition { double x{}, y{0.4}; };
inline constexpr std::size_t scatterDensityMaskSide = 16;
inline constexpr std::size_t scatterDensityMaskCellCount = scatterDensityMaskSide * scatterDensityMaskSide;

struct ScatterSettings {
    std::string graphId{"scatter-main"};
    std::uint64_t seed{1};
    std::uint32_t count{32};
    double extentX{10.0};
    double extentZ{10.0};
    double minScale{0.75};
    double maxScale{1.25};
    bool useSpacingNode{};
    double minSpacing{1.0};
    bool useDensityNode{};
    double density{0.5};
    std::array<double, scatterDensityMaskCellCount> densityMask = [] {
        std::array<double, scatterDensityMaskCellCount> values{};
        values.fill(1.0);
        return values;
    }();
    bool useOffsetNode{};
    double offsetX{};
    double offsetZ{};
    std::array<GraphNodePosition, 6> nodePositions{{{0.02,0.42},{0.20,0.42},{0.38,0.42},{0.56,0.42},{0.74,0.42},{0.92,0.42}}};
    bool operator==(const ScatterSettings& other) const {
        return graphId == other.graphId && seed == other.seed && count == other.count && extentX == other.extentX &&
            extentZ == other.extentZ && minScale == other.minScale && maxScale == other.maxScale &&
            useSpacingNode == other.useSpacingNode && minSpacing == other.minSpacing && useDensityNode == other.useDensityNode &&
            density == other.density && useOffsetNode == other.useOffsetNode &&
            densityMask == other.densityMask && offsetX == other.offsetX && offsetZ == other.offsetZ;
    }
};
struct ScatterPoint { double x{}, z{}, scale{1.0}; };
struct ScatterResult {
    std::vector<ScatterPoint> points;
    std::string error;
    explicit operator bool() const noexcept { return error.empty(); }
};
ScatterResult evaluateScatter(const ScatterSettings& settings);
double sampleDensityMask(const ScatterSettings& settings, double worldX, double worldZ);
bool paintDensityMask(ScatterSettings& settings, double centerCellX, double centerCellZ,
                      double radiusCells, double value, double softness);
std::vector<EntityId> replaceScatterOutput(WorldDocument& world, const ScatterSettings& settings,
                                          const ScatterResult& result);
ScatterSettings loadScatterSettings(const std::filesystem::path& projectRoot, std::string& error);
bool saveScatterSettings(const std::filesystem::path& projectRoot, const ScatterSettings& settings, std::string& error);

} // namespace nova::world
