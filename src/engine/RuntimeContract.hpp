#pragma once
#include <array>
#include <filesystem>
namespace engine {
inline constexpr const char *engineVersion = FIRST_ENGINE_VERSION;
inline constexpr std::array<const char *, 6> runtimeLicenses{
    "Jolt-MIT.txt", "miniaudio.txt", "json-MIT.txt", "raylib.txt",
    "Mixamo-personagem.md", "Demo-audio.md"};
std::filesystem::path runtimeContractPath(const std::filesystem::path &runtime);
// Compatibility/integrity contract, not a code-signing/authenticity mechanism.
void validateRuntimeContract(const std::filesystem::path &runtime);
} // namespace engine
