#include "game/ExplorerAnimator.hpp"
#include "engine/CollisionWorld.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace game {
namespace {
float ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float approach(float a, float b, float speed, float dt) { return Lerp(a, b, 1 - std::exp(-speed * dt)); }
// Exact critically damped response: stable at different frame rates, with
// continuous velocity through changes of support and acceleration.
void spring(float &value, float &velocity, float target, float frequency, float dt) {
    const float delta = value - target;
    const float c = velocity + frequency * delta;
    const float decay = std::exp(-frequency * dt);
    value = target + (delta + c * dt) * decay;
    velocity = (velocity - frequency * c * dt) * decay;
}
float yawBetween(Vector3 from, Vector3 to) {
    return std::atan2(from.z * to.x - from.x * to.z, from.x * to.x + from.z * to.z);
}
Vector3 yawOffset(Vector3 f, float angle) {
    const float yaw = std::atan2(f.x, f.z) + angle;
    return {std::sin(yaw), 0, std::cos(yaw)};
}
Vector3 limitYaw(Vector3 direction, Vector3 reference, float limit) {
    return yawOffset(reference, std::clamp(yawBetween(reference, direction), -limit, limit));
}
Quaternion orientation(Vector3 forward, float twist, float pitch, float roll) {
    const auto yaw = QuaternionFromAxisAngle({0, 1, 0}, std::atan2(forward.x, forward.z) + twist);
    return QuaternionMultiply(yaw, QuaternionMultiply(QuaternionFromAxisAngle({1, 0, 0}, pitch),
                                                      QuaternionFromAxisAngle({0, 0, 1}, roll)));
}
Vector3 ground(Vector3 target, float ceiling, const engine::Scene &scene, Vector3 *normal = nullptr,
               bool *supported = nullptr) {
    float height = scene.terrain ? scene.terrain->heightAt(target.x, target.z) : -1000.0f;
    Vector3 up = scene.terrain ? scene.terrain->normalAt(target.x, target.z) : Vector3{0, 1, 0};
    if (height > ceiling) {
        height = -1000.0f;
        up = {0, 1, 0};
    }
    if (scene.collisionWorld) {
        const auto hit = scene.collisionWorld->raycast({{target.x, ceiling, target.z}, {0, -1, 0}}, 1.17f);
        height = hit.hit ? hit.point.y : -1000;
        up = hit.hit ? hit.normal : Vector3{0, 1, 0};
    }
    for (const auto &solid : scene.solids) {
        if (scene.collisionWorld)
            break;
        const auto &b = solid.bounds;
        if (target.x >= b.min.x && target.x <= b.max.x && target.z >= b.min.z && target.z <= b.max.z &&
            b.max.y <= ceiling && b.max.y > height) {
            height = b.max.y;
            up = {0, 1, 0};
        }
    }
    // A janela de consulta depende do corpo, nunca da altura do resultado
    // anterior. Reconsultar um alvo nao pode elevar/abaixar sua altura em loop.
    const bool found = height >= ceiling - 1.17f;
    if (!found) {
        height = ceiling - 1.17f;
        up = {0, 1, 0};
    }
    target.y = height + 0.012f;
    if (normal)
        *normal = up;
    if (supported)
        *supported = found;
    return target;
}
} // namespace

LegSolution solveLeg(Vector3 hip, Vector3 requestedAnkle, Vector3 forward) {
    constexpr float thigh = explorerThighLength, shin = explorerShinLength;
    const Vector3 delta = Vector3Subtract(requestedAnkle, hip);
    const float requestedDistance = Vector3Length(delta);
    const float distance =
        std::clamp(requestedDistance, std::abs(thigh - shin) + 0.002f, thigh + shin - 0.002f);
    const Vector3 axis =
        requestedDistance > 0.00001f ? Vector3Scale(delta, 1 / requestedDistance) : Vector3{0, -1, 0};
    Vector3 pole = Vector3Subtract(forward, Vector3Scale(axis, Vector3DotProduct(forward, axis)));
    if (Vector3LengthSqr(pole) < 0.0001f)
        pole = Vector3CrossProduct(axis, {1, 0, 0});
    if (Vector3LengthSqr(pole) < 0.0001f)
        pole = Vector3CrossProduct(axis, {0, 0, 1});
    pole = Vector3Normalize(pole);
    const float along = (thigh * thigh - shin * shin + distance * distance) / (2 * distance);
    return {Vector3Add(hip, Vector3Add(Vector3Scale(axis, along),
                                       Vector3Scale(
                                           pole, std::sqrt(std::max(0.0f, thigh * thigh - along * along))))),
            Vector3Add(hip, Vector3Scale(axis, distance)), std::abs(distance - requestedDistance) > 0.00001f};
}

