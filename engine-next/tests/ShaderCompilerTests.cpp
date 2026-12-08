#include "engine_next/editor/ShaderCompiler.hpp"

#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <iostream>

namespace {
std::filesystem::path findCompiler() {
    if (const char* configured = std::getenv("NOVA_DXC_PATH"); configured && *configured) return configured;
    auto directory = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i) {
        const auto candidate = directory / ".tools" / "dxc-1.10.2611" / "bin" / "x64" / "dxc.exe";
        std::error_code ec;
        if (std::filesystem::is_regular_file(candidate, ec)) return candidate;
        if (directory == directory.root_path()) break;
        directory = directory.parent_path();
    }
    return {};
}
}

int main() {
    namespace fs = std::filesystem;
    const auto compiler = findCompiler();
    if (compiler.empty()) {
        std::cout << "DXC indisponível; ensaio de integração ignorado. Configure NOVA_DXC_PATH para executar.\n";
        return 77;
    }
    const auto root = fs::temp_directory_path() / "nova-f6-t06-shader-compiler";
    std::error_code ignored;
    fs::remove_all(root, ignored);
    fs::create_directories(root);
    const auto source = root / "Material.hlsl";
    {
        std::ofstream out(source, std::ios::binary);
        out << R"HLSL(
struct VertexInput { float3 position : TEXCOORD0; float3 normal : TEXCOORD1; };
struct VertexOutput { float4 position : SV_Position; float3 normal : TEXCOORD0; };
VertexOutput VSMain(VertexInput input) {
    VertexOutput output;
    output.position = float4(input.position, 1.0);
    output.normal = normalize(input.normal);
    return output;
}
float4 PSMain(VertexOutput input) : SV_Target0 {
    return float4(abs(normalize(input.normal)), 1.0);
}
)HLSL";
    }
    auto compiled = nova::editor::compileHlslForSdlGpu(compiler, source, root / "compiled");
    if (!compiled) { std::cerr << compiled.error << '\n' << compiled.diagnostics; fs::remove_all(root, ignored); return 1; }
    for (const auto& output : compiled.outputs) {
        std::error_code ec;
        if (!fs::is_regular_file(output, ec) || fs::file_size(output, ec) == 0) {
            std::cerr << "Saída compilada vazia ou ausente: " << output << '\n'; fs::remove_all(root, ignored); return 2;
        }
    }
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        out << "float4 PSMain( { syntax error";
    }
    const auto invalid = nova::editor::compileHlslForSdlGpu(compiler, source, root / "invalid");
    if (invalid || invalid.error.empty() || invalid.diagnostics.empty()) {
        std::cerr << "Shader HLSL inválido não gerou falha e diagnóstico do compilador.\n";
        fs::remove_all(root, ignored); return 3;
    }
    fs::remove_all(root, ignored);
    std::cout << "DXC compilou vertex/pixel para DXIL e SPIR-V e reportou erro HLSL inválido.\n";
    return 0;
}
