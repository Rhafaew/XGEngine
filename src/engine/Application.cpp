#include "engine/Application.hpp"

#include "raylib.h"

#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace engine {

Application::Application(const WindowConfig& config) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(config.width, config.height, config.title.c_str());
    if (!IsWindowReady()) {
        throw std::runtime_error("Nao foi possivel criar a janela OpenGL.");
    }
    SetWindowMinSize(960, 640);
    SetExitKey(KEY_NULL); // Escape e tratado pelo jogo para liberar o mouse.
    SetTargetFPS(120);
}

Application::~Application() {
    EnableCursor();
    CloseWindow();
}

int Application::run(Game& game, int frameLimit, const std::string& frameCaptureDirectory) {
    if (!frameCaptureDirectory.empty()) std::filesystem::create_directories(frameCaptureDirectory);
    int frames = 0;
    double frameMilliseconds = 0;
    double drawingMilliseconds = 0;
    float slowestFrame = 0;
    int timedFrames = 0;
    const int warmupFrames = std::min(30, frameLimit / 4);
    while (!game.wantsToQuit() && (frameLimit == 0 || frames < frameLimit)) {
        if (WindowShouldClose() && game.requestClose()) break;
        // Evita um salto enorme na simulacao ao arrastar ou recuperar a janela.
        const float deltaTime = frameLimit > 0 ? 1.0f / 60 : std::clamp(GetFrameTime(), 0.0f, 0.1f);
        const auto frameStart=GetTime();
        game.update(deltaTime);
        const auto updateEnd=GetTime();
        if (game.wantsToQuit()) break;
        BeginDrawing();
        const double drawStart = GetTime();
        game.draw();
        const auto drawEnd=GetTime();
        const double drawDuration = (drawEnd - drawStart) * 1000;
        EndDrawing();
        const auto frameEnd=GetTime();
        game.frameMeasured({(frameEnd-frameStart)*1000,(updateEnd-frameStart)*1000,
                            drawDuration,(frameEnd-drawEnd)*1000});
        ++frames;
        // Smoke tests report steady frames, excluding shader/mesh warm-up.
        // Capture IO happens after this measurement and is not render timing.
        if (frameLimit > 0 && frames > warmupFrames && frameCaptureDirectory.empty()) {
            const float milliseconds = GetFrameTime() * 1000;
            frameMilliseconds += milliseconds;
            drawingMilliseconds += drawDuration;
            slowestFrame = std::max(slowestFrame, milliseconds);
            ++timedFrames;
        }
        if (!frameCaptureDirectory.empty()) {
            const auto path = std::filesystem::path(frameCaptureDirectory) / TextFormat("%04i.png", frames);
            TakeScreenshot(path.string().c_str());
        }
    }
    if (timedFrames > 0)
        TraceLog(LOG_INFO, "SMOKE_TIMING: %i frames, average %.2f ms, max %.2f ms (includes frame pacing), draw submission %.2f ms",
            timedFrames, frameMilliseconds / timedFrames, slowestFrame, drawingMilliseconds / timedFrames);
    return frames;
}

} // namespace engine
