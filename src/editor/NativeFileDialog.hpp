#pragma once
#include <filesystem>
namespace editor {
enum class FileKind {
  Scene,
  Project,
  ExportFolder,
  Model,
  Texture,
  Character,
  Sound,
  EngineSource,
  PerformanceCsv,
  HealthReport,
  ProjectCopy
};
std::filesystem::path chooseFile(bool save,
                                 const std::filesystem::path &initial = {},
                                 FileKind kind = FileKind::Scene);
} // namespace editor
