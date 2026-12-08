#include "engine_next/editor/ViewportCanvas.hpp"
#include "engine_next/editor/ShaderCompiler.hpp"
#include "engine_next/project/AssetCatalog.hpp"
#include "engine_next/project/ProjectStore.hpp"
#include "engine_next/world/MaterialLibrary.hpp"
#include "engine_next/world/ProceduralGenerator.hpp"
#include "engine_next/world/WorldDocument.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
std::string defaultProjectPath() {
    const char* profile = std::getenv("USERPROFILE");
    if (!profile) profile = std::getenv("HOME");
    const auto base = profile ? std::filesystem::path(profile) / "Documents" / "NovaProjects"
                              : std::filesystem::current_path() / "NovaProjects";
    return (base / "MeuProjetoNovaEngine").string();
}

struct EditorState {
    std::string projectPath = defaultProjectPath();
    std::string projectName = "Meu Projeto";
    std::string status = "Crie ou abra um projeto. O mundo novo começa vazio.";
    std::optional<nova::project::Project> project;
    std::optional<nova::world::WorldDocument> world;
    std::filesystem::path worldPath;
    std::optional<nova::world::EntityId> selectedEntity;
    nova::editor::TransformTool transformTool{nova::editor::TransformTool::Move};
    std::vector<std::string> undoHistory;
    std::vector<std::string> redoHistory;
    bool historyEditActive{};
    bool worldDirty{};
    std::string assetSourcePath;
    std::string assetFilter;
    std::string selectedAssetId;
    std::vector<nova::project::AssetRecord> assets;
    std::vector<nova::world::Material> materials;
    std::string selectedMaterialId;
    nova::world::WorldLighting lighting;
    nova::world::ScatterSettings scatterSettings;
    nova::world::ScatterSettings scatterCacheSettings;
    std::optional<nova::world::ScatterResult> scatterCache;
    double densityBrushValue{1.0};
    int densityBrushRadius{1};
    double densityBrushSoftness{};
    std::string shaderSource;
    std::string shaderPath;
    std::string shaderCompilerPath;
    std::string shaderDiagnostics;
    nova::editor::Viewport3DState viewport3d;
    nova::editor::Viewport2DState viewport2d;
    bool showProject{true};
    bool showAssets{true};
    bool showMaterials{true};
    bool showLighting{true};
    bool showShaders{true};
    bool showProcedural{true};
    bool showWorld{true};
    bool showProperties{true};
    bool showConsole{true};
    bool resetWorkspace{};
};

bool inputText(const char* label, std::string& value, std::size_t capacity);

constexpr const char* defaultShaderSource = R"HLSL(
struct VertexInput {
    float3 position : TEXCOORD0;
    float3 normal   : TEXCOORD1;
};

struct VertexOutput {
    float4 position : SV_Position;
    float3 normal   : TEXCOORD0;
};

VertexOutput VSMain(VertexInput input) {
    VertexOutput output;
    output.position = float4(input.position, 1.0);
    output.normal = normalize(input.normal);
    return output;
}

float4 PSMain(VertexOutput input) : SV_Target0 {
    float light = saturate(dot(normalize(input.normal), normalize(float3(0.4, 0.8, -0.3)))) * 0.8 + 0.2;
    return float4(float3(0.35, 0.48, 0.62) * light, 1.0);
}
)HLSL";

int resizeShaderInput(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag != ImGuiInputTextFlags_CallbackResize) return 0;
    auto* text = static_cast<std::string*>(data->UserData);
    text->resize(static_cast<std::size_t>(data->BufTextLen));
    data->Buf = text->data();
    return 0;
}

bool inputMultiline(const char* label, std::string& value, ImVec2 size) {
    return ImGui::InputTextMultiline(label, value.data(), value.capacity() + 1, size,
                                     ImGuiInputTextFlags_CallbackResize, resizeShaderInput, &value);
}

std::string findDefaultDxc() {
    if (const char* configured = std::getenv("NOVA_DXC_PATH"); configured && *configured) return configured;
    auto directory = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i) {
        const auto candidate = directory / ".tools" / "dxc-1.10.2611" / "bin" / "x64" / "dxc.exe";
        std::error_code ec;
        if (std::filesystem::is_regular_file(candidate, ec)) return candidate.string();
        if (directory == directory.root_path()) break;
        directory = directory.parent_path();
    }
    return "";
}

void beginWorldEdit(EditorState& state) {
    if (!state.world || state.historyEditActive) return;
    state.undoHistory.push_back(state.world->serialize());
    if (state.undoHistory.size() > 100) state.undoHistory.erase(state.undoHistory.begin());
    state.redoHistory.clear();
    state.historyEditActive = true;
    state.worldDirty = true;
}

void finishWorldEdit(EditorState& state) { state.historyEditActive = false; }

void restoreWorldSnapshot(EditorState& state, std::string snapshot) {
    auto restored = nova::world::WorldDocument::deserialize(snapshot);
    if (!restored) { state.status = "Não foi possível restaurar o histórico: " + restored.error; return; }
    state.world = std::move(*restored.world);
    if (state.selectedEntity && !state.world->findEntity(*state.selectedEntity)) state.selectedEntity.reset();
    state.worldDirty = true;
}

void undoWorld(EditorState& state) {
    if (!state.world || state.undoHistory.empty()) return;
    finishWorldEdit(state);
    state.redoHistory.push_back(state.world->serialize());
    auto previous = std::move(state.undoHistory.back());
    state.undoHistory.pop_back();
    restoreWorldSnapshot(state, std::move(previous));
    state.status = "Desfeito.";
}

void redoWorld(EditorState& state) {
    if (!state.world || state.redoHistory.empty()) return;
    finishWorldEdit(state);
    state.undoHistory.push_back(state.world->serialize());
    auto next = std::move(state.redoHistory.back());
    state.redoHistory.pop_back();
    restoreWorldSnapshot(state, std::move(next));
    state.status = "Refeito.";
}

void deleteSelectedEntity(EditorState& state) {
    if (!state.world || !state.selectedEntity) return;
    beginWorldEdit(state);
    state.world->removeEntity(*state.selectedEntity);
    finishWorldEdit(state);
    state.selectedEntity.reset();
    state.status = "Entidade excluída.";
}