Quaternion legRotation(Vector3 restDirection, Vector3 direction, Vector3 bendForward) {
    const auto frame = [](Vector3 axis, Vector3 pole) {
        axis = Vector3Normalize(axis);
        Vector3 front = Vector3Subtract(pole, Vector3Scale(axis, Vector3DotProduct(pole, axis)));
        if (Vector3LengthSqr(front) < .0001f)
            front = Vector3CrossProduct(axis, {1, 0, 0});
        if (Vector3LengthSqr(front) < .0001f)
            front = Vector3CrossProduct(axis, {0, 0, 1});
        front = Vector3Normalize(front);
        const auto up = Vector3Negate(axis);
        const auto right = Vector3Normalize(Vector3CrossProduct(up, front));
        Matrix m = MatrixIdentity();
        m.m0 = right.x;
        m.m1 = right.y;
        m.m2 = right.z;
        m.m4 = up.x;
        m.m5 = up.y;
        m.m6 = up.z;
        m.m8 = front.x;
        m.m9 = front.y;
        m.m10 = front.z;
        return QuaternionFromMatrix(m);
    };
    return QuaternionNormalize(
        QuaternionMultiply(frame(direction, bendForward), QuaternionInvert(frame(restDirection, {0, 0, 1}))));
}

void ExplorerAnimator::reset() { *this = ExplorerAnimator{}; }

