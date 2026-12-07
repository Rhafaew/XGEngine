#include "game/SceneGame.hpp"
#include <algorithm>
#include <array>
namespace game {
SceneGame::SceneGame(const std::filesystem::path &file, bool interactive,
                     const std::filesystem::path &root,
                     const engine::ProjectDocument *project,
                     const std::filesystem::path &savesRoot)
    : document_(engine::SceneDocument::load(file)), interactive_(interactive) {
  initial_ = file;
  root_ = root.empty() ? file.parent_path() : root;
  travel_.begin(document_, file, root_);
  renderer_.load(document_);
  if (project) session_.controls=project->controls;
  session_.reset(document_, renderer_.collisions(document_));
  progress_.initialize(ProgressContext::create(document_, file, root_, project),
                       savesRoot.empty() ? ProjectSaveLibrary::defaultRoot()
                                         : savesRoot,
                       session_, travel_);
  session_.enableAudio(interactive_);
  if (interactive_) {
    progress_.open(session_.interface());
    paused_ = true;
    EnableCursor();
  }
}
SceneGame::~SceneGame() { EnableCursor(); }
void SceneGame::update(float dt) {
  std::array<bool, 512> keys{};
  for (int key = GetKeyPressed(); key; key = GetKeyPressed())
    if (key >= 0 && key < 512)
      keys[key] = true;
  const auto pressed = [&](int key) { return IsKeyPressed(key) || keys[key]; };
  if (interactive_ && !IsWindowFocused()) {
    if (session_.inventoryOpen()) session_.toggleInventory();
    if (!progress_.visible()) progress_.open(session_.interface());
    paused_=true;
    session_.pauseAudio(true);
    EnableCursor();
    lookWarmup_=3;
    return;
  }
  if (interactive_ && !progress_.visible() &&
      (pressed(KEY_ESCAPE) || pressed(KEY_F8))) {
    if (session_.inventoryOpen() && pressed(KEY_ESCAPE)) {
      session_.toggleInventory();
      DisableCursor();
      lookWarmup_ = 3;
      return;
    }
    if (session_.inventoryOpen())
      session_.toggleInventory();
    if (!travel_.loading()) {
      progress_.open(session_.interface());
      paused_ = true;
      session_.pauseAudio(true);
      EnableCursor();
      return;
    }
  }
  paused_ = progress_.visible();
  if(interactive_&&pressed(KEY_F7))performanceOpen_=!performanceOpen_;
  if (interactive_ && pressed(KEY_F4))
    audioPanel_ = !audioPanel_;
  session_.pauseAudio(paused_ || session_.inventoryOpen());
  if (paused_) {
    if (pressed(KEY_MINUS))
      session_.audioVolume(session_.audioVolume() - .05f);
    if (pressed(KEY_EQUAL))
      session_.audioVolume(session_.audioVolume() + .05f);
    if (pressed(KEY_M))
      session_.audioVolume(session_.audioVolume() > 0 ? 0 : .7f);
    ProgressInput input;
    input.up = pressed(KEY_UP) || pressed(KEY_LEFT);
    input.down = pressed(KEY_DOWN) || pressed(KEY_RIGHT);
    input.enter = pressed(KEY_ENTER);
    input.escape = pressed(KEY_ESCAPE) || pressed(KEY_F8);
    input.remove = pressed(KEY_DELETE);
    input.mouse = GetMousePosition();
    input.size = {float(GetScreenWidth()), float(GetScreenHeight())};
    input.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const auto delta = GetMouseDelta();
    input.mouseMoved = delta.x != 0 || delta.y != 0;
    input.wheel = GetMouseWheelMove();
    progress_.update(input, session_, travel_);
    paused_ = progress_.visible();
    if (progress_.exitRequested())
      quit_ = true;
    else if (!paused_) {
      DisableCursor();
      lookWarmup_ = 3;
      session_.pauseAudio(false);
    }
    return;
  }
  if (interactive_ && audioPanel_ && !session_.inventoryOpen()) {
    if (pressed(KEY_MINUS) || pressed(KEY_LEFT))
      session_.audioVolume(session_.audioVolume() - .05f);
    if (pressed(KEY_EQUAL) || pressed(KEY_RIGHT))
      session_.audioVolume(session_.audioVolume() + .05f);
    if (pressed(KEY_M))
      session_.audioVolume(session_.audioVolume() > 0 ? 0 : .7f);
  }
  if (interactive_ && !travel_.loading() && session_.controls.pressed(engine::Action::Inventory, pressed)) {
    session_.toggleInventory();
    session_.pauseAudio(session_.inventoryOpen());
    if (session_.inventoryOpen())
      EnableCursor();
    else {
      DisableCursor();
      lookWarmup_ = 3;
    }
    return;
  }
  if (session_.inventoryOpen()) {
    session_.inventoryKey(int(pressed(KEY_RIGHT))-int(pressed(KEY_LEFT)),int(pressed(KEY_DOWN))-int(pressed(KEY_UP)),pressed(KEY_ENTER));
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
      session_.inventoryClick(GetMousePosition(), {float(GetScreenWidth()),
                                                   float(GetScreenHeight())});
    return;
  }
  if (travel_.loading()) {
    if (travel_.process(session_))
      lookWarmup_ = 3;
    return;
  }
  if (pressed(KEY_F3))
    session_.togglePhysicsDebug();
  if (interactive_ && pressed(KEY_F6))
    session_.toggleBehaviorDebug();
  session_.browseBehaviorDebug(int(pressed(KEY_PAGE_DOWN))-int(pressed(KEY_PAGE_UP)),
      int(pressed(KEY_LEFT))-int(pressed(KEY_RIGHT)));
  engine::MovementInput input{};
  if (interactive_) {
    input=session_.controls.movement(pressed);
  }
  const auto look =
      interactive_ && lookWarmup_ <= 0 ? GetMouseDelta() : Vector2{};
  if (lookWarmup_ > 0)
    --lookWarmup_;
  session_.update(dt, input, look, interactive_ ? GetMouseWheelMove() : 0,
                  interactive_ && session_.controls.pressed(engine::Action::Camera, pressed),
                  interactive_ && session_.controls.pressed(engine::Action::Interact, pressed));
  if (travel_.process(session_))
    lookWarmup_ = 3;
}
void SceneGame::draw() const {
  const auto &document = session_.renderDocument();
  auto &renderer = travel_.renderer() ? *travel_.renderer() : renderer_;
  ClearBackground(document.background);
  const auto camera = session_.camera();
  renderer.prepareLighting(session_.renderDocument(), camera, false,
                           [&](Shader shader) { session_.draw(shader, true); });
  BeginMode3D(camera);
  renderer.draw(session_.renderDocument(), camera.position);
  session_.draw(renderer.shader());
  renderer.finishLighting();
  renderer.drawWater(session_.renderDocument(), camera, session_.elapsed());
  if(session_.physicsDebug()){renderer.drawCollisions(document);session_.drawPlayerCollider();}
  EndMode3D();
  renderer.waterOverlay(session_.renderDocument(), camera, GetScreenWidth(),
                        GetScreenHeight());
  session_.drawPhysicsDebug(GetScreenWidth(), GetScreenHeight());
  if (!paused_)
    session_.drawBehaviorHud(GetScreenWidth(), GetScreenHeight());
  if (audioPanel_ && !paused_) {
    DrawRectangle(18, 54, 410, 78, Fade(BLACK, .72f));
    DrawText(
        TextFormat("Volume: %i%%", int(session_.audioVolume() * 100 + .5f)), 30,
        64, 20, RAYWHITE);
    DrawText("- / +  Ajustar    M  Silenciar    F4  Fechar", 30, 98, 16,
             LIGHTGRAY);
  }
  if (!session_.audioError().empty())
    DrawText(session_.audioError().c_str(), 24, GetScreenHeight() - 84, 16,
             ORANGE);
  travel_.drawHud(GetScreenWidth(), GetScreenHeight());
  if (!paused_)
    session_.drawInventory(GetScreenWidth(), GetScreenHeight(),
                           GetMousePosition());
  if(performanceOpen_) {
    const auto s=history_.summary();const auto r=renderer.resourceStats();const auto d=renderer.drawStats();
    const int x=std::max(12,GetScreenWidth()-520);
    DrawRectangle(x,18,500,176,Fade(BLACK,.85f));
    DrawText("DESEMPENHO | F7 fechar",x+12,28,18,RAYWHITE);
    DrawText(TextFormat("Quadro %.2f ms | p95 %.2f ms | %.1f FPS",s.averageMs,s.p95Ms,s.averageMs>0?1000/s.averageMs:0),x+12,57,16,RAYWHITE);
    DrawText(TextFormat("CPU logica %.2f | desenho %.2f | espera %.2f ms",s.updateMs,s.drawMs,s.presentMs),x+12,81,16,LIGHTGRAY);
    DrawText(TextFormat("Modelos %i visiveis / %i descartados | %i malhas",int(d.visible),int(d.culled),int(d.meshes)),x+12,105,16,LIGHTGRAY);
    DrawText(TextFormat("Estaticos %i modelos / %i texturas | GPU est. %.1f MiB",int(r.models),int(r.textures),r.gpuBytes/(1024.0*1024)),x+12,129,16,LIGHTGRAY);
    DrawText("Tempos CPU / ritmo com espera. F3: colisoes 3D.",x+12,157,16,SKYBLUE);
  }
  progress_.draw(GetScreenWidth(), GetScreenHeight(), GetMousePosition(),session_.interface(),session_.audioVolume());

}
} // namespace game