void loadProject(EditorState& state) {
    const auto result = nova::project::openProject(state.projectPath);
    if (!result) { state.status = result.error; return; }
    const auto worldPath = result.project->root / result.project->startupWorld;
    auto world = nova::world::WorldDocument::load(worldPath);
    if (world) state.world = std::move(*world.world);
    else if (result.project->entityCount == 0) state.world = nova::world::WorldDocument{};
    else { state.status = world.error; return; }
    state.project = *result.project;
    state.worldPath = worldPath;
    state.projectPath = state.project->root.string();
    const auto assetResult = nova::project::listAssets(state.project->root);
    if (!assetResult) { state.status = "Projeto aberto, mas o catálogo de assets falhou: " + assetResult.error; return; }
    state.assets = assetResult.assets;
    const auto materialResult = nova::world::loadMaterials(state.project->root);
    if (!materialResult) { state.status = materialResult.error; return; }
    state.materials = materialResult.materials;
    const auto lightingResult = nova::world::loadLighting(worldPath);
    if (!lightingResult) { state.status = lightingResult.error; return; }
    state.lighting = lightingResult.lighting;
    std::string graphError;
    state.scatterSettings = nova::world::loadScatterSettings(state.project->root, graphError);
    if (!graphError.empty()) state.status = graphError;
    state.shaderPath = (state.project->root / ".nova" / "Shaders" / "MaterialPreview.hlsl").string();
    if (state.shaderCompilerPath.empty()) state.shaderCompilerPath = findDefaultDxc();
    {
        std::ifstream shaderFile(state.shaderPath, std::ios::binary);
        if (shaderFile) state.shaderSource.assign(std::istreambuf_iterator<char>(shaderFile), {});
        else state.shaderSource = defaultShaderSource;
    }
    state.shaderDiagnostics.clear();
    state.selectedAssetId.clear();
    state.selectedEntity.reset();
    state.undoHistory.clear(); state.redoHistory.clear(); state.worldDirty = false; state.historyEditActive = false;
    state.status = "Projeto aberto: " + state.project->name;
}

void refreshAssets(EditorState& state) {
    if (!state.project) return;
    const auto result = nova::project::listAssets(state.project->root);
    if (!result) { state.status = result.error; return; }
    state.assets = result.assets;
}

void saveWorld(EditorState& state) {
    if (!state.world || state.worldPath.empty()) { state.status = "Crie ou abra um projeto antes de salvar."; return; }
    std::string error;
    if (state.world->save(state.worldPath, error)) { state.status = "Mundo salvo."; state.worldDirty = false; }
    else state.status = error;
}

void drawMaterialPreview(const nova::world::Material& material, const nova::world::WorldLighting& lighting) {
    const float diameter = std::min(180.0f, std::max(100.0f, ImGui::GetContentRegionAvail().x));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float radius = diameter * 0.44f;
    const ImVec2 center{origin.x + diameter * 0.5f, origin.y + radius + 8.0f};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + diameter, origin.y + diameter}, IM_COL32(36, 40, 43, 255), 4.0f);
    const double az = lighting.sunAzimuth * 3.14159265358979323846 / 180.0;
    const double el = lighting.sunElevation * 3.14159265358979323846 / 180.0;
    const double lx = std::cos(el) * std::sin(az), ly = std::sin(el), lz = std::cos(el) * std::cos(az);
    const int cell = std::max(2, static_cast<int>(diameter / 48.0f));
    for (float py = -radius; py <= radius; py += static_cast<float>(cell)) {
        for (float px = -radius; px <= radius; px += static_cast<float>(cell)) {
            const double nx = px / radius, ny = -py / radius;
            const double r2 = nx*nx + ny*ny;
            if (r2 > 1.0) continue;
            const double nz = std::sqrt(std::max(0.0, 1.0 - r2));
            const double ndotl = std::max(0.0, nx*lx + ny*ly + nz*lz);
            const double ambient = lighting.ambientIntensity * (lighting.ambientColor.r + lighting.ambientColor.g + lighting.ambientColor.b) / 3.0;
            const double sun = lighting.sunIntensity * (lighting.sunColor.r + lighting.sunColor.g + lighting.sunColor.b) / 3.0 * ndotl;
            const double rough = std::clamp(material.roughness, 0.04, 1.0);
            const double specular = std::pow(std::max(0.0, nz*lz + nx*lx + ny*ly), 2.0 + (1.0 - rough) * 96.0) *
                                    (0.04 * (1.0-material.metallic) + material.metallic *
                                     (material.baseColor.r+material.baseColor.g+material.baseColor.b)/3.0) * lighting.sunIntensity;
            const double diffuse = ambient + sun * (1.0 - material.metallic);
            const auto channel = [&](double base, double emissive) { return static_cast<int>(std::clamp(base*diffuse + specular + emissive*material.emissiveStrength, 0.0, 1.0) * 255.0); };
            const ImU32 color = IM_COL32(channel(material.baseColor.r,material.emissiveColor.r),
                                         channel(material.baseColor.g,material.emissiveColor.g),
                                         channel(material.baseColor.b,material.emissiveColor.b),255);
            draw->AddRectFilled({center.x+px,center.y+py},{center.x+px+cell+0.5f,center.y+py+cell+0.5f},color);
        }
    }
    draw->AddCircle({center.x, center.y}, radius, IM_COL32(210, 214, 218, 150), 64, 1.0f);
    ImGui::Dummy({diameter, diameter + 4.0f});
    ImGui::TextDisabled("Prévia esférica aproximada — material e luz ambiente/direcional");
}

void persistMaterials(EditorState& state) {
    if (!state.project) return;
    std::string error;
    if (nova::world::saveMaterials(state.project->root, state.materials, error)) state.status = "Biblioteca de materiais salva.";
    else state.status = error;
}

void drawMaterialsPanel(EditorState& state) {
    if (!state.showMaterials) return;
    ImGui::Begin("Materiais", &state.showMaterials);
    if (!state.project) { ImGui::TextDisabled("Abra um projeto para criar materiais."); ImGui::End(); return; }
    if (ImGui::Button("+ Material", {-1.0f, 0.0f})) {
        auto material = nova::world::createMaterial("Material " + std::to_string(state.materials.size()+1));
        state.selectedMaterialId = material.id; state.materials.push_back(std::move(material)); persistMaterials(state);
    }
    for (const auto& material : state.materials) {
        ImGui::PushID(material.id.c_str());
        if (ImGui::Selectable(material.name.c_str(), state.selectedMaterialId == material.id)) state.selectedMaterialId = material.id;
        ImGui::PopID();
    }
    auto selected = std::find_if(state.materials.begin(), state.materials.end(), [&](const auto& m) { return m.id == state.selectedMaterialId; });
    if (selected != state.materials.end()) {
        ImGui::SeparatorText("Parâmetros do material");
        bool changed = false;
        std::string name = selected->name;
        inputText("Nome", name, 256);
        if (!name.empty() && name != selected->name) { selected->name = name; changed = true; }
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        float base[3]{static_cast<float>(selected->baseColor.r),static_cast<float>(selected->baseColor.g),static_cast<float>(selected->baseColor.b)};
        if (ImGui::ColorEdit3("Cor base",base)) { selected->baseColor.r=base[0];selected->baseColor.g=base[1];selected->baseColor.b=base[2]; }
        if (ImGui::IsItemDeactivatedAfterEdit()) changed=true;
        float metallic=static_cast<float>(selected->metallic);
        if(ImGui::SliderFloat("Metalicidade",&metallic,0.0f,1.0f)){selected->metallic=metallic; changed=true;}
        if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
        float rough=static_cast<float>(selected->roughness);
        if(ImGui::SliderFloat("Rugosidade",&rough,0.04f,1.0f)){selected->roughness=rough; changed=true;}
        if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
        float emissive[3]{static_cast<float>(selected->emissiveColor.r),static_cast<float>(selected->emissiveColor.g),static_cast<float>(selected->emissiveColor.b)};
        if(ImGui::ColorEdit3("Cor emissiva",emissive)){selected->emissiveColor.r=emissive[0];selected->emissiveColor.g=emissive[1];selected->emissiveColor.b=emissive[2];}
        if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
        float emission=static_cast<float>(selected->emissiveStrength);
        if(ImGui::SliderFloat("Intensidade emissiva",&emission,0.0f,10.0f)){selected->emissiveStrength=emission; changed=true;}
        if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
        drawMaterialPreview(*selected,state.lighting);
        if(changed) persistMaterials(state);
        if(ImGui::Button("Excluir material")) {
            bool inUse=false;
            if(state.world) for(const auto& entity:state.world->entities()) if(entity.materialId==selected->id) inUse=true;
            if(inUse) state.status="Material em uso; remova as referências antes de excluir.";
            else { state.materials.erase(selected); state.selectedMaterialId.clear(); persistMaterials(state); }
        }
    }
    if(state.materials.empty()) ImGui::TextDisabled("Biblioteca vazia; crie materiais conforme precisar.");
    ImGui::End();
}

