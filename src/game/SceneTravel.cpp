#include "game/SceneTravel.hpp"
#include <stdexcept>
#include <chrono>
namespace game {
void SceneTravel::begin(const engine::SceneDocument &initial,
                        const std::filesystem::path &file,
                        const std::filesystem::path &root) {
  (void)engine::connectedScenes(initial, file, root);
  const auto path = engine::sceneConnectionPath(file, root);
  clear();
  root_ = root;
  current_ = path;
}
namespace {
using Clock = std::chrono::steady_clock;
double milliseconds(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
}
SceneTravel::Destination SceneTravel::prepare(const engine::BehaviorAction &action,
                                             const std::filesystem::path &root) {
  const auto start = Clock::now();
  Destination dest;
  dest.target = engine::sceneConnectionPath(action.scene, root);
  dest.document = engine::SceneDocument::load(dest.target);
  if (!dest.document.prefabId.empty())
    throw std::runtime_error("Destino e um prefab, escolha uma cena.");
  engine::preflightBehaviors(dest.document);
  dest.arrival = engine::sceneArrival(dest.document, action.entry);
  dest.media = SceneSession::prepareMedia(dest.document);
  dest.timings.readMs = milliseconds(start);
  const auto collisionsStart = Clock::now();
  dest.collisions = engine::sceneCollisions(dest.document, false);
  dest.timings.collisionMs = milliseconds(collisionsStart);
  return dest;
}
void SceneTravel::queue(const engine::BehaviorAction &action) {
  if (loading()) throw std::logic_error("Transicao em andamento.");
  pending_ = action;
  started_ = Clock::now();
}
bool SceneTravel::process(SceneSession &session, bool graphics) {
  if (pending_) return advance(session, graphics, !graphics);
  if (auto request = session.takeTravelRequest()) queue(*request);
  return false;
}
bool SceneTravel::go(SceneSession &session, const engine::BehaviorAction &action, bool graphics) {
  queue(action);
  return advance(session, graphics, true);
}
bool SceneTravel::advance(SceneSession &session, bool graphics, bool synchronous) {
  try {
    if (current_.empty()) throw std::runtime_error("Inicie o teste antes de trocar de cena.");
    if (!destination_) {
      if (synchronous) destination_ = prepare(*pending_, root_);
      else {
        if (!worker_.valid()) {
          worker_ = std::async(std::launch::async, &SceneTravel::prepare, *pending_, root_);
          return false;
        }
        if (worker_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        destination_ = worker_.get();
      }
    }
    auto &dest = *destination_;
    if (graphics && !candidate_) {
      const auto start = Clock::now();
      candidate_ = std::make_unique<engine::SceneRenderer>();
      candidate_->load(dest.document);
      dest.timings.graphicsMs = milliseconds(start);
      if (!synchronous) return false;
    }
    const auto start = Clock::now();
    auto previous = session.visit();
    const auto found = visits_.find(dest.target);
    const SceneVisit *restore = dest.target == current_ ? &previous :
                                found == visits_.end() ? nullptr : &found->second;
    if (!visits_.count(current_) && visits_.size() >= 64)
      throw std::runtime_error("Limite de 64 cenas visitadas.");
    auto key = sceneKey(dest.target);
    session.reset(dest.document, dest.collisions, &dest.arrival, restore, nullptr, &dest.media);
    visits_[current_] = std::move(previous);
    current_ = std::move(dest.target);
    session.sceneKey(std::move(key));
    renderer_ = std::move(candidate_);
    dest.timings.sessionMs = milliseconds(start);
    dest.timings.totalMs = milliseconds(started_);
    timings_ = dest.timings;
    error_.clear();
    discard();
    return true;
  } catch (const std::exception &e) {
    session.rejectTravel();
    error_ = std::string("Transicao cancelada (") + pending_->scene.filename().u8string() + "): " + e.what();
    discard();
    return false;
  }
}
void SceneTravel::discard() {
  worker_ = {};
  destination_.reset();
  candidate_.reset();
  pending_.reset();
}
void SceneTravel::clear() {
  timings_={};
  visits_.clear();
  names_.clear();
  renderer_.reset();
  current_.clear();
  root_.clear();
  error_.clear();
  discard();
}
std::string SceneTravel::sceneKey(const std::filesystem::path &file) const {
  const auto key = engine::sceneConnectionPath(file, root_);
  const auto found = names_.find(key);
  return found == names_.end()
             ? key.lexically_relative(
                      engine::sceneConnectionPath(root_ / "key.json", root_)
                          .parent_path())
                   .generic_u8string()
             : found->second;
}
std::map<std::filesystem::path, SceneVisit>
SceneTravel::visits(const SceneSession &session) const {
  if (loading())
    throw std::runtime_error("Espere terminar a transicao antes de salvar.");
  auto out = visits_;
  out[current_] = session.visit();
  return out;
}
void SceneTravel::restart(SceneSession &session,
                          const engine::SceneDocument &document,
                          const std::filesystem::path &file, bool graphics) {
  const auto target = engine::sceneConnectionPath(file, root_);
  std::unique_ptr<engine::SceneRenderer> renderer;
  if (graphics) {
    renderer = std::make_unique<engine::SceneRenderer>();
    renderer->load(document);
  }
  const auto volume = session.audioVolume();
  session.reset(document, engine::sceneCollisions(document));
  session.audioVolume(volume);
  visits_.clear();
  current_ = target;
  renderer_ = std::move(renderer);
  session.sceneKey(sceneKey(current_));
  error_.clear();
  discard();
}
void SceneTravel::restore(SceneSession &session,
                          const engine::SceneDocument &document,
                          const std::filesystem::path &file,
                          std::map<std::filesystem::path, SceneVisit> visits,
                          const PlayerProgress &progress, bool graphics) {
  const auto target = engine::sceneConnectionPath(file, root_);
  if (!visits.count(target))
    throw std::runtime_error("Save sem estado da cena atual.");
  std::unique_ptr<engine::SceneRenderer> renderer;
  if (graphics) {
    renderer = std::make_unique<engine::SceneRenderer>();
    renderer->load(document);
  }
  const auto arrival = engine::sceneArrival(document, {});
  session.reset(document, engine::sceneCollisions(document), &arrival,
                &visits.at(target), &progress);
  visits_ = std::move(visits);
  current_ = target;
  renderer_ = std::move(renderer);
  session.sceneKey(sceneKey(current_));
  error_.clear();
  discard();
}
void SceneTravel::drawHud(int width, int height) const {
  if (pending_) {
    DrawRectangle(0, 0, width, height, Fade(BLACK, .6f));
    const char *message = "Carregando cena...";
    DrawText(message, (width - MeasureText(message, 24)) / 2, height / 2, 24,
             RAYWHITE);
    return;
  }
  if (error_.empty() || width < 200 || height < 160)
    return;
  DrawRectangle(12, 48, width - 24, 62, Fade(BLACK, .85f));
  auto text = error_;
  while (!text.empty() && MeasureText(text.c_str(), 16) > width - 44)
    text.pop_back();
  DrawText(text.c_str(), 22, 58, 16, ORANGE);
  DrawText("A cena atual foi preservada. Corrija o destino e tente novamente.",
           22, 84, 14, LIGHTGRAY);
}
} // namespace game
