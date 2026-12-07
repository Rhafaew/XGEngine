#pragma once
#include "engine/CharacterController.hpp"
namespace game {
inline engine::CharacterConfig explorationMovement() {
    engine::CharacterConfig config;
    config.walkSpeed = 1.8f;
    config.sprintSpeed = 5;
    config.crouchSpeed = 1;
    return config;
}
} // namespace game
