#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace engine {
// Install once before raylib file loaders. UTF-8 API paths become native paths;
// callbacks never propagate exceptions across the C boundary.
void ensureNativeFileAccess();
std::filesystem::path applicationFile();
std::filesystem::path applicationDirectory();
std::vector<std::string> applicationArguments(int argc, char **argv);
} // namespace engine
