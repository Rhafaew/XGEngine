// Compile the production backend in this isolated probe. Only the two OS entry
// points are intercepted, to add a native dialog hook; both still call Win32.
// No chooser result is mocked. This test never operates another process's UI.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <atomic>
#include <chrono>
#include <thread>

#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
// clang-format off: SDK include dependency.
#include <windows.h>
#include <commdlg.h>
#include <dlgs.h>
// clang-format on
namespace {
struct Probe {
  std::filesystem::path selected, folder;
  std::wstring filename, extension, title, filter;
  bool opened = false, select = false, validRequest = false;
};
Probe *probe = nullptr;
UINT_PTR CALLBACK dialogHook(HWND window, UINT message, WPARAM,
                             LPARAM parameter) {
  if (message == WM_NOTIFY &&
      reinterpret_cast<OFNOTIFYW *>(parameter)->hdr.code == CDN_INITDONE) {
    probe->opened = true;
    // Shell folder/filename population continues after CDN_INITDONE.
    SetTimer(window, 1, 250, nullptr);
  }
  if(message==WM_TIMER) {
    KillTimer(window,1);
    const auto parent = GetParent(window);
    if (probe->select) {
      PostMessageW(parent, WM_COMMAND, IDOK, 0);
    } else
      PostMessageW(parent, WM_COMMAND, IDCANCEL, 0);
  }
  return 0;
}
BOOL invoke(OPENFILENAMEW *dialog, bool save) {
  probe->filename = dialog->lpstrFile;
  probe->folder = dialog->lpstrInitialDir ? dialog->lpstrInitialDir : L"";
  probe->extension = dialog->lpstrDefExt ? dialog->lpstrDefExt : L"";
  probe->title = dialog->lpstrTitle ? dialog->lpstrTitle : L"";
  const auto pattern =
      dialog->lpstrFilter + std::wcslen(dialog->lpstrFilter) + 1;
  probe->filter = pattern;
  probe->validRequest =
      probe->filename.find_first_of(L"/\\") == std::wstring::npos &&
      probe->folder.wstring().find(L'/') == std::wstring::npos &&
      (probe->folder.empty() || std::filesystem::is_directory(probe->folder)) &&
      (dialog->Flags & OFN_NOCHANGEDIR) != 0;
  // Script the user's filename choice before opening the real dialog, after
  // capturing/validating the production request. The OS still resolves and
  // validates the selection; no return value is substituted.
  if (probe->select && !probe->selected.empty()) {
    auto selected = probe->selected;
    if (save && probe->filename == L"Nova cena")
      selected.replace_extension();
    const auto text = selected.make_preferred().wstring();
    std::copy(text.begin(), text.end(), dialog->lpstrFile);
    dialog->lpstrFile[text.size()] = 0;
  }
  dialog->Flags |= OFN_EXPLORER | OFN_ENABLEHOOK | OFN_DONTADDTORECENT;
  dialog->lpfnHook = dialogHook;
  std::atomic<bool> done{false};
  const auto dialogThread = GetCurrentThreadId();
  std::thread watchdog([&] {
    for (int i = 0; i < 30 && !done.load(); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!done.load())
      EnumThreadWindows(
          dialogThread,
          [](HWND window, LPARAM) -> BOOL {
            wchar_t name[64]{};
            GetClassNameW(window, name, 64);
            if (std::wstring(name) == L"#32770") {
              PostMessageW(window, WM_COMMAND, IDCANCEL, 0);
              PostMessageW(window, WM_CLOSE, 0, 0);
            }
            return TRUE;
          },
          0);
  });
  const auto result =
      save ? ::GetSaveFileNameW(dialog) : ::GetOpenFileNameW(dialog);
  done = true;
  watchdog.join();
  return result;
}
BOOL WINAPI openDialog(OPENFILENAMEW *dialog) { return invoke(dialog, false); }
BOOL WINAPI saveDialog(OPENFILENAMEW *dialog) { return invoke(dialog, true); }
void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}
} // namespace
#define GetOpenFileNameW openDialog
#define GetSaveFileNameW saveDialog
#include "../src/editor/NativeFileDialog.cpp"
#undef GetOpenFileNameW
#undef GetSaveFileNameW
namespace fs = std::filesystem;
int main() {
  const auto root =
      fs::path(__FILE__).parent_path().parent_path() / ".cache" /
      ("engine-native-dialog-" + std::to_string(GetCurrentProcessId()));
  require(!fs::exists(root), "Pasta de ensaio ja existe.");
  fs::create_directories(root);
  const auto cwd = fs::current_path();
  struct Case {
    const char *name;
    editor::FileKind kind;
    bool save = false, accept = false;
    fs::path initial, target;
    std::wstring extension, filter;
  };
  const auto unicode = root / fs::u8path("Ação e espaços");
  fs::create_directories(unicode);
  for (const auto *name : {"Humano.character.glb", "Textura.png",
                           "Cena.scene.json", "Projeto.engine.json"})
    std::ofstream(unicode / name) << "native dialog fixture; content is "
                                     "validated by separate import tests";
  fs::create_directories(root / "Existing/Characters");
  fs::create_directories(root / "Existing/Textures");
  const std::vector<Case> cases{
      {"personagem pasta ausente com separadores mistos",
       editor::FileKind::Character,
       false,
       false,
       root / "Assets/Characters",
       {},
       L"glb",
       L"*.glb"},
      {"textura pasta ausente com separadores mistos",
       editor::FileKind::Texture,
       false,
       false,
       root / "Assets/Textures",
       {},
       L"png",
       L"*.png"},
      {"personagem pasta existente",
       editor::FileKind::Character,
       false,
       false,
       root / "Existing/Characters",
       {},
       L"glb",
       L"*.glb"},
      {"textura pasta existente",
       editor::FileKind::Texture,
       false,
       false,
       root / "Existing/Textures",
       {},
       L"png",
       L"*.png"},
      {"selecionar GLB real no dialogo nativo", editor::FileKind::Character,
       false, true, root / "Assets/Characters",
       unicode / "Humano.character.glb", L"glb", L"*.glb"},
      {"selecionar PNG real no dialogo nativo", editor::FileKind::Texture,
       false, true, root / "Assets/Textures", unicode / "Textura.png", L"png",
       L"*.png"},
      {"abrir cena Unicode", editor::FileKind::Scene, false, true,
       unicode / "Cena.scene.json", unicode / "Cena.scene.json", L"json",
       L"*.json;*.glb"},
      {"abrir projeto Unicode", editor::FileKind::Project, false, true,
       unicode / "Projeto.engine.json", unicode / "Projeto.engine.json",
       L"json", L"*.engine.json"},
      {"salvar relatorio Unicode", editor::FileKind::HealthReport, true, true,
       unicode / "Verificacao", unicode / "Verificacao.txt", L"txt", L"*.txt"},
      {"nova pasta de copia atualizada", editor::FileKind::ProjectCopy, true, true,
       unicode / "Projeto-atualizado", unicode / "Projeto-atualizado", L"", L"*.*"},
      {"salvar CSV Unicode com extensao automatica", editor::FileKind::PerformanceCsv, true,
       true, unicode / "Medidas", unicode / "Medidas.csv", L"csv", L"*.csv"},
      {"cancelar CSV preserva pasta", editor::FileKind::PerformanceCsv, true,
       false, root / "Missing/Measures", {}, L"csv", L"*.csv"},
      {"salvar cena com extensao automatica", editor::FileKind::Scene, true,
       true, unicode / "Nova cena", unicode / "Nova cena.json", L"json",
       L"*.json"},
      {"exportar nome sem extensao", editor::FileKind::ExportFolder, true, true,
       unicode / "MeuJogo-Windows", unicode / "MeuJogo-Windows", L"", L"*.*"},
      {"cancelar novo projeto",
       editor::FileKind::Project,
       true,
       false,
       unicode / "Novo.engine.json",
       {},
       L"json",
       L"*.engine.json"},
      {"modelo com nome sugerido",
       editor::FileKind::Model,
       false,
       false,
       unicode / "modelo.glb",
       {},
       L"glb",
       L"*.glb"},
      {"som sem pasta inicial",
       editor::FileKind::Sound,
       false,
       false,
       {},
       {},
       L"wav",
       L"*.wav"},
      {"pasta profunda ausente nao e criada",
       editor::FileKind::Texture,
       false,
       false,
       root / "Absent/Deep/Textures",
       {},
       L"png",
       L"*.png"}};
  int failed = 0;
  for (const auto &test : cases)
    try {
      Probe state;
      state.select = test.accept;
      state.selected = test.target;
      probe = &state;
      const auto result =
          editor::chooseFile(test.save, test.initial, test.kind);
      require(state.opened, "O dialogo nativo nao abriu.");
      require(state.validRequest,
              "Pasta e nome de arquivo nao foram separados/normalizados.");
      require(state.extension == test.extension && state.filter == test.filter,
              "Filtro/extensao incorretos.");
      if(test.accept && result.lexically_normal()!=test.target.lexically_normal())
        std::cerr<<"actual="<<result.u8string()<<" expected="<<test.target.u8string()<<'\n';
      require(test.accept
                  ? result.lexically_normal() == test.target.lexically_normal()
                  : result.empty(),
              "Selecao/cancelamento incorreto.");
      require(fs::current_path() == cwd,
              "Seletor alterou o diretorio do processo.");
      if (test.save && test.accept)
        require(!fs::exists(test.target),
                "Seletor criou um arquivo sem salvar conteudo.");
      std::cout << "[OK] " << test.name << '\n';
    } catch (const std::exception &e) {
      ++failed;
      std::cerr << "[FALHOU] " << test.name << ": " << e.what() << '\n';
    }
  require(!fs::exists(root / "Assets") && !fs::exists(root / "Absent"),
          "Abrir seletor criou pastas de importacao.");
  std::cout << cases.size() - failed << '/' << cases.size()
            << " verificacoes de dialogos nativos passaram.\n";
  require(root.parent_path() == fs::path(__FILE__).parent_path().parent_path()/".cache" &&
              root.filename().u8string().rfind("engine-native-dialog-", 0) == 0,
          "Pasta de ensaio invalida.");
  fs::remove_all(root);
  return failed ? 1 : 0;
}
