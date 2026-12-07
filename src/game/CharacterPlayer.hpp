#pragma once
#include "engine/CharacterResource.hpp"
#include "engine/Scene.hpp"
#include <memory>
namespace game {
// Owns GPU data and playback, never writes scene authoring settings.
class CharacterPlayer {
  public:
    explicit CharacterPlayer(const engine::CharacterSettings &settings);
    ~CharacterPlayer();
    CharacterPlayer(const CharacterPlayer &) = delete;
    CharacterPlayer &operator=(const CharacterPlayer &) = delete;
    void restartPlayback();
    void configure(const engine::CharacterSettings &settings);
    void update(Vector3 root, Vector3 forward, Vector3 velocity, bool grounded, float crouch, float dt,
                const engine::Scene &scene, bool swimming=false);
    void preview(int state, float seconds, Vector3 root, const engine::Scene &scene);
    void previewClip(const std::string &clip, float seconds, Vector3 root, const engine::Scene &scene);
    void draw(Shader shader) const;
    const engine::CharacterInfo &info() const { return info_; }
    float clipPhase() const { return clipPhase_; }
    const std::string &clipName() const { return settings_.states.at(state_).clip; }
    bool footContact(int side) const { return support_[side].active; }
    bool usesFootIK() const { return settings_.footIK; }
    int state() const { return state_; }
    Vector3 boneWorld(int bone) const;
    // Contacts crossed by the playback clock in the last update (before IK).
    // A grounded foot can be re-anchored while turning without another step.
    const std::vector<int> &footsteps() const { return footsteps_; }
    float height() const { return settings_.height; }
    const std::filesystem::path &resourcePath() const { return settings_.model; }

  private:
    engine::CharacterSettings settings_;
    engine::CharacterInfo info_;
    Model model_{};
    ModelAnimation *clips_ = nullptr;
    int clipCount_ = 0, state_ = -1;
    float clipPhase_=0;
    float clock_ = 0, fade_ = 1, launch_ = 5.42f;
    bool wasGrounded_ = true;
    float swim_=0,swimClock_=0;
    std::vector<Transform> pose_, local_, from_;
    std::vector<int> order_;
    struct Contact { float seconds; int side; };
    std::vector<std::vector<Contact>> contacts_;
    std::vector<int> footsteps_;
    void findContacts();
    float bindFloor_ = 0, bindHeight_ = 1, headTop_ = 0;
    mutable bool dirty_ = true;
    struct Support {
        Vector3 point{}, heading{};
        bool active = false;
    } support_[2];
    std::vector<Transform> sample(int state, float seconds, bool loop, float *phase=nullptr) const;
    void evaluate(int state, float seconds, Vector3 root, Vector3 forward, bool grounded, float crouch,
                  const engine::Scene &scene, float blend);
    void groundFeet(const engine::Scene &scene, Vector3 forward);
    void rotateSubtree(int bone, Quaternion delta, Vector3 pivot);
    void release();
};
} // namespace game