void ExplorerAnimator::update(Vector3 root, Vector3 forward, Vector3 velocity, bool grounded, bool swimming,
                              float dt, const engine::Scene &scene, float crouch) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    const Vector3 f = Vector3LengthSqr({forward.x, 0, forward.z}) > 0.0001f
                          ? Vector3Normalize(Vector3{forward.x, 0, forward.z})
                          : Vector3{0, 0, 1};
    const Vector3 right{f.z, 0, -f.x};
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    const Vector3 travel = speed > 0.001f ? Vector3{velocity.x / speed, 0, velocity.z / speed} : f;
    run_ = approach(run_, ease((speed - 4.0f) / 3.0f), 7, dt);
    const float run = run_;
    const float yawDelta =
        std::atan2(Vector3CrossProduct(previousForward_, f).y, Vector3DotProduct(previousForward_, f));
    turn_ = approach(turn_, initialized_ && dt > 0 ? std::clamp(yawDelta / dt, -4.0f, 4.0f) : 0, 6, dt);
    previousForward_ = f;
    crouch = std::clamp(crouch, 0.0f, 1.0f) * (swimming ? 0 : 1);
    const float stride = Lerp(Lerp(1.75f, 2.80f, run), 0.95f, crouch);
    time_ += dt;
    blend_ = approach(blend_, std::clamp(speed / 1.2f, 0.0f, 1.0f), 10, dt);
    air_ = approach(air_, !grounded && !swimming ? 1.0f : 0.0f, 14, dt);
    swim_ = approach(swim_, swimming ? 1.0f : 0.0f, 5, dt);
    if (hasPose_ && grounded && !wasGrounded_) {
        if (!swimming)
            landingVelocity_ += 5.5f * std::clamp(-previousVelocity_.y / 8, 0.0f, 1.0f);
        initialized_ = false;
    }
    spring(landing_, landingVelocity_, 0, 16, dt);
    if (swimming) {
        landing_ = landingVelocity_ = 0;
    }
    if (grounded || swimming) {
        airTime_ = 0;
        jumping_ = false;
    } else {
        if (wasGrounded_ || (hasPose_ && previousVelocity_.y <= 0 && velocity.y > 1)) {
            airTime_ = 0;
            jumping_ = hasPose_ && velocity.y > 1;
        }
        airTime_ += dt;
    }
    const float launch = jumping_ ? std::exp(-airTime_ / .10f) : 0;
    const float apex = std::exp(-std::pow(velocity.y / 2.8f, 2));
    bool supportBelow = false;
    const auto landingGround = ground(root, root.y + .52f, scene, nullptr, &supportBelow);
    const float landingReach = !grounded && supportBelow
                                   ? ease(1 - std::max(0.0f, root.y - landingGround.y) / .55f) *
                                         std::clamp(-velocity.y / 3, 0.0f, 1.0f)
                                   : 0;
    const float tuck =
        (jumping_ ? ease((airTime_ - .08f) / .15f) : .25f) * (1 - landingReach) * (.6f + .4f * apex);
    // Velocity changes impart an impulse to the body, independent of dt.
    // Clamping an acceleration for one frame made starts weaker at high FPS.
    if (hasPose_ && dt > 0 && grounded) {
        const auto velocityChange = Vector3Subtract(velocity, previousVelocity_);
        forwardLeanVelocity_ += std::clamp(Vector3DotProduct(velocityChange, f), -8.0f, 8.0f) * .45f;
        sideLeanVelocity_ -= std::clamp(Vector3DotProduct(velocityChange, right), -8.0f, 8.0f) * .28f;
    }
    spring(forwardLean_, forwardLeanVelocity_, 0, 12, dt);
    spring(sideLean_, sideLeanVelocity_, 0, 12, dt);
    previousVelocity_ = velocity;
    wasGrounded_ = grounded;
    phase_ += grounded ? speed * dt / stride : dt * (swimming ? 0.75f : 0.25f);
    phase_ -= std::floor(phase_);
    // Running spends less of the cycle on the ground, instead of playing a
    // walking shuffle faster. The support distance stays within leg reach.
    const float stance = Lerp(0.56f, 0.34f, run);
    const float supportTime = stride * stance / std::max(speed, .1f);
    const float curveLead = std::clamp(turn_ * speed * supportTime * supportTime * .125f, -.12f, .12f);
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const Vector3 rest = Vector3Add(root, Vector3Scale(right, side * 0.12f));
        // Aim for the middle of the coming support on the curved trajectory,
        // so the inside foot lands wider before the pelvis turns past it.
        const Vector3 landingRest = Vector3Add(rest, Vector3Scale(right, curveLead));
        if (!initialized_) {
            plant_[i] = ground(rest, root.y + 0.52f, scene);
            plantForward_[i] = f;
            swingStart_[i] = swingTarget_[i] = plant_[i];
            pose_.foot[i].sole = plant_[i];
            planted_[i] = true;
            released_[i] = false;
            pose_.foot[i].forward = f;
        }
        // Um unico relogio mantem as pernas separadas por meio ciclo. Corrigir
        // um apoio nunca pode reiniciar sua fase e sincronizar os dois pes.
        const float phase = std::fmod(phase_ + i * 0.5f, 1.0f);
        if (phase < lastPhase_[i] || speed < .05f)
            released_[i] = false;
        lastPhase_[i] = phase;
        const bool scheduledStance = phase < stance || speed < .05f;
        if (scheduledStance && planted_[i] && speed >= .05f && initialized_) {
            const float lateral = side * Vector3DotProduct(Vector3Subtract(plant_[i], root), right);
            const bool twisted = std::abs(yawBetween(f, plantForward_[i])) > 24 * DEG2RAD;
            const bool crossed = lateral < .025f || lateral > .32f;
            if (twisted || crossed) {
                released_[i] = true;
                liftoffPhase_[i] = phase;
            }
        }
        const bool stanceNow = scheduledStance && !released_[i];
        auto &foot = pose_.foot[i];
        foot.pitch = 0;
        if (stanceNow && !planted_[i]) {
            // Apoia onde o pe realmente chegou, nao no destino previsto antes
            // de uma curva, parada ou colisao.
            plant_[i] = ground(foot.sole, root.y + 0.52f, scene);
            plantForward_[i] = f;
        } else if (!stanceNow && planted_[i]) {
            swingStart_[i] = foot.sole;
            if (!released_[i])
                liftoffPhase_[i] = stance;
            // O destino acompanha o avanco esperado do corpo durante o balanco.
            swingTarget_[i] =
                Vector3Add(landingRest, Vector3Scale(travel, stride * (1 - stance + stance * 0.5f)));
            swingTarget_[i] = ground(swingTarget_[i], root.y + 0.52f, scene);
        }
        Vector3 sole = plant_[i];
        bool supported = true;
        if (stanceNow) {
            // O apoio permanece fixo durante a passada. Em uma curva muito
            // fechada, limita o afastamento sem mudar o ritmo das pernas.
            const auto error = Vector3Subtract(plant_[i], rest);
            const float distance = std::sqrt(error.x * error.x + error.z * error.z);
            if (distance > 0.50f) {
                plant_[i].x = rest.x + error.x * 0.50f / distance;
                plant_[i].z = rest.z + error.z * 0.50f / distance;
            }
            if (speed < 0.05f) {
                const Vector3 target = ground(rest, root.y + 0.52f, scene);
                plant_[i] = Vector3Lerp(plant_[i], target, 1 - std::exp(-12 * dt));
                const float yaw = std::atan2(plantForward_[i].x, plantForward_[i].z);
                const float targetYaw = std::atan2(f.x, f.z);
                const float nextYaw =
                    yaw + std::remainder(targetYaw - yaw, 2 * PI) * (1 - std::exp(-12 * dt));
                plantForward_[i] = {std::sin(nextYaw), 0, std::cos(nextYaw)};
            }
            sole = ground(plant_[i], root.y + 0.52f, scene, &foot.normal, &supported);
            plant_[i] = sole;
        } else {
            const float t = std::clamp((phase - liftoffPhase_[i]) / (1 - liftoffPhase_[i]), 0.0f, 1.0f);
            foot.pitch = std::sin(t * 2 * PI) * Lerp(.22f, .38f, run) * (1 - air_) * (1 - swim_);
            // Replaneja o destino enquanto a direcao muda. A previsao segue a
            // velocidade real, que pode diferir da orientacao suavizada do corpo.
            const float remainingTime = (1 - phase) * stride / std::max(speed, 0.1f);
            const Vector3 predicted =
                Vector3Add(landingRest, Vector3Scale(travel, speed * remainingTime + stride * stance * 0.5f));
            // Converge before touchdown. Lagging behind a moving turn target
            // puts the inside foot under the opposite hip on the next frame.
            swingTarget_[i] =
                Vector3Lerp(swingTarget_[i], predicted, 1 - std::exp(-(18 + 60 * ease(t)) * dt));
            swingTarget_[i] = ground(swingTarget_[i], root.y + 0.52f, scene);
            sole = Vector3Lerp(swingStart_[i], swingTarget_[i], ease(t));
            const auto support = ground(sole, root.y + 0.52f, scene, &foot.normal, &supported);
            sole.y = std::max(sole.y, support.y) + std::sin(t * PI) * Lerp(0.13f, 0.23f, run);
        }
        const float airStride = (i == 0 ? 1.0f : -1.0f) * .13f * blend_;
        const Vector3 tucked =
            Vector3Add(rest, Vector3Add(Vector3Scale(f, .08f * tuck + airStride * (1 - landingReach)),
                                        Vector3{0, .035f + .34f * tuck, 0}));
        sole = Vector3Lerp(sole, tucked, air_);
        const float kick = std::sin(time_ * 7 + i * PI);
        const Vector3 swimFoot =
            Vector3Add(rest, Vector3Add(Vector3Scale(f, -0.45f), Vector3{0, 0.14f + kick * 0.10f, 0}));
        sole = Vector3Lerp(sole, swimFoot, swim_);
        if (grounded && swim_ < 0.01f) {
            // Uma curva pode invalidar o destino previsto no inicio do passo.
            // Encurta essa passada no plano e consulta o novo ponto do terreno.
            const auto offset = Vector3Subtract(sole, rest);
            const float distance = std::sqrt(offset.x * offset.x + offset.z * offset.z);
            const float limit = Lerp(0.48f, 0.55f, run);
            if (distance > limit) {
                sole.x = rest.x + offset.x * limit / distance;
                sole.z = rest.z + offset.z * limit / distance;
                const auto support = ground(sole, root.y + 0.52f, scene, &foot.normal, &supported);
                sole.y = stanceNow ? support.y : std::max(sole.y, support.y);
                if (stanceNow)
                    plant_[i] = sole;
            }
            // Each foot stays on its own side of the body. A stale support or
            // a turn's predicted target must not pull a leg across the other.
            const float lateral = side * Vector3DotProduct(Vector3Subtract(sole, root), right);
            const float corrected = std::clamp(lateral, .025f, .32f);
            if (std::abs(corrected - lateral) > .00001f) {
                sole = Vector3Add(sole, Vector3Scale(right, side * (corrected - lateral)));
                const auto support = ground(sole, root.y + .52f, scene, &foot.normal, &supported);
                sole.y = stanceNow ? support.y : std::max(sole.y, support.y);
                if (stanceNow)
                    plant_[i] = sole;
            }
        }
        foot.sole = sole;
        planted_[i] = stanceNow;
        const Vector3 facingTarget = stanceNow && grounded ? plantForward_[i] : f;
        foot.forward =
            yawOffset(foot.forward, yawBetween(foot.forward, facingTarget) * (1 - std::exp(-20 * dt)));
        foot.forward = limitYaw(foot.forward, f, 28 * DEG2RAD);
        foot.normal = Vector3Normalize(Vector3Lerp(foot.normal, {0, 1, 0}, std::max(air_, swim_)));
        foot.planted = stanceNow && grounded && supported;
    }
    const bool firstPose = !hasPose_;
    hasPose_ = true;
    initialized_ = true;
    const float gait = phase_ * 2 * PI;
    const float groundedMotion = blend_ * (1 - air_) * (1 - swim_);
    // Compress after contact, extend into flight. A positive-only bob used to
    // disappear against the leg-reach ceiling, leaving the torso motionless.
    const float compression = (.5f + .5f * std::cos(gait * 2 - .48f * PI)) * Lerp(.026f, .085f, run) *
                              groundedMotion * (1 - crouch * .5f);
    float pelvisHeight = root.y + explorerPelvisHeight - compression - landing_ -
                         run * .015f * groundedMotion - crouch * .48f - air_ * .045f * tuck;
    if (grounded)
        pelvisHeight = std::min(pelvisHeight,
                                std::min(pose_.foot[0].sole.y, pose_.foot[1].sole.y) + explorerPelvisHeight);
    pelvisHeight = std::max(root.y + 0.48f, pelvisHeight);
    const float relativeHeight = pelvisHeight - root.y;
    if (firstPose) {
        height_ = relativeHeight;
        heightVelocity_ = 0;
    } else
        spring(height_, heightVelocity_, relativeHeight, 40, dt);
    // Pelvic rotation peaks as the leading foot lands. Weight shifts toward
    // that support leg half a beat later, while the shoulders counterbalance.
    const float wave = std::cos(gait);
    const float hipTwist = wave * Lerp(.08f, .13f, run) * groundedMotion * (1 - crouch * .5f);
    const float chestTwist = -hipTwist * .85f;
    const float bank = -turn_ * Lerp(.018f, .045f, run) * blend_ + sideLean_;
    const float weightShift = -std::sin(gait) * Lerp(.018f, .027f, run) * groundedMotion * (1 - crouch * .5f);
    const float breath = std::sin(time_ * 2.1f) * .006f * (1 - blend_ * .7f);
    const float strideFlex = std::sin(gait * 2 - .15f * PI) * Lerp(.018f, .048f, run) * groundedMotion;
    const float airFlex = air_ * (.32f * tuck - .16f * launch - .14f * landingReach);
    const float lean =
        blend_ * Lerp(.065f, .20f, run) * (1 - air_) + forwardLean_ + swim_ * .65f + crouch * .50f;
    const float hipPitch =
        .025f * groundedMotion - strideFlex * .35f + air_ * (.10f * tuck - .08f * launch) + landing_ * .35f;
    const float hipRoll = bank * .5f + std::sin(gait) * .035f * groundedMotion;
    pose_.pelvis = Vector3Add({root.x, root.y + height_, root.z}, Vector3Scale(right, weightShift));
    pose_.pelvisRotation = orientation(f, hipTwist, hipPitch, hipRoll);
    if (grounded)
        for (int i = 0; i < 2; ++i) {
            // Reach must use the rotated, weight-shifted hip, not its approximation
            // at the controller root; a few cm matter at the end of a turning step.
            const auto offset =
                Vector3RotateByQuaternion({i == 0 ? -explorerHipOffset.x : explorerHipOffset.x,
                                           explorerHipOffset.y, explorerHipOffset.z},
                                          pose_.pelvisRotation);
            const auto hip = Vector3Add(pose_.pelvis, offset);
            const auto ankle =
                Vector3Add(pose_.foot[i].sole, Vector3Scale(pose_.foot[i].normal, explorerAnkleHeight));
            const auto delta = Vector3Subtract(ankle, hip);
            const float maxReach = explorerThighLength + explorerShinLength - .005f;
            const float reach =
                std::sqrt(std::max(.01f, maxReach * maxReach - delta.x * delta.x - delta.z * delta.z));
            pose_.pelvis.y = std::min(pose_.pelvis.y, ankle.y + reach - offset.y);
        }
    height_ = std::min(height_, pose_.pelvis.y - root.y);
    const float chestRoll = bank - std::sin(gait) * .025f * groundedMotion;
    // Independent spine frames distribute flexion and opposing twist through
    // the waist and rib cage; fixed segment lengths avoid rubber stretching.
    const float spinePitch = lean + strideFlex + airFlex + landing_ * 1.65f + breath;
    pose_.lumbarRotation =
        orientation(f, hipTwist * .65f, Lerp(hipPitch, spinePitch, .38f), Lerp(hipRoll, chestRoll, .35f));
    pose_.thoraxRotation = orientation(f, chestTwist * .45f, spinePitch * .85f, chestRoll * .8f);
    pose_.chestRotation = orientation(f, chestTwist - turn_ * .012f, spinePitch, chestRoll);
    pose_.lumbar =
        Vector3Add(pose_.pelvis, Vector3RotateByQuaternion(explorerSpineOffsets[0], pose_.lumbarRotation));
    pose_.thorax =
        Vector3Add(pose_.lumbar, Vector3RotateByQuaternion(explorerSpineOffsets[1], pose_.thoraxRotation));
    pose_.chest =
        Vector3Add(pose_.thorax, Vector3RotateByQuaternion(explorerSpineOffsets[2], pose_.chestRotation));
    pose_.neck =
        Vector3Add(pose_.chest, Vector3RotateByQuaternion(explorerSpineOffsets[3], pose_.chestRotation));
    pose_.headRotation = orientation(f, turn_ * .018f - chestTwist * .15f, spinePitch * .24f, bank * .20f);
    pose_.head =
        Vector3Add(pose_.neck, Vector3RotateByQuaternion(explorerSpineOffsets[4], pose_.headRotation));
    pose_.forward = f;
    pose_.locomotion = blend_;
    pose_.swimming = swim_;
    pose_.crouch = crouch;
    Vector3 hipForward = Vector3RotateByQuaternion({0, 0, 1}, pose_.pelvisRotation);
    hipForward.y = 0;
    hipForward = Vector3Normalize(hipForward);
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        auto &foot = pose_.foot[i];
        foot.forward = limitYaw(foot.forward, hipForward, 30 * DEG2RAD);
        foot.bendForward = Vector3Normalize(Vector3Lerp(hipForward, foot.forward, .45f));
        foot.hip = Vector3Add(
            pose_.pelvis,
            Vector3RotateByQuaternion({side * explorerHipOffset.x, explorerHipOffset.y, explorerHipOffset.z},
                                      pose_.pelvisRotation));
        const Vector3 requestedAnkle = Vector3Add(foot.sole, Vector3Scale(foot.normal, explorerAnkleHeight));
        const auto leg = solveLeg(foot.hip, requestedAnkle, foot.bendForward);
        foot.knee = leg.knee;
        foot.ankle = leg.ankle;
        foot.sole = Vector3Subtract(foot.ankle, Vector3Scale(foot.normal, explorerAnkleHeight));
        if (leg.limited) {
            foot.planted = false;
            // A proxima passada parte do pe limitado; nao recupera um alvo
            // antigo que ficou fora do alcance do esqueleto.
            if (grounded && planted_[i]) {
                plant_[i] = foot.sole;
            }
        }
    }
    const float legLead = Vector3DotProduct(Vector3Subtract(pose_.foot[0].sole, pose_.foot[1].sole), f);
    // Follow the actual opposite foot with a small delay, rather than moving
    // shoulders, elbows and wrists as unrelated translating points.
    const float armTarget = std::clamp(legLead / .65f, -1.0f, 1.0f);
    armSwing_ = approach(armSwing_, armTarget, 40, dt);
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const float swing = side * armSwing_ * blend_;
        const float shoulderTarget =
            Lerp(swing * Lerp(.48f, .72f, run) - crouch * .18f,
                 .45f + .8f * launch + .05f * tuck - .4f * landingReach + swing * .18f, air_);
        const float elbowTarget =
            Lerp(Lerp(.22f, 1.30f, run) + .12f * swing + crouch * .40f, .45f + .3f * apex, air_);
        const float angularStep = Lerp(6.0f, 9.0f, run) * dt;
        shoulderAngle_[i] = firstPose ? shoulderTarget
                                      : shoulderAngle_[i] + std::clamp(shoulderTarget - shoulderAngle_[i],
                                                                       -angularStep, angularStep);
        elbowAngle_[i] = firstPose ? elbowTarget : approach(elbowAngle_[i], elbowTarget, 12, dt);
        const float shoulderAngle = shoulderAngle_[i], elbowBend = elbowAngle_[i];
        const float shoulderLift = side * std::sin(gait + .3f) * Lerp(.008f, .018f, run) * groundedMotion;
        pose_.shoulder[i] =
            Vector3Add(pose_.chest, Vector3RotateByQuaternion({side * explorerShoulderOffset.x,
                                                               explorerShoulderOffset.y + shoulderLift,
                                                               explorerShoulderOffset.z + swing * .012f},
                                                              pose_.chestRotation));
        Vector3 upper{side * .10f, -std::cos(shoulderAngle), std::sin(shoulderAngle)};
        Vector3 lower{side * .025f, -std::cos(shoulderAngle + elbowBend),
                      std::sin(shoulderAngle + elbowBend)};
        const float stroke = time_ * 4.4f + i * PI;
        upper = Vector3Normalize(
            Vector3Lerp(upper, {side * .65f, -.4f + std::sin(stroke) * .3f, std::cos(stroke) * .65f}, swim_));
        lower =
            Vector3Normalize(Vector3Lerp(lower, {side * .2f, -.35f, .65f + std::sin(stroke) * .45f}, swim_));
        pose_.elbow[i] =
            Vector3Add(pose_.shoulder[i], Vector3Scale(Vector3RotateByQuaternion(upper, pose_.chestRotation),
                                                       explorerUpperArmLength));
        pose_.hand[i] =
            Vector3Add(pose_.elbow[i], Vector3Scale(Vector3RotateByQuaternion(lower, pose_.chestRotation),
                                                    explorerForearmLength));
    }
    mixamo_.update(root, velocity, grounded, swimming, dt, scene, pose_);
}
} // namespace game
