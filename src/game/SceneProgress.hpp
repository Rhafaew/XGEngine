#pragma once
#include "game/GameMenu.hpp"
#include "game/ProjectProgress.hpp"
#include <future>
namespace game {
struct ProgressInput {
  bool up = false, down = false, enter = false, escape = false, remove = false;
  bool click = false, mouseMoved = false;
  Vector2 mouse{}, size{};
  float wheel = 0;
};
// Shared save/load UI for the exported runtime and the editor's Play viewport.
class SceneProgress {
public:
  enum class Page { Main, Load, Delete, NewGame };
  void initialize(ProgressContext context, const std::filesystem::path &root,
                  SceneSession &session, SceneTravel &travel,
                  bool editor = false);
  void open(const engine::GameInterface &style = engine::defaultInterface());
  void close() { visible_ = false; }
  bool visible() const { return visible_; }
  bool exitRequested() const { return exit_; }
  bool listing() const { return listing_.valid(); }
  Page page() const { return page_; }
  const std::vector<ProgressEntry> &entries() const { return entries_; }
  const std::string &currentId() const { return id_; }
  const std::string &message() const { return message_; }
  const ProjectSaveLibrary *library() const { return library_.get(); }
  void save(const SceneSession &session, const SceneTravel &travel,
            bool copy = false);
  void load(const std::string &id, SceneSession &session, SceneTravel &travel,
            bool graphics = true);
  void remove(const std::string &id);
  void newGame(SceneSession &session, SceneTravel &travel,
               bool graphics = true);
  void update(const ProgressInput &input, SceneSession &session,
              SceneTravel &travel);
  void draw(int width, int height, Vector2 mouse,
            const engine::GameInterface &style = engine::defaultInterface(),
            float volume = .7f, bool preview = false,
            Page previewPage = Page::Main, int previewSelection = 0) const;

private:
  void refresh(bool background = false);
  std::future<std::vector<ProgressEntry>> listing_;
  void activate(SceneSession &session, SceneTravel &travel);
  const engine::UiCanvasScreen *customPauseScreen(const engine::GameInterface &style) const;
  std::optional<ProgressContext> context_;
  std::shared_ptr<ProjectSaveLibrary> library_;
  mutable std::unique_ptr<UiTheme> theme_;
  std::vector<ProgressEntry> entries_;
  LoadMenu list_;
  SaveDeleteMenu deletion_;
  std::string id_, message_;
  bool visible_ = false, exit_ = false, editor_ = false, confirmNew_ = false;
  Page page_ = Page::Main;
  int selected_ = 0;
  std::string customScreenId_;
};
} // namespace game
