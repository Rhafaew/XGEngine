#pragma once
#include "raylib.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>
namespace engine {
// Wall clock, CPU submission and present/wait are deliberately separate.
struct FrameSample {
  double wallMs = 0, updateMs = 0, drawMs = 0, presentMs = 0;
};
struct FrameSummary {
  std::size_t count = 0;
  double averageMs = 0, p95Ms = 0, maximumMs = 0, updateMs = 0, drawMs = 0,
         presentMs = 0;
};
class FrameHistory {
public:
  static constexpr std::size_t capacity = 300;
  void record(FrameSample sample);
  void clear();
  bool paused = false;
  std::vector<FrameSample> samples() const;
  FrameSummary summary() const;
  void exportCsv(const std::filesystem::path &file) const;

private:
  std::array<FrameSample, capacity> data_{};
  std::size_t next_ = 0, count_ = 0;
};
// Process resident memory, not VRAM. Zero means unavailable on this platform.
std::uint64_t residentMemoryBytes();
class ViewFrustum {
public:
  explicit ViewFrustum(Matrix viewProjection);
  bool intersects(BoundingBox bounds) const;

private:
  std::array<Vector4, 6> planes_;
};
} // namespace engine