void persistLighting(EditorState& state) {
    if(state.worldPath.empty()) return;
    std::string error;
    if(nova::world::saveLighting(state.worldPath,state.lighting,error)) state.status="Iluminação salva na cena.";
    else state.status=error;
}

void drawLightingPanel(EditorState& state) {
    if(!state.showLighting)return;
    ImGui::Begin("Iluminação",&state.showLighting);
    if(!state.world){ImGui::TextDisabled("Abra uma cena para configurar a iluminação.");ImGui::End();return;}
    ImGui::TextDisabled("Configuração persistente por cena");
    bool changed=false;
    float ambient[3]{static_cast<float>(state.lighting.ambientColor.r),static_cast<float>(state.lighting.ambientColor.g),static_cast<float>(state.lighting.ambientColor.b)};
    if(ImGui::ColorEdit3("Cor ambiente",ambient)){state.lighting.ambientColor.r=ambient[0];state.lighting.ambientColor.g=ambient[1];state.lighting.ambientColor.b=ambient[2];}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    float ambientIntensity=static_cast<float>(state.lighting.ambientIntensity);
    if(ImGui::SliderFloat("Intensidade ambiente",&ambientIntensity,0.0f,5.0f)){state.lighting.ambientIntensity=ambientIntensity;}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    ImGui::SeparatorText("Luz direcional / sol");
    float sun[3]{static_cast<float>(state.lighting.sunColor.r),static_cast<float>(state.lighting.sunColor.g),static_cast<float>(state.lighting.sunColor.b)};
    if(ImGui::ColorEdit3("Cor do sol",sun)){state.lighting.sunColor.r=sun[0];state.lighting.sunColor.g=sun[1];state.lighting.sunColor.b=sun[2];}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    float intensity=static_cast<float>(state.lighting.sunIntensity);
    if(ImGui::SliderFloat("Intensidade do sol",&intensity,0.0f,20.0f)){state.lighting.sunIntensity=intensity;}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    float azimuth=static_cast<float>(state.lighting.sunAzimuth);
    if(ImGui::SliderFloat("Azimute",&azimuth,0.0f,360.0f)){state.lighting.sunAzimuth=azimuth;}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    float elevation=static_cast<float>(state.lighting.sunElevation);
    if(ImGui::SliderFloat("Elevação",&elevation,-10.0f,90.0f)){state.lighting.sunElevation=elevation;}
    if(ImGui::IsItemDeactivatedAfterEdit())changed=true;
    if(ImGui::Checkbox("Sombras ativadas",&state.lighting.shadowsEnabled))persistLighting(state);
    if(changed)persistLighting(state);
    ImGui::TextDisabled("A luz afeta a prévia de material. Sombras de cena exigem o renderer 3D.");
    ImGui::End();
}

bool saveShaderSource(EditorState& state) {
    if (!state.project) { state.shaderDiagnostics = "Abra um projeto antes de salvar o shader."; return false; }
    const auto path = state.project->root / ".nova" / "Shaders" / "MaterialPreview.hlsl";
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) { state.shaderDiagnostics = "Não foi possível criar a pasta de shaders: " + ec.message(); return false; }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) { state.shaderDiagnostics = "Não foi possível salvar o arquivo HLSL."; return false; }
    output.write(state.shaderSource.data(), static_cast<std::streamsize>(state.shaderSource.size()));
    output.flush();
    if (!output) { state.shaderDiagnostics = "Falha ao gravar o arquivo HLSL."; return false; }
    state.shaderPath = path.string();
    state.status = "Shader HLSL salvo.";
    return true;
}

void drawShadersPanel(EditorState& state) {
    if (!state.showShaders) return;
    ImGui::Begin("Shaders", &state.showShaders);
    if (!state.project) {
        ImGui::TextDisabled("Abra um projeto para editar shaders HLSL.");
        ImGui::End(); return;
    }
    ImGui::TextDisabled("HLSL • compila VSMain e PSMain para DXIL e SPIR-V");
    ImGui::SetNextItemWidth(-1.0f);
    inputText("Caminho do DXC", state.shaderCompilerPath, 2048);
    if (state.shaderCompilerPath.empty()) {
        ImGui::TextColored({1.0f, 0.72f, 0.30f, 1.0f}, "DXC não encontrado automaticamente. Informe o caminho para dxc.exe.");
    }
    if (ImGui::Button("Salvar HLSL")) saveShaderSource(state);
    ImGui::SameLine();
    if (ImGui::Button("Compilar DXIL + SPIR-V")) {
        if (saveShaderSource(state)) {
            const auto source = state.project->root / ".nova" / "Shaders" / "MaterialPreview.hlsl";
            const auto output = state.project->root / ".nova" / "ShaderCache" / "MaterialPreview";
            const auto result = nova::editor::compileHlslForSdlGpu(state.shaderCompilerPath, source, output);
            state.shaderDiagnostics = result.diagnostics;
            if (result) {
                state.status = "Shader compilado para DXIL e SPIR-V.";
                state.shaderDiagnostics += "\nSaídas:\n";
                for (const auto& file : result.outputs) state.shaderDiagnostics += file.string() + "\n";
            } else {
                if (!state.shaderDiagnostics.empty()) state.shaderDiagnostics += "\n";
                state.shaderDiagnostics += result.error;
                state.status = "Compilação HLSL falhou; consulte o diagnóstico.";
            }
        }
    }
    ImGui::SetNextItemWidth(-1.0f);
    const float sourceHeight = std::max(180.0f, ImGui::GetContentRegionAvail().y * 0.62f);
    inputMultiline("##shader_source", state.shaderSource, {0.0f, sourceHeight});
    ImGui::TextUnformatted("Diagnóstico");
    ImGui::BeginChild("ShaderDiagnostics", {0.0f, 0.0f}, ImGuiChildFlags_Borders);
    ImGui::TextWrapped("%s", state.shaderDiagnostics.empty() ? "Sem compilação nesta sessão." : state.shaderDiagnostics.c_str());
    ImGui::EndChild();
    ImGui::End();
}

