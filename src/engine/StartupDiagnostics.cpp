#include "engine/StartupDiagnostics.hpp"
#include <cstdlib>
#include <fstream>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace engine {
std::filesystem::path
reportStartupFailure(const std::string &message, bool display,
                     const std::filesystem::path &logRoot) noexcept {
  std::filesystem::path file;
  try {
    auto root = logRoot;
#ifdef _WIN32
    if (root.empty())
      if (const auto *profile = _wgetenv(L"LOCALAPPDATA"))
        root = std::filesystem::path(profile) / "FirstEngine/Logs";
#endif
    if (root.empty())
      root = std::filesystem::temp_directory_path() / "FirstEngine/Logs";
    std::filesystem::create_directories(root);
    file = root / "erro-runtime.txt";
    std::ofstream out(file, std::ios::binary);
    out << "Falha ao iniciar o jogo\n" << message << "\n";
    out.close();
    if (!out)
      file.clear();
  } catch (...) {
    file.clear();
  }
#ifdef _WIN32
  if (display)
    try {
      auto text = std::string("Nao foi possivel iniciar o jogo.\n\n") + message;
      if (!file.empty())
        text += "\n\nDiagnostico: " + file.u8string();
      const auto wide = std::filesystem::u8path(text).wstring();
      MessageBoxW(nullptr, wide.c_str(), L"First Engine - Falha ao iniciar",
                  MB_OK | MB_ICONERROR);
    } catch (...) {
      MessageBoxW(nullptr,
                  L"Falha ao iniciar o jogo. Confira os arquivos e o "
                  L"diagnostico no perfil do usuario.",
                  L"First Engine", MB_OK | MB_ICONERROR);
    }
#else
  (void)display;
#endif
  return file;
}
} // namespace engine
