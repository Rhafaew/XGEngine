#include "engine_next/editor/ViewportCanvas.hpp"
#include "engine_next/project/AssetCatalog.hpp"
#include "engine_next/project/ProjectStore.hpp"
#include "engine_next/world/WorldDocument.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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
    std::string assetSourcePath;
    std::string assetFilter;
    std::string selectedAssetId;
    std::vector<nova::project::AssetRecord> assets;
    nova::editor::Viewport3DState viewport3d;
    nova::editor::Viewport2DState viewport2d;
    bool showProject{true};
    bool showAssets{true};
    bool showWorld{true};
    bool showProperties{true};
    bool showConsole{true};
    bool resetWorkspace{};
};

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
    state.selectedAssetId.clear();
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
    if (state.world->save(state.worldPath, error)) state.status = "Mundo salvo.";
    else state.status = error;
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
    else if (state.world->entities().empty()) ImGui::TextDisabled("Mundo vazio — sem objetos de jogo pré-configurados.");
    else {
        for (const auto& entity : state.world->entities())
            ImGui::BulletText("%s  (ID %llu)%s", entity.name.c_str(),
                              static_cast<unsigned long long>(entity.id), entity.enabled ? "" : "  [desativado]");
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

void drawPropertiesPanel(EditorState& state) {
    if (!state.showProperties) return;
    ImGui::Begin("Propriedades", &state.showProperties);
    ImGui::TextDisabled("Nenhuma entidade selecionada");
    ImGui::Separator();
    ImGui::TextWrapped("Selecione um objeto na hierarquia para editar seus componentes. Ferramentas de edição entram nas próximas tarefas.");
    if (state.world) ImGui::Text("Entidades no mundo: %zu", state.world->entities().size());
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
            drawViewport3D(state.viewport3d);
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
    ImGui::DockBuilderDockWindow("Mundo", hierarchy);
    ImGui::DockBuilderDockWindow("Propriedades", properties);
    ImGui::DockBuilderFinish(id);
}

void drawMainMenu(EditorState& state, bool& running) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Projeto")) {
        if (ImGui::MenuItem("Salvar mundo", "Ctrl+S", false, state.world.has_value())) saveWorld(state);
        if (ImGui::MenuItem("Sair")) running = false;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Visão")) {
        ImGui::MenuItem("Projeto", nullptr, &state.showProject);
        ImGui::MenuItem("Assets", nullptr, &state.showAssets);
        ImGui::MenuItem("Mundo", nullptr, &state.showWorld);
        ImGui::MenuItem("Propriedades", nullptr, &state.showProperties);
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
        SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_METALLIB);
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
        drawConsole(state, gpuName);
        drawViewportPanel(state);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S)) saveWorld(state);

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
