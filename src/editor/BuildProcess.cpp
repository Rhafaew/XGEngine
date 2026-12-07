#include "editor/BuildProcess.hpp"
#include <algorithm>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace editor {
#ifdef _WIN32
namespace {
struct Handle {
  HANDLE value = nullptr;
  ~Handle() {
    if (value && value != INVALID_HANDLE_VALUE)
      CloseHandle(value);
  }
};
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(std::string(message) + " (Windows " +
                             std::to_string(GetLastError()) + ")");
}
std::wstring quote(const std::wstring &arg) {
  std::wstring result = L"\"";
  unsigned slashes = 0;
  for (auto c : arg) {
    if (c == L'\\') {
      ++slashes;
      continue;
    }
    result.append(slashes * (c == L'"' ? 2 : 1), L'\\');
    slashes = 0;
    if (c == L'"')
      result += L'\\';
    result += c;
  }
  result.append(slashes * 2, L'\\');
  return result + L'"';
}
} // namespace
#endif
ProcessResult
runBuildProcess(const std::vector<std::wstring> &arguments,
                const std::filesystem::path &directory,
                const std::filesystem::path &toolBin,
                const std::atomic<bool> &cancel,
                const std::function<void(const std::string &)> &output) {
#ifdef _WIN32
  if (arguments.empty())
    throw std::runtime_error("Comando de compilacao vazio.");
  if (cancel)
    return {0, true};
  std::wstring command;
  for (const auto &arg : arguments) {
    if (arg.find(L'\0') != std::wstring::npos)
      throw std::runtime_error("Argumento de processo invalido.");
    if (!command.empty())
      command += L' ';
    command += quote(arg);
  }
  if (command.size() >= 32767)
    throw std::runtime_error("Comando de compilacao muito longo.");
  SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
  Handle reader, writer, input, job, process, thread;
  require(CreatePipe(&reader.value, &writer.value, &security, 0),
          "Falha ao criar log do processo");
  require(SetHandleInformation(reader.value, HANDLE_FLAG_INHERIT, 0),
          "Falha ao proteger pipe");
  input.value =
      CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                  &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  require(input.value != INVALID_HANDLE_VALUE,
          "Falha ao criar entrada do processo");
  job.value = CreateJobObjectW(nullptr, nullptr);
  require(job.value != nullptr, "Falha ao criar grupo de compilacao");
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  require(SetInformationJobObject(job.value, JobObjectExtendedLimitInformation,
                                  &limits, sizeof(limits)),
          "Falha ao configurar grupo de compilacao");
  SIZE_T bytes = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
  std::vector<unsigned char> attributes(bytes);
  auto *list =
      reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
  require(InitializeProcThreadAttributeList(list, 1, 0, &bytes),
          "Falha ao preparar processo");
  struct Attributes {
    LPPROC_THREAD_ATTRIBUTE_LIST p;
    ~Attributes() { DeleteProcThreadAttributeList(p); }
  } cleanup{list};
  HANDLE inherited[]{writer.value, input.value};
  require(UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                    inherited, sizeof(inherited), nullptr,
                                    nullptr),
          "Falha ao isolar handles do processo");
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = writer.value;
  startup.StartupInfo.hStdInput = input.value;
  startup.lpAttributeList = list;
  // Child-only PATH, preserving every other environment entry (including =C:).
  const auto block = GetEnvironmentStringsW();
  require(block != nullptr, "Falha ao ler ambiente");
  std::vector<wchar_t> environment;
  bool hasPath = false;
  for (auto entry = block; *entry; entry += wcslen(entry) + 1) {
    std::wstring value(entry);
    if (_wcsnicmp(entry, L"PATH=", 5) == 0 && !toolBin.empty()) {
      value = L"PATH=" + toolBin.wstring() + L";" + value.substr(5);
      hasPath = true;
    }
    environment.insert(environment.end(), value.begin(), value.end());
    environment.push_back(0);
  }
  FreeEnvironmentStringsW(block);
  if (!hasPath && !toolBin.empty()) {
    const auto value = L"PATH=" + toolBin.wstring();
    environment.insert(environment.end(), value.begin(), value.end());
    environment.push_back(0);
  }
  environment.push_back(0);
  PROCESS_INFORMATION info{};
  require(CreateProcessW(
              arguments[0].c_str(), command.data(), nullptr, nullptr, TRUE,
              CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT |
                  EXTENDED_STARTUPINFO_PRESENT,
              environment.data(), directory.c_str(), &startup.StartupInfo,
              &info),
          "Nao foi possivel iniciar ferramenta");
  process.value = info.hProcess;
  thread.value = info.hThread;
  if (!AssignProcessToJobObject(job.value, process.value)) {
    TerminateProcess(process.value, 1);
    throw std::runtime_error(
        "Nao foi possivel isolar o compilador; processo encerrado.");
  }
  require(ResumeThread(thread.value) != DWORD(-1),
          "Falha ao iniciar compilador");
  CloseHandle(writer.value);
  writer.value = nullptr;
  ProcessResult result;
  try {
    bool exited = false;
    for (;;) {
      if (cancel && !result.cancelled) {
        result.cancelled = true;
        require(TerminateJobObject(job.value, 1223),
                "Falha ao cancelar compilacao");
      }
      DWORD available = 0;
      if (PeekNamedPipe(reader.value, nullptr, 0, nullptr, &available,
                        nullptr) &&
          available) {
        char buffer[8192];
        DWORD read = 0;
        if (ReadFile(reader.value, buffer,
                     std::min<DWORD>(available, sizeof(buffer)), &read,
                     nullptr) &&
            read)
          output(std::string(buffer, read));
        continue;
      }
      // The child may flush stderr between PeekNamedPipe and its exit signal.
      // Observe exit, then drain once more before finishing the log.
      if (exited)
        break;
      exited = WaitForSingleObject(process.value, 20) == WAIT_OBJECT_0;
      if (exited)
        TerminateJobObject(job.value, 0);
    }
    DWORD code = 0;
    require(GetExitCodeProcess(process.value, &code),
            "Falha ao obter resultado");
    result.exitCode = code;
  } catch (...) {
    TerminateJobObject(job.value, 1);
    WaitForSingleObject(process.value, 5000);
    throw;
  }
  return result;
#else
  (void)arguments;
  (void)directory;
  (void)toolBin;
  (void)cancel;
  (void)output;
  throw std::runtime_error("Compilacao pela interface disponivel no Windows.");
#endif
}
} // namespace editor
