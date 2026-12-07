#include "engine/Application.hpp"
#include "game/SandboxGame.hpp"
#include "game/SceneGame.hpp"

#include "raylib.h"

#include <exception>
#include <memory>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    bool smokeTest = false;
    int smokeFrames = 0;
    std::string screenshotPath;
    std::string preview;
    std::filesystem::path scenePath;
    std::string frameCaptureDirectory;
    std::filesystem::path savePath = game::SaveStore::defaultPath();
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--scene" && i + 1 < argc) {
            scenePath = std::filesystem::u8path(argv[++i]);
        } else if (argument == "--smoke-test") {
            smokeTest = true;
        } else if (argument == "--smoke-frames" && i + 1 < argc) {
            try {
                const std::string value = argv[++i];
                std::size_t parsed = 0;
                smokeFrames = std::stoi(value, &parsed);
                if (parsed != value.size() || smokeFrames < 12 || smokeFrames > 3600) throw std::invalid_argument("frames");
            } catch (const std::exception&) {
                std::cerr << "Use --smoke-frames com um inteiro entre 12 e 3600.\n";
                return 2;
            }
        } else if (argument == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (argument == "--capture-frames" && i + 1 < argc) {
            frameCaptureDirectory = argv[++i];
        } else if (argument == "--save-path" && i + 1 < argc) {
            savePath = argv[++i];
        } else if (argument == "--preview" && i + 1 < argc) {
            preview = argv[++i];
            if (preview != "character" && preview != "walk" && preview != "run" && preview != "walk-side" && preview != "run-side" && preview != "jump" && preview != "jump-cycle" && preview != "run-jump" && preview != "jump-coast" && preview != "jump-edge" && preview != "jump-125" && preview != "slope-jump" && preview != "short-hop" && preview != "air-steer" && preview != "fall" && preview != "coast" && preview != "shore" && preview != "turn" && preview != "slope" && preview != "pivot" && preview != "menu" && preview != "saves" && preview != "save-delete" && preview != "crouch" && preview != "crouch-walk" && preview != "crouch-cycle") {
                std::cerr << "Previa desconhecida: " << preview << '\n';
                return 2;
            }
        } else if (argument == "--help") {
            std::cout << "Uso: sandbox [--save-path arquivo] [--smoke-test [--smoke-frames 12..3600] [--screenshot caminho.png] [--capture-frames pasta] [--preview character|walk|run|walk-side|run-side|jump|jump-cycle|run-jump|jump-coast|jump-edge|jump-125|slope-jump|short-hop|air-steer|fall|coast|shore|turn|slope|pivot|menu|saves|save-delete|crouch|crouch-walk|crouch-cycle]]\n";
            return 0;
        } else {
            std::cerr << "Argumento desconhecido ou incompleto: " << argument << '\n';
            return 2;
        }
    }
    if ((!screenshotPath.empty() || !preview.empty() || !frameCaptureDirectory.empty() || smokeFrames != 0) && !smokeTest) {
        std::cerr << "Use --screenshot, --capture-frames, --preview e --smoke-frames junto com --smoke-test.\n";
        return 2;
    }

    try {
        engine::Application application;
        std::unique_ptr<engine::Game> instance;
        if(scenePath.empty()) instance=std::make_unique<game::SandboxGame>(!smokeTest,preview,savePath);
        else instance=std::make_unique<game::SceneGame>(scenePath,!smokeTest);
        auto& game=*instance;
        const int frameLimit = smokeTest ? (smokeFrames > 0 ? smokeFrames : (frameCaptureDirectory.empty() ? 12 : 120)) : 0;
        const int frames = application.run(game, frameLimit, frameCaptureDirectory);
        if (smokeTest) {
            if (frames != frameLimit) {
                std::cerr << "Teste interrompido antes de renderizar " << frameLimit << " frames.\n";
                return 1;
            }
            if (!screenshotPath.empty()) TakeScreenshot(screenshotPath.c_str());
            std::cout << "SMOKE_TEST_OK: janela, cena e HUD renderizados por " << frames << " frames.\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "Erro: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
