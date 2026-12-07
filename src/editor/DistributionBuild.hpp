#pragma once
#include "editor/EditorPersistence.hpp"
#include <atomic>
#include <mutex>
#include <thread>
namespace editor {
struct BuildSettings {
  std::filesystem::path engineRoot, icon;
  std::string configuration = "Release";
};
std::filesystem::path findEngineRoot(std::filesystem::path from);
std::filesystem::path buildSettingsFile(const std::filesystem::path &project);
BuildSettings loadBuildSettings(const std::filesystem::path &project);
void saveBuildSettings(const std::filesystem::path &project,
                       const BuildSettings &settings,
                       const FileRevision &expected);
std::filesystem::path importGameIcon(const std::filesystem::path &project,
                                     const std::filesystem::path &source);
std::filesystem::path lastBuiltRuntime(const std::filesystem::path &project);
struct BuildRequest {
  engine::ProjectDocument project;
  BuildSettings settings;
  bool compile = true;
  std::filesystem::path runtime, destination;
};
enum class BuildState { Idle, Running, Succeeded, Failed, Cancelled };
struct BuildSnapshot {
  BuildState state = BuildState::Idle;
  float progress = 0;
  std::string phase, log, error;
  std::filesystem::path logFile, runtime, destination;
};
class DistributionBuild {
public:
  ~DistributionBuild();
  void start(BuildRequest request);
  void cancel() { cancel_ = true; }
  BuildSnapshot snapshot() const;
  bool running() const;

private:
  mutable std::mutex mutex_;
  BuildSnapshot state_;
  std::atomic<bool> cancel_{false};
  std::thread worker_;
  void run(BuildRequest request);
  void progress(float value, const std::string &phase);
};
} // namespace editor
