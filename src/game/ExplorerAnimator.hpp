#pragma once

#include "engine/Scene.hpp"
#include "game/ExplorerRig.hpp"
#include "game/MixamoAnimator.hpp"

namespace game {

struct ExplorerFoot {
    Vector3 sole{}, normal{0, 1, 0}, forward{0, 0, 1};
    Vector3 bendForward{0, 0, 1};
    Vector3 hip{}, knee{}, ankle{};
    float pitch = 0;
    bool planted = true;
};

struct ExplorerPose {
    Vector3 forward{0, 0, 1};
    Quaternion pelvisRotation{0, 0, 0, 1}, chestRotation{0, 0, 0, 1}, headRotation{0, 0, 0, 1};
    Quaternion lumbarRotation{0, 0, 0, 1}, thoraxRotation{0, 0, 0, 1};
    Vector3 pelvis{}, lumbar{}, thorax{}, chest{}, neck{}, head{};
    Vector3 shoulder[2]{}, elbow[2]{}, hand[2]{};
    ExplorerFoot foot[2]{};
    float locomotion = 0, swimming = 0;
    float crouch = 0;
    CharacterSkinPose nativeSkin{};
    bool nativeValid = false;
    const char *clipMix = "Neutral Idle";
    float gaitPhase = 0, runWeight = 0;
    bool ankleContact[2]{};
};

// Animacao sem GPU: apoio de cada pe, trajetoria de passada e cinematica
// inversa de duas articulacoes. O desenho apenas consome esta pose.
class ExplorerAnimator {
public:
    void reset();
    void update(Vector3 root, Vector3 forward, Vector3 velocity, bool grounded,
        bool swimming, float dt, const engine::Scene& scene, float crouch = 0);
    const ExplorerPose& pose() const { return pose_; }
private:
    ExplorerPose pose_{};
    MixamoAnimator mixamo_;
    Vector3 plant_[2]{}, swingStart_[2]{}, swingTarget_[2]{}, plantForward_[2]{};
    bool planted_[2]{true, true};
    bool released_[2]{false, false};
    float lastPhase_[2]{}, liftoffPhase_[2]{};
    bool initialized_ = false, wasGrounded_ = true, hasPose_ = false;
    float phase_ = 0, blend_ = 0, air_ = 0, swim_ = 0, landing_ = 0, time_ = 0;
    float run_ = 0, turn_ = 0, armSwing_ = 0, height_ = 0;
    float heightVelocity_ = 0, landingVelocity_ = 0, airTime_ = 0;
    float forwardLean_ = 0, forwardLeanVelocity_ = 0, sideLean_ = 0, sideLeanVelocity_ = 0;
    bool jumping_ = false;
    Vector3 previousVelocity_{};
    float shoulderAngle_[2]{}, elbowAngle_[2]{.22f, .22f};
    Vector3 previousForward_{0, 0, 1};
};

struct LegSolution {
    Vector3 knee{}, ankle{};
    bool limited = false;
};
LegSolution solveLeg(Vector3 hip, Vector3 requestedAnkle, Vector3 forward);
// Maps the rest bone to its animated axis while keeping its front in the
// knee's bend plane; a shortest-arc rotation alone does not constrain twist.
Quaternion legRotation(Vector3 restDirection, Vector3 direction, Vector3 bendForward);

} // namespace game
