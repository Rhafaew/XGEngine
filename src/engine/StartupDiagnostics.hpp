#pragma once
#include <filesystem>
#include <string>
namespace engine {
std::filesystem::path
reportStartupFailure(const std::string &message, bool display,
                     const std::filesystem::path &logRoot = {}) noexcept;
}
