#include "engine/DistributionBranding.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneMaterials.hpp"
#include <algorithm>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOUSER
#define NOGDI
#include <windows.h>
#endif
namespace engine {
namespace {
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
#ifdef _WIN32
struct ResourceData {
  std::vector<unsigned char> data;
  void word(unsigned n) {
    data.push_back(n & 255);
    data.push_back((n >> 8) & 255);
  }
  void dword(unsigned n) {
    word(n & 65535);
    word(n >> 16);
  }
  void align() {
    while (data.size() % 4)
      data.push_back(0);
  }
  void text(const std::wstring &s) {
    for (auto c : s)
      word(c);
    word(0);
  }
  void block(const std::wstring &key, unsigned valueSize, unsigned type,
             const std::function<void()> &body) {
    align();
    const auto begin = data.size();
    word(0);
    word(valueSize);
    word(type);
    text(key);
    align();
    body();
    const auto size = data.size() - begin;
    check(size <= 65535, "Metadados do executavel muito grandes.");
    data[begin] = size & 255;
    data[begin + 1] = (size >> 8) & 255;
  }
};
std::vector<unsigned char> versionResource(const std::string &title,
                                           const std::string &version) {
  const auto wideTitle = std::filesystem::u8path(title).wstring(),
             wideVersion = std::filesystem::u8path(version).wstring();
  unsigned numbers[4]{};
  std::size_t p = 0;
  for (auto &number : numbers) {
    while (p < version.size() && version[p] >= '0' && version[p] <= '9') {
      number = std::min(65535u, number * 10 + unsigned(version[p++] - '0'));
    }
    if (p >= version.size() || version[p++] != '.')
      break;
  }
  ResourceData r;
  r.block(L"VS_VERSION_INFO", 52, 0, [&] {
    for (auto value :
         {0xFEEF04BDu, 0x00010000u, (numbers[0] << 16) | numbers[1],
          (numbers[2] << 16) | numbers[3], (numbers[0] << 16) | numbers[1],
          (numbers[2] << 16) | numbers[3], 0x3fu, 0u, 0x00040004u, 1u, 0u, 0u,
          0u})
      r.dword(value);
    r.block(L"StringFileInfo", 0, 1, [&] {
      r.block(L"040904b0", 0, 1, [&] {
        const auto string = [&](const wchar_t *key, const std::wstring &value) {
          r.block(key, unsigned(value.size() + 1), 1, [&] { r.text(value); });
        };
        string(L"FileDescription", wideTitle);
        string(L"ProductName", wideTitle);
        string(L"FileVersion", wideVersion);
        string(L"ProductVersion", wideVersion);
        string(L"OriginalFilename", L"Jogar.exe");
      });
    });
    r.block(L"VarFileInfo", 0, 1, [&] {
      r.block(L"Translation", 4, 0, [&] {
        r.word(0x0409);
        r.word(1200);
      });
    });
  });
  return r.data;
}
#endif
} // namespace
void brandDistribution(const std::filesystem::path &executable,
                       const std::string &title, const std::string &version,
                       const std::filesystem::path &icon) {
  ensureNativeFileAccess();
  std::vector<unsigned char> png;
  if (!icon.empty()) {
    validateTexturePng(icon);
    Image image = LoadImage(icon.u8string().c_str());
    check(IsImageValid(image), "Icone PNG nao pode ser decodificado.");
    struct Cleanup {
      Image &image;
      ~Cleanup() { UnloadImage(image); }
    } cleanup{image};
    check(image.width == image.height,
          "O icone precisa ser quadrado (PNG, ate 4096 pixels).");
    ImageResize(&image, 256, 256);
    int size = 0;
    auto *bytes = ExportImageToMemory(image, ".png", &size);
    check(bytes && size > 0, "Falha ao converter icone.");
    png.assign(bytes, bytes + size);
    MemFree(bytes);
    const auto file = executable.parent_path() / "Data/game-icon.png";
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char *>(png.data()),
              std::streamsize(png.size()));
    out.close();
    check(bool(out), "Falha ao copiar icone do jogo.");
  }
#ifdef _WIN32
  const auto resourceId = [](unsigned id) {
    return reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(id));
  };
  auto info = versionResource(title, version);
  HANDLE update = BeginUpdateResourceW(executable.c_str(), FALSE);
  check(update != nullptr,
        "Nao foi possivel preparar icone/metadados do executavel.");
  bool ok = UpdateResourceW(update, resourceId(16), resourceId(1), 0x0409,
                            info.data(), DWORD(info.size())) != 0;
  if (!png.empty()) {
    ResourceData group;
    group.word(0);
    group.word(1);
    group.word(1);
    group.word(0);
    group.word(0);
    group.word(1);
    group.word(32);
    group.dword(unsigned(png.size()));
    group.word(1);
    ok = ok && UpdateResourceW(update, resourceId(3), resourceId(1), 0,
                               png.data(), DWORD(png.size())) != 0;
    ok =
        ok && UpdateResourceW(update, resourceId(14), resourceId(1), 0,
                              group.data.data(), DWORD(group.data.size())) != 0;
  }
  if (!ok) {
    EndUpdateResourceW(update, TRUE);
    throw std::runtime_error("Falha ao gravar icone/metadados Windows.");
  }
  check(EndUpdateResourceW(update, FALSE) != 0,
        "Falha ao concluir metadados Windows.");
#else
  (void)title;
  (void)version;
#endif
  const auto contract = runtimeContractPath(executable);
  nlohmann::json j;
  std::ifstream(contract) >> j;
  j["sha256"] = modelFileHash(executable);
  std::ofstream out(contract, std::ios::binary);
  out << j.dump(2) << '\n';
  out.close();
  check(bool(out), "Falha ao atualizar contrato do jogo personalizado.");
}
} // namespace engine
