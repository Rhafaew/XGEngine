#pragma once
#include "game/CharacterPose.hpp"
#include <vector>
namespace engine { class Scene; }
namespace game {
struct ExplorerPose;
enum class MixamoMotion { Walk, Run, Jump, CrouchIdle, CrouchDown, CrouchUp, Count };
struct MixamoClip {
    float fps=60, cycleDistance=0, phaseOffset=0, takeoff=0, apex=0, landing=0;
    bool looping=false;
    std::vector<CharacterSkinPose> frames;
    float duration() const { return (frames.size()-1)/fps; }
    CharacterSkinPose sample(float seconds) const;
};
const MixamoClip& mixamoClip(MixamoMotion motion);

// Owns playback only. The physical controller remains the sole source of travel.
class MixamoAnimator {
public:
    void update(Vector3 root, Vector3 velocity, bool grounded, bool swimming,
        float dt, const engine::Scene& scene, ExplorerPose& pose);
private:
    struct Support { Vector3 ankle{}; Vector3 heading{0,0,1}; bool active=false, released=false; };
    Support support_[2];
    CharacterSkinPose filtered_{};
    float phase_=0, time_=0, run_=0, previousCrouch_=0, launchSpeed_=5.42f;
    float jumpClock_=100, jumpWeight_=0;
    bool initialized_=false, wasGrounded_=true, rising_=false;
};
} // namespace game
