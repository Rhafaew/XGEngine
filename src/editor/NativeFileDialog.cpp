#include "editor/NativeFileDialog.hpp"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
// clang-format off: the Windows SDK requires windows.h before commdlg.h.
#include <windows.h>
#include <commdlg.h>
#include <cderr.h>
// clang-format on
#endif
namespace editor {
namespace {
struct InitialLocation {
  std::filesystem::path folder, filename;
};
InitialLocation initialLocation(bool save,
                                const std::filesystem::path &initial) {
  if (initial.empty())
    return {};
  std::error_code error;
  auto path = std::filesystem::absolute(initial, error).lexically_normal();
  if (error)
    return {};
  InitialLocation result;
  const bool directory = std::filesystem::is_directory(path, error);
  if (directory || !path.has_filename() || (!save && !path.has_extension()))
    result.folder = path;
  else {
    result.folder = path.parent_path();
    result.filename = path.filename();
  }
  // Merely opening a selector must not create asset folders. Missing import
  // directories fall back to the nearest available parent, usually the project.
  while (!result.folder.empty()) {
    error.clear();
    if (std::filesystem::is_directory(result.folder, error))
      break;
    const auto parent = result.folder.parent_path();
    if (parent == result.folder) {
      result.folder.clear();
      break;
    }
    result.folder = parent;
  }
  result.folder.make_preferred();
  return result;
}
} // namespace
std::filesystem::path
chooseFile(bool save, const std::filesystem::path &initial, FileKind kind) {
#ifdef _WIN32
  const auto location = initialLocation(save, initial);
  const auto folder = location.folder.wstring(),
             name = location.filename.wstring();
  wchar_t path[32768]{};
  if (name.size() >= std::size(path))
    throw std::runtime_error(
        "O nome sugerido excede o limite do seletor de arquivos.");
  std::copy(name.begin(), name.end(), path);
  OPENFILENAMEW dialog{};
  dialog.lStructSize = sizeof(dialog);
  dialog.hwndOwner = GetActiveWindow();
  dialog.lpstrFile = path;
  dialog.nMaxFile = static_cast<DWORD>(std::size(path));
  dialog.lpstrInitialDir = folder.empty() ? nullptr : folder.c_str();
  dialog.nFilterIndex = 1;
  switch (kind) {
  case FileKind::HealthReport:
    dialog.lpstrFilter=L"Relatorio de verificacao (*.txt)\0*.txt\0\0";
    dialog.lpstrTitle=L"Salvar relatorio de verificacao do projeto";
    dialog.lpstrDefExt=L"txt";
    break;
  case FileKind::ProjectCopy:
    dialog.lpstrFilter=L"Nova pasta da copia atualizada\0*.*\0\0";
    dialog.lpstrTitle=L"Copia atualizada: digite o nome de uma NOVA pasta";
    break;
  case FileKind::PerformanceCsv:
    dialog.lpstrFilter = L"Desempenho CSV (*.csv)\0*.csv\0\0";
    dialog.lpstrTitle = L"Salvar amostras de desempenho";
    dialog.lpstrDefExt = L"csv";
    break;
  case FileKind::EngineSource:
    dialog.lpstrFilter = L"Codigo-fonte da engine (CMakeLists.txt)\0CMakeLists.txt\0\0";
    dialog.lpstrTitle = L"Localizar CMakeLists.txt na raiz da engine";
    break;
  case FileKind::Project:
    dialog.lpstrFilter =
        L"Projeto da engine (*.engine.json)\0*.engine.json\0\0";
    dialog.lpstrTitle =
        save ? L"Novo projeto: sera criada uma pasta com este nome"
             : L"Abrir projeto";
    dialog.lpstrDefExt = L"json";
    break;
  case FileKind::ExportFolder:
    dialog.lpstrFilter = L"Nova pasta do jogo (digite um nome)\0*.*\0\0";
    dialog.lpstrTitle = L"Exportar jogo: digite o nome de uma NOVA pasta";
    break;
  case FileKind::Model:
  case FileKind::Character:
    dialog.lpstrFilter = kind == FileKind::Model
                             ? L"Modelo GLB (*.glb)\0*.glb\0\0"
                             : L"Personagem GLB animado (*.glb)\0*.glb\0\0";
    dialog.lpstrTitle = kind == FileKind::Model
                            ? L"Importar modelo GLB para o projeto"
                            : L"Importar personagem GLB com clipes embutidos";
    dialog.lpstrDefExt = L"glb";
    break;
  case FileKind::Texture:
    dialog.lpstrFilter = L"Textura PNG (*.png)\0*.png\0\0";
    dialog.lpstrTitle = L"Importar textura-base PNG";
    dialog.lpstrDefExt = L"png";
    break;
  case FileKind::Sound:
    dialog.lpstrFilter = L"Som WAV PCM16 (*.wav)\0*.wav\0\0";
    dialog.lpstrTitle = L"Importar som WAV PCM16 (ate 30 segundos)";
    dialog.lpstrDefExt = L"wav";
    break;
  case FileKind::Scene:
    dialog.lpstrFilter =
        save ? L"Cena da engine (*.json)\0*.json\0\0"
             : L"Cenas e modelos (*.json;*.glb)\0*.json;*.glb\0\0";
    dialog.lpstrDefExt = L"json";
    break;
  }
  dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT |
                 (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST) |
                 OFN_PATHMUSTEXIST;
  const auto previousDirectory = std::filesystem::current_path();
  const bool selected =
      save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
  const auto error = selected ? 0 : CommDlgExtendedError();
  // OFN_NOCHANGEDIR alone is ineffective for GetOpenFileName on Windows.
  std::error_code restoreError;
  std::filesystem::current_path(previousDirectory, restoreError);
  if (restoreError)
    throw std::runtime_error(
        "Nao foi possivel restaurar a pasta de trabalho apos o seletor: " +
        restoreError.message());
  if (selected)
    return path;
  if (error == FNERR_INVALIDFILENAME)
    throw std::runtime_error(
        "O seletor recusou um nome ou caminho invalido (12290). "
        "Confira o nome e a disponibilidade da pasta.");
  if (error)
    throw std::runtime_error(
        "O seletor de arquivos do Windows falhou (codigo " +
        std::to_string(error) + "). Tente abrir o comando novamente.");
#else
  (void)save;
  (void)initial;
  (void)kind;
#endif
  return {};
}
} // namespace editor
