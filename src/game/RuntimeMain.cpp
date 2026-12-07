#include "engine/NativeFiles.hpp"
#include "engine/StartupDiagnostics.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/Application.hpp"
#include "engine/ProjectDocument.hpp"
#include "game/SceneGame.hpp"
#include <fstream>
#include <iostream>
int main(int argc, char **argv) {
    auto arguments=engine::applicationArguments(argc,argv);
    std::vector<char *> pointers;for(auto &argument:arguments)pointers.push_back(argument.data());
    argc=int(pointers.size());pointers.push_back(nullptr);argv=pointers.data();
    bool smoke=false;
    for(int i=1;i<argc;++i) if(std::string(argv[i])=="--smoke-test" || std::string(argv[i])=="--smoke-frames") smoke=true;
    try {
        bool physicsDebug = false;
        int smokeFrames = 12;
        std::string screenshot;
        std::filesystem::path savesRoot,performanceCsv;
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            if (a == "--smoke-test")
                smoke = true;
            else if (a == "--smoke-frames" && i + 1 < argc) {
                smoke = true;
                smokeFrames = std::stoi(argv[++i]);
                if (smokeFrames < 12 || smokeFrames > 3600)
                    throw std::runtime_error("Use 12 a 3600 quadros.");
            } else if(a=="--performance-csv"&&i+1<argc)
                performanceCsv=std::filesystem::u8path(argv[++i]);
            else if (a == "--saves-dir" && i+1<argc)
                savesRoot=std::filesystem::absolute(std::filesystem::u8path(argv[++i]));
            else if (a == "--physics-debug")
                physicsDebug = true;
            else if (a == "--screenshot" && i + 1 < argc)
                screenshot = argv[++i];
            else
                throw std::runtime_error("Argumento desconhecido: " + a);
        }
        const auto folder = engine::applicationDirectory();
        engine::validateRuntimeContract(engine::applicationFile());
        const auto project = engine::ProjectDocument::load(folder / "game.json");
        engine::WindowConfig config;
        config.title = project.title;
        engine::Application app(config);
        const auto iconFile = folder / "Data/game-icon.png";
        if (std::filesystem::exists(iconFile)) {
            engine::ensureNativeFileAccess();
            engine::validateTexturePng(iconFile);
            Image icon = LoadImage(iconFile.u8string().c_str());
            if (!IsImageValid(icon)) throw std::runtime_error("Icone do jogo invalido.");
            SetWindowIcon(icon);
            UnloadImage(icon);
        }
        game::SceneGame game(project.startScene, !smoke,project.file.parent_path(),&project,savesRoot);
        if (physicsDebug)
            game.togglePhysicsDebug();
        const auto frames = app.run(game, smoke ? smokeFrames : 0);
        if(!performanceCsv.empty())game.exportPerformance(performanceCsv);
        if (!screenshot.empty())
            TakeScreenshot(screenshot.c_str());
        if (smoke) {
            if (frames != smokeFrames)
                throw std::runtime_error("Teste de exportacao interrompido.");
            std::cout << "EXPORTED_GAME_SMOKE_OK: " << smokeFrames << " frames\n";
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        // GUI executable: keep a readable diagnostic even when launched by double click.
        engine::reportStartupFailure(e.what(),!smoke);
        return 1;
    }
}
