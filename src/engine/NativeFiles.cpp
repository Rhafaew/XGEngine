#include "engine/NativeFiles.hpp"
#include "raylib.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
extern "C" __declspec(dllimport) LPWSTR *WINAPI CommandLineToArgvW(LPCWSTR, int *);
#endif
namespace engine {
namespace {
unsigned char *binary(const char *name, int *count) noexcept {
  if (count)
    *count = 0;
  try {
    if (!name || !count)
      return nullptr;
    const auto path = std::filesystem::u8path(name);
    const auto size = std::filesystem::file_size(path);
    if (!size || size > 64 * 1024 * 1024)
      return nullptr;
    std::unique_ptr<unsigned char, decltype(&MemFree)> buffer(
        static_cast<unsigned char *>(MemAlloc(unsigned(size))), MemFree);
    auto *bytes = buffer.get();
    if (!bytes)
      return nullptr;
    std::ifstream input(path, std::ios::binary);
    input.read(reinterpret_cast<char *>(bytes), std::streamsize(size));
    if (!input || input.peek() != std::char_traits<char>::eof()) {
      return nullptr;
    }
    *count = int(size);
    return buffer.release();
  } catch (...) {
    return nullptr;
  }
}
char *text(const char *name) noexcept {
  int size = 0;
  auto *bytes = binary(name, &size);
  if (!bytes)
    return nullptr;
  auto *out = static_cast<char *>(MemAlloc(unsigned(size + 1)));
  if (out) {
    for (int i = 0; i < size; ++i)
      out[i] = char(bytes[i]);
    out[size] = 0;
  }
  MemFree(bytes);
  return out;
}
} // namespace
std::filesystem::path applicationFile() {
#ifdef _WIN32
  std::vector<wchar_t> path(32768);
  const auto size =
      GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
  if (!size || size >= path.size())
    throw std::runtime_error("Nao foi possivel localizar o executavel.");
  return std::filesystem::path(std::wstring(path.data(), size));
#elif defined(__linux__)
  return std::filesystem::read_symlink("/proc/self/exe");
#else
  return std::filesystem::u8path(GetApplicationDirectory()) / "Editor.exe";
#endif
}
std::filesystem::path applicationDirectory() {
  return applicationFile().parent_path();
}
std::vector<std::string> applicationArguments(int argc, char **argv) {
  std::vector<std::string> result;
#ifdef _WIN32
  (void)argc;
  (void)argv;
  int count = 0;
  auto **wide = CommandLineToArgvW(GetCommandLineW(), &count);
  if (!wide)
    throw std::runtime_error("Nao foi possivel ler os argumentos do programa.");
  try {
    for (int i = 0; i < count; ++i)
      result.push_back(std::filesystem::path(wide[i]).u8string());
  } catch (...) {
    LocalFree(wide);
    throw;
  }
  LocalFree(wide);
#else
  for (int i = 0; i < argc; ++i)
    result.emplace_back(argv[i]);
#endif
  return result;
}
void ensureNativeFileAccess() {
  static std::once_flag installed;
  std::call_once(installed, [] {
    SetLoadFileDataCallback(binary);
    SetLoadFileTextCallback(text);
  });
}
} // namespace engine
