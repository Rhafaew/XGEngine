#pragma once

#include <string>
#include "engine/Performance.hpp"

namespace engine {

// O jogo fornece as regras; a engine controla a janela e o ciclo de frames.
class Game {
public:
    virtual ~Game() = default;
    virtual void update(float deltaTime) = 0;
    virtual void draw() const = 0;
    virtual bool wantsToQuit() const { return false; }
    virtual bool requestClose() { return true; }
    virtual void frameMeasured(FrameSample) {}
};

struct WindowConfig {
    int width = 1280;
    int height = 800;
    std::string title = "Vale do Explorador";
};

class Application {
public:
    explicit Application(const WindowConfig& config = {});
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    int run(Game& game, int frameLimit = 0, const std::string& frameCaptureDirectory = {});
};

} // namespace engine
