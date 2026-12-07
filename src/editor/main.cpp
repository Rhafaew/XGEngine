#include "editor/ProjectHealth.hpp"
#include "engine/DocumentIO.hpp"
#include "engine/NativeFiles.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneRenderValidation.hpp"
#include "editor/EditorTheme.hpp"
#include "editor/EditorWindow.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include <iostream>
#include <algorithm>
#include <stdexcept>
int main(int argc, char **argv) {
    auto arguments=engine::applicationArguments(argc,argv);
    std::vector<char *> pointers;for(auto &argument:arguments)pointers.push_back(argument.data());
    argc=int(pointers.size());pointers.push_back(nullptr);argv=pointers.data();
    try {
        std::filesystem::path scene, screenshot, create, destination, preferences, performanceCsv, checkFile, upgradeFile, copyTo, healthOutput, healthRuntime;
        std::string title = "Meu jogo";
        int frames = 0;
        bool testing = false, demo = false;
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            if(a=="--check-project"&&i+1<argc)checkFile=std::filesystem::u8path(argv[++i]);
            else if(a=="--upgrade-project"&&i+1<argc)upgradeFile=std::filesystem::u8path(argv[++i]);
            else if(a=="--copy-to"&&i+1<argc)copyTo=std::filesystem::u8path(argv[++i]);
            else if(a=="--runtime"&&i+1<argc)healthRuntime=std::filesystem::u8path(argv[++i]);
            else if(a=="--report"&&i+1<argc)healthOutput=std::filesystem::u8path(argv[++i]);
            else if ((a == "--scene" || a == "--project") && i + 1 < argc)
                scene = std::filesystem::u8path(argv[++i]);
            else if (a == "--create-project" && i + 1 < argc)
                create = std::filesystem::u8path(argv[++i]);
            else if (a == "--title" && i + 1 < argc)
                title = argv[++i];
            else if (a == "--export" && i + 1 < argc)
                destination = std::filesystem::u8path(argv[++i]);
            else if (a == "--screenshot" && i + 1 < argc)
                screenshot = std::filesystem::u8path(argv[++i]);
            else if (a == "--performance-csv" && i + 1 < argc)
                performanceCsv = std::filesystem::u8path(argv[++i]);
            else if (a == "--preferences-dir" && i + 1 < argc)
                preferences = std::filesystem::absolute(std::filesystem::u8path(argv[++i]));
            else if (a == "--demo")
                demo = true;
            else if (a == "--smoke-test")
                frames = 12;
            else if (a == "--smoke-frames" && i + 1 < argc) {
                frames = std::stoi(argv[++i]);
                if (frames < 12 || frames > 3600)
                    throw std::runtime_error("Use 12 a 3600 quadros.");
            } else if (a == "--play")
                testing = true;
            else
                throw std::runtime_error("Argumento desconhecido: " + a);
        }
        if(checkFile.empty()&&upgradeFile.empty()&&(!copyTo.empty()||!healthOutput.empty()||!healthRuntime.empty()))throw std::runtime_error("Use --copy-to com --upgrade-project; --report/--runtime com --check-project.");
        if(!checkFile.empty()||!upgradeFile.empty()) {
            if(!scene.empty()||!create.empty()||!destination.empty()||testing||frames)throw std::runtime_error("Verificar/atualizar nao combina com abrir, criar, jogar ou exportar na mesma chamada.");
            if(!checkFile.empty()&&!upgradeFile.empty())throw std::runtime_error("Escolha verificar ou atualizar por vez.");
            if(!upgradeFile.empty()) {
                if(!healthOutput.empty()||!healthRuntime.empty())throw std::runtime_error("--report/--runtime sao opcoes de --check-project.");
                if(copyTo.empty())throw std::runtime_error("Use --copy-to com uma pasta nova.");
                const auto result=editor::copyUpdatedProject(upgradeFile,copyTo);
                std::cout<<"PROJECT_UPGRADED_COPY: "<<result.u8string()<<'\n';return 0;
            }
            if(!copyTo.empty())throw std::runtime_error("--copy-to exige --upgrade-project.");
            const auto report=editor::checkProject(checkFile,healthRuntime);
            std::cout<<report.text();if(!healthOutput.empty())editor::saveHealthReport(report,healthOutput);
            return report.count(editor::HealthLevel::Error)?2:0;
        }
        if (!create.empty()) {
            scene = engine::createProject(create, title).file;
            std::cout << "PROJECT_CREATED: " << scene.u8string() << '\n';
            if (destination.empty() && !frames)
                return 0;
        }
        if (!destination.empty()) {
            if (scene.empty())
                throw std::runtime_error("Use --project arquivo.engine.json junto de --export.");
            const auto project = engine::ProjectDocument::load(scene);
            SetConfigFlags(FLAG_WINDOW_HIDDEN);
            InitWindow(64, 64, "Validar exportacao");
            if (!IsWindowReady())
                throw std::runtime_error("Falha ao criar contexto de validacao.");
            {
                engine::validateProjectRendering(project);
                auto runtime = editor::lastBuiltRuntime(project.file);
                if (runtime.empty()) {
                    runtime = engine::applicationDirectory() / "tools/runtime/Jogo.exe";
                    if (!std::filesystem::is_regular_file(runtime))
                        runtime = engine::applicationDirectory() / "game_runtime.exe";
                    if (!std::filesystem::is_regular_file(runtime))
                        runtime = engine::applicationDirectory() / "bin/game_runtime.exe";
                }
                engine::DistributionOptions options;
                options.icon = editor::loadBuildSettings(project.file).icon;
                options.windowsMetadata = true;
                engine::exportProject(project, runtime, destination, options);
            }
            CloseWindow();
            std::cout << "PROJECT_EXPORTED: " << destination.u8string() << '\n';
            return 0;
        }
        if (scene.empty() && (demo || testing))
            scene =
                engine::applicationDirectory() / "assets/editor-demo/clareira.blender.json";
        SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
        InitWindow(1440, 900, "First Engine - Editor");
        SetWindowMinSize(1100, 700);
        const auto preferenceRoot = preferences.empty() ? editor::userLayoutFile().parent_path() : preferences;
        const auto windowFile = (frames && preferences.empty()) || preferenceRoot.empty() ? std::filesystem::path{} :
                                preferenceRoot / "editor-window.json";
        const auto windowState = editor::loadEditorWindow(windowFile);
        if (windowState.found)
            editor::restoreEditorWindow(GetWindowHandle(), windowState.state);
        if (!windowState.warning.empty())
            std::cerr << "Estado da janela: " << windowState.warning << '\n';
        SetExitKey(KEY_NULL);
        SetTargetFPS(60);
        // Load fonts before the backend atlas is initialized. Explicit selection
        // avoids the ImGui default-font heuristic changing after initialization.
        rlImGuiSetLoadFontsCallback([] {
            auto &io = ImGui::GetIO();
            if (std::filesystem::is_regular_file("C:/Windows/Fonts/segoeui.ttf"))
                io.FontDefault = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 17);
            if (!io.FontDefault) {
                ImFontConfig config;
                config.SizePixels = 17;
                io.FontDefault = io.Fonts->AddFontDefaultVector(&config);
            }
        });
        rlImGuiSetup(true);
        auto &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        editor::applyEditorTheme();
        {
            const auto layoutFile = (frames && preferences.empty()) || preferenceRoot.empty() ?
                                    std::filesystem::path{} : preferenceRoot / "editor-layout.json";
            editor::EditorApp app(scene, layoutFile, !frames);
            if (frames && !scene.empty() && !app.hasDocument())
                throw std::runtime_error("Falha ao abrir a cena/projeto do teste: " + scene.u8string());
            if (testing)
                app.play();
            int count = 0;
            while (!app.quitting() && (!frames || count < frames)) {
                if (WindowShouldClose())
                    app.requestClose();
                const auto frameStart=GetTime();
                BeginDrawing();
                ClearBackground({24, 28, 31, 255});
                rlImGuiBegin();
                app.frame(frames ? 1.f / 60 : std::min(GetFrameTime(), .1f));
                const auto editorEnd=GetTime();
                rlImGuiEnd();
                const auto drawEnd=GetTime();
                EndDrawing();
                const auto frameEnd=GetTime();
                app.frameMeasured((frameEnd-frameStart)*1000,(editorEnd-frameStart)*1000,(drawEnd-editorEnd)*1000,(frameEnd-drawEnd)*1000);
                ++count;
            }
            if(!performanceCsv.empty())app.exportPerformance(performanceCsv);
            if (!screenshot.empty())
                TakeScreenshot(screenshot.u8string().c_str());
            if (frames)
                std::cout << "EDITOR_SMOKE_OK: " << count << " frames\n";
        }
        if (!windowFile.empty()) {
            editor::EditorWindowState finalState;
            if (editor::captureEditorWindow(GetWindowHandle(), finalState)) {
                try { editor::saveEditorWindow(windowFile, finalState); }
                catch (const std::exception &e) { std::cerr << e.what() << '\n'; }
            }
        }
        rlImGuiShutdown();
        CloseWindow();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
