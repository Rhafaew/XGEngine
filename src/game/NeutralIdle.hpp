#pragma once
#include "game/ExplorerAnimator.hpp"
#include "game/CharacterPose.hpp"
#include <vector>

namespace game {
// GPU-independent clip sampling and retargeting, shared by drawing and tests.
class NeutralIdle {
public:
    NeutralIdle();
    CharacterSkinPose sample(float seconds) const;
    float duration() const { return (frames_.size()-1)/fps_; }
    std::size_t frameCount() const { return frames_.size(); }
private:
    float fps_ = 30;
    std::vector<CharacterSkinPose> frames_;
};
const NeutralIdle& neutralIdle();
CharacterSkinPose proceduralSkinPose(const ExplorerPose& pose, const std::array<Vector3,20>& rest);
CharacterSkinPose characterSkinPose(const ExplorerPose& pose, const std::array<Vector3,20>& rest);
} // namespace game
