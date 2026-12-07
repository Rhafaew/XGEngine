#include "engine/NativeFiles.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <thread>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOUSER
#define NOGDI
#include <windows.h>
namespace fs = std::filesystem;
int main(int argc, char **argv) {
  const auto args = engine::applicationArguments(argc, argv);
  const auto exe = engine::applicationFile();
  if (exe.filename() == "cmake.exe") {
    nlohmann::json j;
    std::ifstream(fs::current_path() / "fixture.json") >> j;
    const bool build = args.size() > 1 && args[1] == "--build";
    std::cout << (build ? "[1/1] Compilando fixture\n"
                        : "Configurando fixture\n")
              << std::flush;
    std::this_thread::sleep_for(std::chrono::milliseconds(j.value("delay", 0)));
    const int result = j.value(build ? "build_exit" : "configure_exit", 0);
    if (result) {
      std::cerr << "erro proposital fixture\n";
      return result;
    }
    if (build) {
      const auto source = fs::u8path(j.at("runtime").get<std::string>());
      const auto folder = fs::u8path(args.at(2)) / "bin";
      fs::create_directories(folder);
      fs::copy_file(source, folder / "game_runtime.exe",
                    fs::copy_options::overwrite_existing);
      fs::copy_file(fs::path(source.wstring() + L".manifest.json"),
                    folder / "game_runtime.exe.manifest.json",
                    fs::copy_options::overwrite_existing);
      fs::copy(source.parent_path() / "Licenses", folder / "Licenses",
               fs::copy_options::recursive |
                   fs::copy_options::overwrite_existing);
    }
    return 0;
  }
  if (args.size() > 1 && args[1] == "--tree") {
    std::wstring command = L"\"" + exe.wstring() + L"\" --grandchild \"" +
                           fs::u8path(args.at(2)).wstring() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info))
      return 90;
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    std::cout << "tree-ready\n" << std::flush;
    std::this_thread::sleep_for(std::chrono::seconds(30));
    return 0;
  }
  if (args.size() > 1 && args[1] == "--grandchild") {
    std::ofstream(fs::u8path(args.at(2))) << GetCurrentProcessId();
    std::this_thread::sleep_for(std::chrono::seconds(30));
    return 0;
  }
  if (args.size() > 1 && args[1] == "--exit") {
    std::cerr << "stderr-fixture\n";
    return std::stoi(args.at(2));
  }
  wchar_t path[32768]{};
  GetEnvironmentVariableW(L"PATH", path, 32768);
  std::cout << nlohmann::json(
                   {{"arguments", args},
                    {"directory", fs::current_path().generic_u8string()},
                    {"path", fs::path(path).u8string()}})
                   .dump()
            << '\n';
}
