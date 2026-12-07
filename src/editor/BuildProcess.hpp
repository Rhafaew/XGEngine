#pragma once
#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
namespace editor {
struct ProcessResult {
  unsigned exitCode = 0;
  bool cancelled = false;
};
// Direct argument-vector execution, no shell. Owns/kills only this child's job
// tree.
ProcessResult
runBuildProcess(const std::vector<std::wstring> &arguments,
                const std::filesystem::path &directory,
                const std::filesystem::path &toolBin,
                const std::atomic<bool> &cancel,
                const std::function<void(const std::string &)> &output);
} // namespace editor
