#pragma once
#include "raylib.h"
#include <array>
namespace game {
struct CharacterJointPose {
    Vector3 position{};
    Quaternion rotation{0,0,0,1}; // World rotation relative to the bind pose.
};
using CharacterSkinPose = std::array<CharacterJointPose,20>;
} // namespace game