void drawProceduralPanel(EditorState& state) {
    if (!state.showProcedural) return;
    ImGui::Begin("Procedural", &state.showProcedural);
    if (!state.project || !state.world) { ImGui::TextDisabled("Abra um projeto para usar o gerador."); ImGui::End(); return; }
    ImGui::TextWrapped("ScatterGraph: distribuição determinística de entidades em uma área retangular.");
    if (ImGui::SmallButton(state.scatterSettings.useSpacingNode ? "− Poisson" : "+ Poisson"))
        state.scatterSettings.useSpacingNode = !state.scatterSettings.useSpacingNode;
    ImGui::SameLine();
    if (ImGui::SmallButton(state.scatterSettings.useDensityNode ? "− Densidade" : "+ Densidade"))
        state.scatterSettings.useDensityNode = !state.scatterSettings.useDensityNode;
    ImGui::SameLine();
    if (ImGui::SmallButton(state.scatterSettings.useOffsetNode ? "− Deslocar" : "+ Deslocar"))
        state.scatterSettings.useOffsetNode = !state.scatterSettings.useOffsetNode;
    ImGui::TextDisabled("Operadores opcionais inseridos na cadeia e persistidos no graph.");
    if (state.scatterSettings.useSpacingNode) {
        const double spacingMin = 0.01, spacingMax = 100000.0;
        ImGui::DragScalar("Distância mínima", ImGuiDataType_Double, &state.scatterSettings.minSpacing, 0.05f,
            &spacingMin, &spacingMax, "%.2f m");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rejeita candidatos que ficam mais perto de uma entidade aceita.");
    }
    if (state.scatterSettings.useDensityNode) {
        const double densityMin = 0.0, densityMax = 1.0;
        ImGui::SliderScalar("Densidade", ImGuiDataType_Double, &state.scatterSettings.density, &densityMin, &densityMax, "%.2f");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Probabilidade determinística de aceitar cada candidato; quantidade final pode variar.");
        ImGui::SliderScalar("Pincel da máscara", ImGuiDataType_Double, &state.densityBrushValue, &densityMin, &densityMax, "%.2f");
        ImGui::SliderInt("Raio do pincel", &state.densityBrushRadius, 1, 8);
        ImGui::SliderScalar("Suavidade da borda", ImGuiDataType_Double, &state.densityBrushSoftness, &densityMin, &densityMax, "%.2f");
        ImGui::TextUnformatted("Máscara espacial 16 × 16  |  X →, Z ↓");
        const float maskSize = std::clamp(ImGui::GetContentRegionAvail().x, 64.0f, 224.0f);
        const ImVec2 maskOrigin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##density_mask_canvas", {maskSize, maskSize});
        const bool maskHovered = ImGui::IsItemHovered();
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (maskHovered && (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right))) {
            const double value = ImGui::IsMouseDown(ImGuiMouseButton_Right) ? 0.0 : state.densityBrushValue;
            const double cellX = (mouse.x - maskOrigin.x) / maskSize * nova::world::scatterDensityMaskSide;
            const double cellZ = (mouse.y - maskOrigin.y) / maskSize * nova::world::scatterDensityMaskSide;
            nova::world::paintDensityMask(state.scatterSettings, cellX, cellZ,
                static_cast<double>(state.densityBrushRadius), value, state.densityBrushSoftness);
        }
        ImDrawList* maskDraw = ImGui::GetWindowDrawList();
        const float cellSize = maskSize / static_cast<float>(nova::world::scatterDensityMaskSide);
        for (std::size_t z = 0; z < nova::world::scatterDensityMaskSide; ++z) {
            for (std::size_t x = 0; x < nova::world::scatterDensityMaskSide; ++x) {
                const float value = static_cast<float>(state.scatterSettings.densityMask[z * nova::world::scatterDensityMaskSide + x]);
                const ImU32 color = ImGui::GetColorU32({0.12f + 0.80f * value, 0.20f + 0.48f * value, 0.25f + 0.08f * value, 1.0f});
                const ImVec2 cellMin{maskOrigin.x + static_cast<float>(x) * cellSize + 1.0f, maskOrigin.y + static_cast<float>(z) * cellSize + 1.0f};
                maskDraw->AddRectFilled(cellMin, {cellMin.x + cellSize - 2.0f, cellMin.y + cellSize - 2.0f}, color);
            }
        }
        if (maskHovered) {
            const float radiusPixels = static_cast<float>(state.densityBrushRadius) * cellSize;
            maskDraw->AddCircle(mouse, radiusPixels, IM_COL32(244,222,166,220), 48, 1.5f);
            ImGui::SetTooltip("Esquerdo: pintar %.2f; direito: apagar; raio %.1f células", state.densityBrushValue,
                static_cast<double>(state.densityBrushRadius));
        }
        ImGui::TextDisabled("Esquerdo pinta; direito apaga. Raio e suavidade controlam a queda nas bordas.");
        if (ImGui::SmallButton("Máscara uniforme")) state.scatterSettings.densityMask.fill(1.0);
        ImGui::SameLine();
        if (ImGui::SmallButton("Zerar máscara")) state.scatterSettings.densityMask.fill(0.0);
    }
    if (state.scatterSettings.useOffsetNode) {
        ImGui::DragScalar("Deslocamento X", ImGuiDataType_Double, &state.scatterSettings.offsetX, 0.1f, nullptr, nullptr, "%.2f");
        ImGui::DragScalar("Deslocamento Z", ImGuiDataType_Double, &state.scatterSettings.offsetZ, 0.1f, nullptr, nullptr, "%.2f");
    }
    const ImVec2 graphSize{ImGui::GetContentRegionAvail().x, 164.0f};
    const ImVec2 graphOrigin = ImGui::GetCursorScreenPos();
    const std::array<const char*, 6> graphLabels{{"Seed / Área", "Scatter", "Poisson", "Densidade", "Deslocar", "Entidades"}};
    std::vector<int> activeNodes{0, 1};
    if (state.scatterSettings.useSpacingNode) activeNodes.push_back(2);
    if (state.scatterSettings.useDensityNode) activeNodes.push_back(3);
    if (state.scatterSettings.useOffsetNode) activeNodes.push_back(4);
    activeNodes.push_back(5);
    const int graphNodeCount = static_cast<int>(activeNodes.size());
    const float nodeWidth = std::clamp((graphSize.x - 16.0f - 8.0f * (graphNodeCount - 1)) / graphNodeCount, 52.0f, 112.0f);
    constexpr float nodeHeight = 42.0f;
    ImDrawList* graphDraw = ImGui::GetWindowDrawList();
    graphDraw->AddRectFilled(graphOrigin, {graphOrigin.x + graphSize.x, graphOrigin.y + graphSize.y}, IM_COL32(30,35,39,255), 4.0f);
    graphDraw->AddRect(graphOrigin, {graphOrigin.x + graphSize.x, graphOrigin.y + graphSize.y}, IM_COL32(75,84,90,255), 4.0f);
    std::array<ImVec2, 6> nodeMins{};
    for (int i = 0; i < graphNodeCount; ++i) {
        const int id = activeNodes[static_cast<std::size_t>(i)];
        const auto& position = state.scatterSettings.nodePositions[static_cast<std::size_t>(id)];
        nodeMins[static_cast<std::size_t>(i)] = {graphOrigin.x + 8.0f + static_cast<float>(position.x) * std::max(1.0f, graphSize.x - nodeWidth - 16.0f),
            graphOrigin.y + 8.0f + static_cast<float>(position.y) * std::max(1.0f, graphSize.y - nodeHeight - 16.0f)};
    }
    bool topologyChanged = false;
    for (int i = 0; i + 1 < graphNodeCount; ++i) {
        const auto a = nodeMins[static_cast<std::size_t>(i)], b = nodeMins[static_cast<std::size_t>(i + 1)];
        const ImVec2 start{a.x + nodeWidth, a.y + nodeHeight * 0.5f}, end{b.x, b.y + nodeHeight * 0.5f};
        const float bend = std::max(18.0f, std::abs(end.x - start.x) * 0.45f);
        graphDraw->AddBezierCubic(start, {start.x + bend, start.y}, {end.x - bend, end.y}, end, IM_COL32(225,177,88,255), 2.0f);
        const ImVec2 midpoint{(start.x + 3.0f * (start.x + bend) + 3.0f * (end.x - bend) + end.x) * 0.125f,
                              (start.y + 3.0f * start.y + 3.0f * end.y + end.y) * 0.125f};
        ImGui::SetCursorScreenPos({midpoint.x - 10.0f, midpoint.y - 10.0f});
        ImGui::PushID(100 + i);
        ImGui::InvisibleButton("##connection_edit", {20.0f, 20.0f});
        const bool edgeHovered = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) topologyChanged = true;
        ImGui::PopID();
        graphDraw->AddCircleFilled(midpoint, 8.0f, edgeHovered ? IM_COL32(248,202,116,255) : IM_COL32(191,145,69,255));
        const char* edgeMark = state.scatterSettings.useOffsetNode ? "−" : "+";
        const ImVec2 markSize = ImGui::CalcTextSize(edgeMark);
        graphDraw->AddText({midpoint.x - markSize.x * 0.5f, midpoint.y - markSize.y * 0.5f - 1.0f}, IM_COL32(28,32,34,255), edgeMark);
        if (edgeHovered) ImGui::SetTooltip(state.scatterSettings.useOffsetNode
            ? "Retirar o nó Deslocar desta cadeia"
            : "Inserir o nó Deslocar nesta conexão");
    }
    if (topologyChanged) state.scatterSettings.useOffsetNode = !state.scatterSettings.useOffsetNode;
    for (int i = 0; i < graphNodeCount; ++i) {
        const int id = activeNodes[static_cast<std::size_t>(i)];
        const ImVec2 minimum = nodeMins[static_cast<std::size_t>(i)];
        ImGui::SetCursorScreenPos(minimum);
        ImGui::PushID(id);
        ImGui::InvisibleButton("##graph_node", {nodeWidth, nodeHeight});
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const float maxX = std::max(1.0f, graphSize.x - nodeWidth - 16.0f);
            const float maxY = std::max(1.0f, graphSize.y - nodeHeight - 16.0f);
            auto& position = state.scatterSettings.nodePositions[static_cast<std::size_t>(id)];
            position.x = std::clamp((mouse.x - graphOrigin.x - 8.0f - nodeWidth * 0.5f) / maxX, 0.0f, 1.0f);
            position.y = std::clamp((mouse.y - graphOrigin.y - 8.0f - nodeHeight * 0.5f) / maxY, 0.0f, 1.0f);
        }
        ImGui::PopID();
        const ImU32 fill = active ? IM_COL32(86,106,116,255) : hovered ? IM_COL32(67,83,91,255) : IM_COL32(53,67,75,255);
        graphDraw->AddRectFilled(minimum, {minimum.x + nodeWidth, minimum.y + nodeHeight}, fill, 5.0f);
        graphDraw->AddRect(minimum, {minimum.x + nodeWidth, minimum.y + nodeHeight}, IM_COL32(132,159,173,255), 5.0f, 0, 1.0f);
        const char* label = nodeWidth < 80.0f ? (id == 0 ? "Seed" : id == 1 ? "Scatter" : id == 2 ? "Poisson" : id == 3 ? "Dens." : id == 4 ? "Offset" : "Saída") : graphLabels[static_cast<std::size_t>(id)];
        const ImVec2 textSize = ImGui::CalcTextSize(label);
        graphDraw->AddText({minimum.x + (nodeWidth - textSize.x) * 0.5f, minimum.y + (nodeHeight - textSize.y) * 0.5f}, IM_COL32(228,235,238,255), label);
        if (hovered) ImGui::SetTooltip("%s — arraste para reposicionar", graphLabels[static_cast<std::size_t>(id)]);
    }
    ImGui::SetCursorScreenPos(graphOrigin);
    ImGui::Dummy(graphSize);
    ImGui::TextDisabled("Arraste os nós. Use +/− na conexão para inserir ou retirar Deslocar; salve o graph para persistir layout e fluxo.");
    ImGui::TextDisabled("Seed / Área → Scatter%s%s%s → Entidades",
        state.scatterSettings.useSpacingNode ? " → Poisson" : "",
        state.scatterSettings.useDensityNode ? " → Densidade" : "",
        state.scatterSettings.useOffsetNode ? " → Deslocar" : "");
    ImGui::InputScalar("Seed", ImGuiDataType_U64, &state.scatterSettings.seed);
    int count = static_cast<int>(state.scatterSettings.count);
    if (ImGui::SliderInt("Quantidade", &count, 1, 1000)) state.scatterSettings.count = static_cast<std::uint32_t>(count);
    ImGui::DragScalar("Extensão X", ImGuiDataType_Double, &state.scatterSettings.extentX, 0.25f, nullptr, nullptr, "%.2f");
    ImGui::DragScalar("Extensão Z", ImGuiDataType_Double, &state.scatterSettings.extentZ, 0.25f, nullptr, nullptr, "%.2f");
    ImGui::DragScalar("Escala mínima", ImGuiDataType_Double, &state.scatterSettings.minScale, 0.01f, nullptr, nullptr, "%.2f");
    ImGui::DragScalar("Escala máxima", ImGuiDataType_Double, &state.scatterSettings.maxScale, 0.01f, nullptr, nullptr, "%.2f");
    if (!state.scatterCache || !(state.scatterCacheSettings == state.scatterSettings)) {
        state.scatterCache = nova::world::evaluateScatter(state.scatterSettings);
        state.scatterCacheSettings = state.scatterSettings;
    }
    const auto& preview = *state.scatterCache;
    if (preview) {
        ImGui::Text("Resultado: %zu entidades de %u candidatos", preview.points.size(), state.scatterSettings.count);
        if (ImGui::Button("Salvar graph")) {
            std::string error;
            if (nova::world::saveScatterSettings(state.project->root, state.scatterSettings, error)) state.status = "Graph procedural salvo.";
            else state.status = error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Gerar entidades")) {
            std::string error;
            if (!nova::world::saveScatterSettings(state.project->root, state.scatterSettings, error)) state.status = error;
            else {
                beginWorldEdit(state);
                std::vector<nova::world::EntityId> oldOutputs;
                for (const auto& entity : state.world->entities())
                    if (entity.proceduralGraphId == state.scatterSettings.graphId) oldOutputs.push_back(entity.id);
                const auto created = nova::world::replaceScatterOutput(*state.world, state.scatterSettings, preview);
                finishWorldEdit(state);
                if (state.selectedEntity && std::find(oldOutputs.begin(), oldOutputs.end(), *state.selectedEntity) != oldOutputs.end()) state.selectedEntity.reset();
                state.status = created.size() == preview.points.size()
                    ? "Saída do graph regenerada, substituindo as entidades geradas anteriormente. Ctrl+S salva o mundo."
                    : "A regeneração foi interrompida ao criar as entidades.";
            }
        }
        ImGui::TextDisabled("Prévia cacheada até os parâmetros mudarem; regenerar substitui a saída deste graph.");
    } else ImGui::TextColored({1.0f, 0.55f, 0.4f, 1.0f}, "%s", preview.error.c_str());
    ImGui::End();
}

