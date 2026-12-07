#pragma once
#include "raylib.h"
#include <array>
#include <filesystem>
#include <string>
#include <vector>
namespace engine {
enum class CharacterAnimationState { Idle, Walk, Run, Jump, CrouchIdle, CrouchWalk, Count };
constexpr int characterStateCount = int(CharacterAnimationState::Count);
const char *characterStateName(int state);
struct CharacterClipBinding {
    std::string clip;
    float rate = 1;
};
struct CharacterSettings {
    std::filesystem::path model;
    float height = 1.8f, yaw = 0, groundOffset = 0;
    float transition = .18f, walkSpeed = 1.8f, runSpeed = 4.8f;
    float jumpTakeoff = .15f, jumpApex = .5f, jumpLanding = .9f;
    bool footIK = true;
    std::array<CharacterClipBinding, characterStateCount> states;
};
struct CharacterClipInfo {
    std::string name;
    float duration = 0;
};
struct CharacterInfo {
    std::vector<CharacterClipInfo> clips;
    std::vector<std::string> bones;
    std::vector<int> parents;
    int hips = -1, head = -1;
    int leg[2][3]{{-1, -1, -1}, {-1, -1, -1}}; // thigh, shin, foot
    int vertices = 0, triangles = 0;
};
void validateCharacterSettings(const CharacterSettings &settings);
// Bounded CPU preflight; no external buffers/images, one humanoid skin, baked TRS clips.
CharacterInfo inspectCharacter(const std::filesystem::path &glb);
void validateCharacterBindings(const CharacterSettings &settings, const CharacterInfo &info);
CharacterSettings defaultCharacterSettings(const std::filesystem::path &glb, const CharacterInfo &info);
void copyCharacterResource(CharacterSettings &settings, const std::filesystem::path &folder);
} // namespace engine
