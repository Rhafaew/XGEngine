#include "engine/DocumentIO.hpp"
#include "engine/SceneDocument.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace engine {
namespace fs = std::filesystem;
std::string readDocumentText(const fs::path &file, std::size_t limit) {
  try {
    const auto size = fs::file_size(file);
    if (!size || size > limit)
      throw std::runtime_error(
          "Documento vazio ou maior que o limite permitido.");
    std::ifstream in(file, std::ios::binary);
    std::string text(std::size_t(size), '\0');
    in.read(text.data(), std::streamsize(size));
    if (!in || in.peek() != std::char_traits<char>::eof())
      throw std::runtime_error(
          "Documento mudou durante a leitura ou nao pode ser lido.");
    return text;
  } catch (const std::exception &e) {
    throw std::runtime_error(file.u8string() + ": " + e.what());
  }
}
void atomicWriteText(const fs::path &file, const std::string &text,
                     std::size_t limit) {
  if (text.size() > limit)
    throw std::runtime_error(
        "Documento excede o limite de gravacao; destino preservado.");
  const auto target = fs::absolute(file).lexically_normal();
  if (fs::is_symlink(target))
    throw std::runtime_error(
        "Destino de gravacao e um link; arquivo preservado.");
  fs::create_directories(target.parent_path());
  const auto temp = target.parent_path() /
                    fs::u8path(".engine-write-" + newSceneId() + ".tmp");
  bool owned = false;
  try {
#ifdef _WIN32
    HANDLE out =
        CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (out == INVALID_HANDLE_VALUE)
      throw std::runtime_error(
          "Nao foi possivel criar o temporario exclusivo.");
    owned = true;
    bool good = true;
    std::size_t offset = 0;
    while (good && offset < text.size()) {
      const auto bytes =
          DWORD(std::min<std::size_t>(text.size() - offset, 1024 * 1024));
      DWORD written = 0;
      good = WriteFile(out, text.data() + offset, bytes, &written, nullptr) &&
             written == bytes;
      offset += written;
    }
    if (good)
      good = FlushFileBuffers(out) != 0;
    if (!CloseHandle(out))
      good = false;
    if (!good)
      throw std::runtime_error("Falha ao gravar/confirmar o temporario.");
    if (!MoveFileExW(temp.c_str(), target.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
      throw std::runtime_error("Nao foi possivel substituir o destino. "
                               "Verifique permissoes e arquivos abertos.");
#else
    const int out =
        ::open(temp.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600);
    if (out < 0)
      throw std::runtime_error(
          "Nao foi possivel criar o temporario exclusivo.");
    owned = true;
    bool good = true;
    std::size_t offset = 0;
    while (offset < text.size()) {
      const auto n = ::write(out, text.data() + offset, text.size() - offset);
      if (n <= 0) {
        good = false;
        break;
      }
      offset += std::size_t(n);
    }
    if (good)
      good = ::fsync(out) == 0;
    if (::close(out))
      good = false;
    if (!good)
      throw std::runtime_error("Falha ao confirmar o temporario.");
    fs::rename(temp, target);
#endif
  } catch (const std::exception &e) {
    if (owned) {
      std::error_code ignored;
      fs::remove(temp, ignored);
    }
    throw std::runtime_error(target.u8string() + ": " + e.what() +
                             " Arquivo anterior preservado.");
  }
}
} // namespace engine
