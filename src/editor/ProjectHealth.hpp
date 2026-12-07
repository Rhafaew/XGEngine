#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
namespace editor {
enum class HealthLevel { Info, Warning, Error };
struct HealthIssue {
  HealthLevel level;
  std::string code;
  std::filesystem::path file;
  std::string detail;
};
struct HealthReport {
  std::filesystem::path project;
  std::size_t scenes = 0, prefabs = 0, resources = 0;
  std::vector<HealthIssue> issues;
  std::size_t count(HealthLevel) const;
  std::string text() const;
};
struct HealthControl {
  std::function<bool()> cancelled;
  std::function<void(float)> progress;
  void check() const;
};
void saveHealthReport(const HealthReport &, const std::filesystem::path &file);
// Read-only CPU checks. Does not load models/shaders or allocate GPU resources.
HealthReport checkProject(const std::filesystem::path &project,
                          const std::filesystem::path &runtime = {},
                          const HealthControl &control = {});
// A new sibling stage is verified then renamed to a new destination. Original
// project and progress identity are preserved; no .engine caches/saves are
// copied.
std::filesystem::path
copyUpdatedProject(const std::filesystem::path &project,
                   const std::filesystem::path &destination,
                   const HealthControl &control = {});
} // namespace editor
