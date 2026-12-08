#include "engine_next/editor/ShaderCompiler.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <fstream>
#include <sstream>

namespace nova::editor {
namespace {
bool compileStage(const std::filesystem::path& compiler, const std::filesystem::path& source,
                 const std::filesystem::path& output, const char* profile, const char* entry,
                 bool spirv, std::string& diagnostics, std::string& error) {
    std::vector<std::string> storage{compiler.string(), "-T", profile, "-E", entry, "-Fo", output.string()};
    if (spirv) {
        storage.push_back("-spirv");
        storage.push_back("-fspv-target-env=vulkan1.0");
        storage.push_back("-fvk-use-dx-layout");
    }
    storage.push_back(source.string());
    std::vector<const char*> arguments;
    arguments.reserve(storage.size() + 1);
    for (const auto& arg : storage) arguments.push_back(arg.c_str());
    arguments.push_back(nullptr);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    if (!properties || !SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP) ||
        !SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true)) {
        if (properties) SDL_DestroyProperties(properties);
        error = std::string("Não foi possível configurar a captura do compilador: ") + SDL_GetError();
        return false;
    }
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!process) {
        error = std::string("Não foi possível iniciar o compilador HLSL: ") + SDL_GetError();
        return false;
    }
    int exitCode = -1;
    size_t outputSize = 0;
    SDL_ClearError();
    void* rawOutput = SDL_ReadProcess(process, &outputSize, &exitCode);
    if (rawOutput && outputSize) diagnostics.append(static_cast<const char*>(rawOutput), outputSize);
    SDL_free(rawOutput);
    SDL_DestroyProcess(process);
    if (!rawOutput && exitCode < 0) {
        error = std::string("Falha ao ler o diagnóstico do compilador: ") + SDL_GetError();
        return false;
    }
    if (exitCode != 0) {
        std::ostringstream message;
        message << "DXC retornou código " << exitCode << " ao compilar " << entry << (spirv ? " (SPIR-V)." : " (DXIL).");
        error = message.str();
        return false;
    }
    return true;
}
}

ShaderCompileResult compileHlslForSdlGpu(const std::filesystem::path& compiler,
                                         const std::filesystem::path& source,
                                         const std::filesystem::path& outputDirectory) {
    ShaderCompileResult result;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(source, ec)) {
        result.error = "Arquivo HLSL não encontrado: " + source.string();
        return result;
    }
    ec.clear();
    std::filesystem::create_directories(outputDirectory, ec);
    if (ec) { result.error = "Não foi possível criar a pasta de saída dos shaders: " + ec.message(); return result; }
    ec.clear();
    if (!std::filesystem::is_regular_file(compiler, ec)) {
        result.error = "Compilador DXC não encontrado. Configure o caminho completo para dxc.exe.";
        return result;
    }
    struct Stage { const char* entry; const char* profile; };
    constexpr std::array<Stage, 2> stages{{{"VSMain", "vs_6_0"}, {"PSMain", "ps_6_0"}}};
    for (const auto& stage : stages) {
        for (const bool spirv : {false, true}) {
            const auto output = outputDirectory / (std::string(stage.entry) + (spirv ? ".spv" : ".dxil"));
            if (!compileStage(compiler, source, output, stage.profile, stage.entry, spirv,
                              result.diagnostics, result.error)) return result;
            result.outputs.push_back(output);
        }
    }
    if (result.diagnostics.empty()) result.diagnostics = "DXC compilou VSMain e PSMain para DXIL e SPIR-V sem avisos.\n";
    return result;
}

} // namespace nova::editor
