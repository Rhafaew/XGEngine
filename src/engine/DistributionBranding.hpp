#pragma once
#include <filesystem>
#include <string>
namespace engine {
// CPU-only PNG validation/conversion, no graphics context. Writes an immutable
// 256px icon copy, PE icon/version resources and refreshes the package
// contract.
void brandDistribution(const std::filesystem::path &executable,
                       const std::string &title, const std::string &version,
                       const std::filesystem::path &icon);
} // namespace engine