bool inputText(const char* label, std::string& value, std::size_t capacity) {
    std::string buffer(capacity, '\0');
    std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
    if (!ImGui::InputText(label, buffer.data(), buffer.size())) return false;
    value = buffer.data();
    return true;
}

void drawProjectPanel(EditorState& state) {
    if (!state.showProject) return;
    ImGui::Begin("Projeto", &state.showProject);
    ImGui::TextDisabled("Projetos independentes");
    ImGui::TextUnformatted("Pasta do projeto");
    ImGui::SetNextItemWidth(-1.0f);
    inputText("##project_path", state.projectPath, 1024);
    ImGui::TextUnformatted("Nome do projeto");
    ImGui::SetNextItemWidth(-1.0f);
    inputText("##project_name", state.projectName, 256);
    if (ImGui::Button("Criar projeto vazio", {-1.0f, 0.0f})) {
        const auto result = nova::project::createEmptyProject(state.projectPath, state.projectName);
        if (!result) state.status = result.error;
        else { state.projectPath = result.project->root.string(); loadProject(state); }
    }
    const float buttonWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Abrir projeto", {buttonWidth, 0.0f})) loadProject(state);
    ImGui::SameLine();
    if (ImGui::Button("Salvar mundo", {buttonWidth, 0.0f})) saveWorld(state);
    ImGui::Separator();
    if (state.project) {
        ImGui::Text("Projeto: %s", state.project->name.c_str());
        ImGui::TextWrapped("%s", state.project->root.string().c_str());
        ImGui::Text("Mundo: %s", state.project->startupWorld.c_str());
    } else ImGui::TextDisabled("Nenhum projeto aberto");
    ImGui::End();
}

void drawWorldPanel(EditorState& state) {
    if (!state.showWorld) return;
    ImGui::Begin("Mundo", &state.showWorld);
    if (!state.world) ImGui::TextDisabled("Abra um projeto para consultar seu mundo.");
    else {
        if (ImGui::Button("+ Entidade", {-1.0f, 0.0f})) {
            beginWorldEdit(state);
            const auto id = state.world->createEntity("Entity " + std::to_string(state.world->nextEntityId()));
            if (id) state.world->findEntity(*id)->transform.position.x = static_cast<double>(*id - 1) * 1.5;
            finishWorldEdit(state);
            if (id) { state.selectedEntity = *id; state.status = "Entidade criada."; }
            else state.status = "Não foi possível criar a entidade.";
        }
        if (state.selectedEntity && ImGui::Button("Excluir selecionada", {-1.0f, 0.0f})) {
            deleteSelectedEntity(state);
        }
        ImGui::SeparatorText("Hierarquia da cena");
        if (state.world->entities().empty()) ImGui::TextDisabled("Cena vazia. Adicione entidades quando quiser.");
        for (const auto& entity : state.world->entities()) {
            const auto idText = std::to_string(entity.id);
            ImGui::PushID(idText.c_str());
            const std::string label = std::string(entity.enabled ? "◇  " : "◇  ") + entity.name;
            if (ImGui::Selectable(label.c_str(), state.selectedEntity && *state.selectedEntity == entity.id))
                state.selectedEntity = entity.id;
            ImGui::PopID();
        }
        ImGui::Separator();
        ImGui::Text("%zu entidades%s", state.world->entities().size(), state.worldDirty ? "  • não salvo" : "");
    }
    ImGui::End();
}

void drawAssetsPanel(EditorState& state) {
    if (!state.showAssets) return;
    ImGui::Begin("Assets", &state.showAssets);
    if (!state.project) {
        ImGui::TextDisabled("Crie ou abra um projeto para gerenciar assets.");
        ImGui::End(); return;
    }
    ImGui::TextDisabled("Arquivos importados ficam dentro do projeto e usam caminhos relativos.");
    ImGui::TextUnformatted("Arquivo para importar / reimportar");
    ImGui::SetNextItemWidth(-1.0f);
    inputText("##asset_source", state.assetSourcePath, 2048);
    if (ImGui::Button("Importar para Assets", {-1.0f, 0.0f})) {
        const auto result = nova::project::importAsset(state.project->root, state.assetSourcePath);
        if (!result) state.status = result.error;
        else { state.assets = result.assets; state.status = "Asset copiado para o projeto. GUID preservado em reimportações."; }
    }
    ImGui::SetNextItemWidth(-1.0f);
    inputText("Buscar assets", state.assetFilter, 256);
    if (ImGui::Button("Atualizar catálogo")) refreshAssets(state);
    bool reimportRequested = false;
    std::string reimportId;
    const bool assetListVisible = ImGui::BeginChild("AssetList", {0.0f, 0.0f}, ImGuiChildFlags_Borders);
    if (assetListVisible) {
        for (const auto& asset : state.assets) {
            if (!state.assetFilter.empty() && asset.relativePath.generic_string().find(state.assetFilter) == std::string::npos &&
                asset.type.find(state.assetFilter) == std::string::npos) continue;
            ImGui::PushID(asset.id.c_str());
            const bool selected = state.selectedAssetId == asset.id;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 34.0f);
            if (ImGui::Selectable((asset.relativePath.filename().string() + "##asset").c_str(), selected, 0, {0.0f, 28.0f})) state.selectedAssetId = asset.id;
            const ImVec2 itemMin = ImGui::GetItemRectMin();
            const std::array<std::pair<const char*, ImU32>, 5> thumbColors{{
                {"Modelo 3D", IM_COL32(81, 130, 191, 255)}, {"Textura", IM_COL32(114, 164, 119, 255)},
                {"Áudio", IM_COL32(169, 119, 186, 255)}, {"Shader", IM_COL32(205, 145, 77, 255)},
                {"Script", IM_COL32(77, 163, 164, 255)}}};
            ImU32 thumbColor = IM_COL32(112, 121, 128, 255);
            char glyph[2]{'?', '\0'};
            for (const auto& [type, color] : thumbColors) if (asset.type == type) {
                thumbColor = color;
                glyph[0] = type == std::string("Modelo 3D") ? '3' : type == std::string("Textura") ? 'T' :
                            type == std::string("Áudio") ? 'A' : type == std::string("Shader") ? 'S' : 'C';
            }
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 thumbMin{itemMin.x - 32.0f, itemMin.y + 1.0f};
            const ImVec2 thumbMax{itemMin.x - 5.0f, itemMin.y + 27.0f};
            draw->AddRectFilled(thumbMin, thumbMax, thumbColor, 3.0f);
            draw->AddText({thumbMin.x + 9.0f, thumbMin.y + 5.0f}, IM_COL32(255, 255, 255, 255), glyph);
            ImGui::SameLine();
            ImGui::TextDisabled("[%s]", asset.type.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%s", asset.missing ? "ausente" : asset.modified ? "alterado" : "ok");
            if (selected) {
                ImGui::TextWrapped("%s", asset.relativePath.generic_string().c_str());
                ImGui::TextDisabled("GUID: %s", asset.id.c_str());
                ImGui::TextDisabled("%llu bytes", static_cast<unsigned long long>(asset.byteSize));
                if (asset.missing || asset.modified) ImGui::TextColored({1.0f, 0.68f, 0.26f, 1.0f}, "A cópia local difere do catálogo.");
                if (ImGui::Button("Reimportar mantendo GUID")) {
                    reimportRequested = true;
                    reimportId = asset.id;
                }
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (state.assets.empty()) ImGui::TextDisabled("Nenhum asset importado.");
    }
    ImGui::EndChild();
    if (reimportRequested) {
        const auto result = nova::project::reimportAsset(state.project->root, reimportId, state.assetSourcePath);
        if (!result) state.status = result.error;
        else { state.assets = result.assets; state.status = "Asset reimportado; referências mantêm o mesmo GUID."; }
    }
    ImGui::End();
}

void drawTransformVector(const char* label, nova::world::Vec3& vector, EditorState& state) {
    double values[3]{vector.x, vector.y, vector.z};
    const bool changed = ImGui::DragScalarN(label, ImGuiDataType_Double, values, 3, 0.1f, nullptr, nullptr, "%.3f");
    if (ImGui::IsItemActivated()) beginWorldEdit(state);
    if (changed) vector = {values[0], values[1], values[2]};
    if (ImGui::IsItemDeactivatedAfterEdit()) finishWorldEdit(state);
}

void drawPropertiesPanel(EditorState& state) {
    if (!state.showProperties) return;
    ImGui::Begin("Propriedades", &state.showProperties);
    if (!state.world || !state.selectedEntity) {
        ImGui::TextDisabled("Selecione uma entidade na hierarquia ou viewport.");
        ImGui::End(); return;
    }
    auto* entity = state.world->findEntity(*state.selectedEntity);
    if (!entity) { state.selectedEntity.reset(); ImGui::End(); return; }
    ImGui::TextDisabled("Entidade  |  ID %llu", static_cast<unsigned long long>(entity->id));
    std::string name = entity->name;
    ImGui::SetNextItemWidth(-1.0f);
    inputText("Nome", name, 256);
    if (ImGui::IsItemActivated()) beginWorldEdit(state);
    if (!name.empty() && name != entity->name) { beginWorldEdit(state); entity->name = std::move(name); }
    if (ImGui::IsItemDeactivatedAfterEdit()) finishWorldEdit(state);
    bool enabled = entity->enabled;
    if (ImGui::Checkbox("Ativa", &enabled)) {
        beginWorldEdit(state); entity->enabled = enabled; finishWorldEdit(state);
    }
    ImGui::SeparatorText("Transform");
    ImGui::TextDisabled("Componente intrínseco — obrigatório em toda entidade.");
    drawTransformVector("Posição", entity->transform.position, state);
    drawTransformVector("Escala", entity->transform.scale, state);
    double rotation[4]{entity->transform.rotation.w, entity->transform.rotation.x,
                       entity->transform.rotation.y, entity->transform.rotation.z};
    const bool rotationChanged = ImGui::DragScalarN("Rotação (quaternion)", ImGuiDataType_Double, rotation, 4, 0.01f,
                                                     nullptr, nullptr, "%.4f");
    if (ImGui::IsItemActivated()) beginWorldEdit(state);
    if (rotationChanged) {
        const double length = std::sqrt(rotation[0]*rotation[0] + rotation[1]*rotation[1] + rotation[2]*rotation[2] + rotation[3]*rotation[3]);
        if (length > 1.0e-9) entity->transform.rotation = {rotation[0]/length, rotation[1]/length, rotation[2]/length, rotation[3]/length};
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) finishWorldEdit(state);
    ImGui::SeparatorText("Material");
    const auto assigned = std::find_if(state.materials.begin(), state.materials.end(),
        [&](const auto& material) { return material.id == entity->materialId; });
    const char* currentMaterial = entity->materialId.empty() ? "Sem material" :
        assigned != state.materials.end() ? assigned->name.c_str() : "Referência ausente";
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("Material", currentMaterial)) {
        if (ImGui::Selectable("Sem material", entity->materialId.empty())) {
            beginWorldEdit(state); entity->materialId.clear(); finishWorldEdit(state);
        }
        for (const auto& material : state.materials) {
            if (ImGui::Selectable(material.name.c_str(), entity->materialId == material.id)) {
                beginWorldEdit(state); entity->materialId = material.id; finishWorldEdit(state);
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Abrir Materiais")) state.showMaterials = true;
    ImGui::End();
}

void drawConsole(EditorState& state, const char* gpuName) {
    if (!state.showConsole) return;
    ImGui::Begin("Console", &state.showConsole);
    ImGui::Text("Renderizador: SDL_GPU / %s", gpuName ? gpuName : "desconhecido");
    ImGui::TextWrapped("%s", state.status.c_str());
    ImGui::End();
}

void drawViewportPanel(EditorState& state) {
    ImGui::Begin("Viewport");
    if (ImGui::BeginTabBar("ViewportModes")) {
        if (ImGui::BeginTabItem("Visão 3D")) {
            if (state.world) drawWorldViewport3D(state.viewport3d, *state.world, state.materials, state.lighting, state.selectedEntity,
                                                  state.transformTool,
                                                  [&state] { beginWorldEdit(state); },
                                                  [&state] { finishWorldEdit(state); });
            else drawViewport3D(state.viewport3d);
            ImGui::SameLine();
            if (ImGui::RadioButton("Mover (W)", state.transformTool == nova::editor::TransformTool::Move))
                state.transformTool = nova::editor::TransformTool::Move;
            ImGui::SameLine();
            if (ImGui::RadioButton("Girar (R)", state.transformTool == nova::editor::TransformTool::Rotate))
                state.transformTool = nova::editor::TransformTool::Rotate;
            ImGui::SameLine();
            if (ImGui::RadioButton("Escala (S)", state.transformTool == nova::editor::TransformTool::Scale))
                state.transformTool = nova::editor::TransformTool::Scale;
            if (ImGui::IsWindowHovered() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_W)) state.transformTool = nova::editor::TransformTool::Move;
            if (ImGui::IsWindowHovered() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_R)) state.transformTool = nova::editor::TransformTool::Rotate;
            if (ImGui::IsWindowHovered() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_S)) state.transformTool = nova::editor::TransformTool::Scale;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Editor 2D")) {
            drawViewport2D(state.viewport2d);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void initializeDockLayout(ImGuiID id, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(id, size);
    ImGuiID center = id;
    ImGuiID right = 0;
    ImGuiID bottom = 0;
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, &right, &center);
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.21f, &bottom, &center);
    ImGuiID rightLower = 0;
    ImGuiID rightUpper = 0;
    ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.52f, &rightLower, &rightUpper);
    ImGuiID projectPane = 0;
    ImGuiID assetsPane = 0;
    ImGui::DockBuilderSplitNode(rightUpper, ImGuiDir_Down, 0.5f, &assetsPane, &projectPane);
    ImGuiID properties = 0;
    ImGuiID hierarchy = 0;
    ImGui::DockBuilderSplitNode(rightLower, ImGuiDir_Down, 0.48f, &properties, &hierarchy);
    ImGui::DockBuilderDockWindow("Viewport", center);
    ImGui::DockBuilderDockWindow("Console", bottom);
    ImGui::DockBuilderDockWindow("Projeto", projectPane);
    ImGui::DockBuilderDockWindow("Assets", assetsPane);
    ImGui::DockBuilderDockWindow("Shaders", assetsPane);
    ImGui::DockBuilderDockWindow("Procedural", assetsPane);
    ImGui::DockBuilderDockWindow("Mundo", hierarchy);
    ImGui::DockBuilderDockWindow("Propriedades", properties);
    ImGui::DockBuilderDockWindow("Materiais", properties);
    ImGui::DockBuilderDockWindow("Iluminação", properties);
    ImGui::DockBuilderFinish(id);
}

void drawMainMenu(EditorState& state, bool& running) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Projeto")) {
        if (ImGui::MenuItem("Salvar mundo", "Ctrl+S", false, state.world.has_value())) saveWorld(state);
        if (ImGui::MenuItem("Sair")) running = false;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Editar")) {
        if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, !state.undoHistory.empty())) undoWorld(state);
        if (ImGui::MenuItem("Refazer", "Ctrl+Y", false, !state.redoHistory.empty())) redoWorld(state);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Visão")) {
        ImGui::MenuItem("Projeto", nullptr, &state.showProject);
        ImGui::MenuItem("Assets", nullptr, &state.showAssets);
        ImGui::MenuItem("Mundo", nullptr, &state.showWorld);
        ImGui::MenuItem("Propriedades", nullptr, &state.showProperties);
        ImGui::MenuItem("Materiais", nullptr, &state.showMaterials);
        ImGui::MenuItem("Iluminação", nullptr, &state.showLighting);
        ImGui::MenuItem("Shaders", nullptr, &state.showShaders);
        ImGui::MenuItem("Procedural", nullptr, &state.showProcedural);
        ImGui::MenuItem("Console", nullptr, &state.showConsole);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Espaço de trabalho")) {
        if (ImGui::MenuItem("Restaurar layout padrão")) state.resetWorkspace = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}
}

int runEditor(int smokeFrames) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 10;
    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    const auto flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                                     (smokeFrames ? SDL_WINDOW_HIDDEN : 0));
    SDL_Window* window = SDL_CreateWindow("Nova Engine", static_cast<int>(1280 * scale),
                                          static_cast<int>(800 * scale), flags);
    if (!window) { SDL_Quit(); return 11; }
    constexpr SDL_GPUShaderFormat formats = static_cast<SDL_GPUShaderFormat>(
        SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_DXIL |
        SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_METALLIB);
    SDL_GPUDevice* gpu = SDL_CreateGPUDevice(formats, false, nullptr);
    if (!gpu) { SDL_DestroyWindow(window); SDL_Quit(); return 12; }
    if (!SDL_ClaimWindowForGPUDevice(gpu, window)) {
        SDL_DestroyGPUDevice(gpu); SDL_DestroyWindow(window); SDL_Quit(); return 13;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 3.0f;
    ImGui::GetStyle().FrameRounding = 3.0f;
    if (!ImGui_ImplSDL3_InitForSDLGPU(window)) {
        ImGui::DestroyContext(); SDL_ReleaseWindowFromGPUDevice(gpu, window);
        SDL_DestroyGPUDevice(gpu); SDL_DestroyWindow(window); SDL_Quit(); return 14;
    }
    ImGui_ImplSDLGPU3_InitInfo initInfo{};
    initInfo.Device = gpu;
    initInfo.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(gpu, window);
    initInfo.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    if (!ImGui_ImplSDLGPU3_Init(&initInfo)) {
        ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext(); SDL_ReleaseWindowFromGPUDevice(gpu, window);
        SDL_DestroyGPUDevice(gpu); SDL_DestroyWindow(window); SDL_Quit(); return 15;
    }

    EditorState state;
    bool running = true;
    bool layoutBuilt = false;
    int frames = 0;
    const char* gpuName = SDL_GetGPUDeviceDriver(gpu);
    while (running && (!smokeFrames || frames < smokeFrames)) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window)))
                running = false;
        }

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        drawMainMenu(state, running);
        const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(mainViewport->WorkPos);
        ImGui::SetNextWindowSize(mainViewport->WorkSize);
        ImGui::SetNextWindowViewport(mainViewport->ID);
        const ImGuiWindowFlags hostFlags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;
        ImGui::Begin("NovaWorkspace", nullptr, hostFlags);
        const ImGuiID dockId = ImGui::GetID("NovaDockspace");
        ImGui::DockSpace(dockId, {0, 0}, ImGuiDockNodeFlags_PassthruCentralNode);
        if (!layoutBuilt || state.resetWorkspace) {
            initializeDockLayout(dockId, mainViewport->WorkSize);
            layoutBuilt = true;
            state.resetWorkspace = false;
        }
        ImGui::End();

        drawProjectPanel(state);
        drawAssetsPanel(state);
        drawWorldPanel(state);
        drawPropertiesPanel(state);
        drawMaterialsPanel(state);
        drawLightingPanel(state);
        drawShadersPanel(state);
        drawProceduralPanel(state);
        drawConsole(state, gpuName);
        drawViewportPanel(state);
        if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_S)) saveWorld(state);
        if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Z)) undoWorld(state);
        if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Y)) redoWorld(state);
        if (!io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete)) deleteSelectedEntity(state);

        ImGui::Render();
        SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(gpu);
        if (!commandBuffer) { state.status = SDL_GetError(); break; }
        SDL_GPUTexture* swapchainTexture = nullptr;
        if (SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture, nullptr, nullptr) && swapchainTexture) {
            ImGui_ImplSDLGPU3_PrepareDrawData(ImGui::GetDrawData(), commandBuffer);
            SDL_GPUColorTargetInfo target{};
            target.texture = swapchainTexture;
            target.clear_color = {0.105f, 0.12f, 0.13f, 1.0f};
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commandBuffer, &target, 1, nullptr);
            if (pass) {
                ImGui_ImplSDLGPU3_RenderDrawData(ImGui::GetDrawData(), commandBuffer, pass);
                SDL_EndGPURenderPass(pass);
            }
        }
        if (!SDL_SubmitGPUCommandBuffer(commandBuffer)) { state.status = SDL_GetError(); break; }
        ++frames;
    }

    SDL_WaitForGPUIdle(gpu);
    ImGui_ImplSDL3_Shutdown();
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui::DestroyContext();
    SDL_ReleaseWindowFromGPUDevice(gpu, window);
    SDL_DestroyGPUDevice(gpu);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return smokeFrames > 0 && frames < smokeFrames ? 16 : 0;
}
