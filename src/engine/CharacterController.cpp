#include "engine/CharacterController.hpp"
#include "engine/CollisionWorld.hpp"

#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace engine {
namespace {

float component(Vector3 v, int axis) { return axis == 0 ? v.x : (axis == 1 ? v.y : v.z); }

float &componentRef(Vector3 &v, int axis) {
    if (axis == 0)
        return v.x;
    if (axis == 1)
        return v.y;
    return v.z;
}

bool overlaps(float minA, float maxA, float minB, float maxB) {
    constexpr float epsilon = 0.00001f;
    return maxA > minB + epsilon && minA < maxB - epsilon;
}

// RK2 integrates gravity, drag and bounded lateral control together. Setting
// both gravity multipliers to 1 and control to zero recovers ballistic motion.
Vector3 flightStep(Vector3 &velocity, float dt, const CharacterConfig &config, bool jumpCut,
                   Vector3 control = {}) {
    const float drag = config.terminalFallSpeed > 0
                           ? config.gravity * config.fallGravityMultiplier /
                                 (config.terminalFallSpeed * config.terminalFallSpeed)
                           : 0;
    const auto acceleration = [&](Vector3 v) {
        const float scale =
            v.y <= 0 ? config.fallGravityMultiplier : (jumpCut ? config.jumpReleaseGravityMultiplier : 1.0f);
        return Vector3Add({control.x, -config.gravity * scale, control.z},
                          Vector3Scale(v, -drag * Vector3Length(v)));
    };
    const auto midpoint = Vector3Add(velocity, Vector3Scale(acceleration(velocity), dt * .5f));
    velocity = Vector3Add(velocity, Vector3Scale(acceleration(midpoint), dt));
    return Vector3Scale(midpoint, dt);
}

} // namespace

CharacterController::CharacterController(CharacterConfig config) : config_(config) {}
CharacterController::~CharacterController() = default;
CharacterController::CharacterController(CharacterController &&) noexcept = default;
CharacterController &CharacterController::operator=(CharacterController &&) noexcept = default;

// Copies share no mutable capsule/contact cache. Authoritative movement state
// is copied exactly; contacts with the supplied world are refreshed lazily.
CharacterController::CharacterController(const CharacterController &other):CharacterController(other.config_){*this=other;}
CharacterController &CharacterController::operator=(const CharacterController &other){
    if(this==&other)return *this;
    config_=other.config_;feetPosition_=other.feetPosition_;verticalVelocity_=other.verticalVelocity_;
    horizontalVelocity_=other.horizontalVelocity_;jumpBufferRemaining_=other.jumpBufferRemaining_;
    coyoteRemaining_=other.coyoteRemaining_;airSpeedLimit_=other.airSpeedLimit_;jumpCut_=other.jumpCut_;
    bufferedJumpReleased_=other.bufferedJumpReleased_;grounded_=other.grounded_;waterState_=other.waterState_;
    crouched_=other.crouched_;crouchBlend_=other.crouchBlend_;eyeCeiling_=other.eyeCeiling_;motor_.reset();return *this;
}
bool CharacterController::restore(const CharacterState &state) {
    if (!std::isfinite(state.position.x) || !std::isfinite(state.position.y) ||
        !std::isfinite(state.position.z) || !std::isfinite(state.verticalVelocity) ||
        !std::isfinite(state.horizontalVelocity.x) || !std::isfinite(state.horizontalVelocity.y) ||
        !std::isfinite(state.horizontalVelocity.z) || !std::isfinite(state.airSpeedLimit) ||
        state.airSpeedLimit < 0 || state.airSpeedLimit > 100 ||
        std::abs(state.horizontalVelocity.y) > .001f || state.waterState < WaterState::Dry ||
        state.waterState > WaterState::Swimming)
        return false;
    motor_.reset();
    feetPosition_ = state.position;
    verticalVelocity_ = state.verticalVelocity;
    horizontalVelocity_ = state.horizontalVelocity;
    horizontalVelocity_.y = 0;
    jumpBufferRemaining_ = coyoteRemaining_ = 0;
    bufferedJumpReleased_ = false;
    airSpeedLimit_ = state.airSpeedLimit > 0
                         ? state.airSpeedLimit
                         : std::max(config_.walkSpeed, Vector3Length(horizontalVelocity_));
    jumpCut_ = state.jumpCut;
    grounded_ = state.grounded;
    waterState_ = state.waterState;
    crouched_ = state.crouched;
    crouchBlend_ = crouched_ ? 1.0f : 0.0f;
    eyeCeiling_ = 1000000;
    return true;
}

void CharacterController::reset(Vector3 feetPosition) {
    motor_.reset();
    feetPosition_ = feetPosition;
    verticalVelocity_ = 0.0f;
    horizontalVelocity_ = {};
    jumpBufferRemaining_ = coyoteRemaining_ = 0;
    airSpeedLimit_ = config_.walkSpeed;
    jumpCut_ = bufferedJumpReleased_ = false;
    grounded_ = false;
    waterState_ = WaterState::Dry;
    crouched_ = false;
    crouchBlend_ = 0;
    eyeCeiling_ = 1000000;
}

Vector3 CharacterController::eyePosition() const {
    const float eye = std::min(Lerp(config_.eyeHeight, config_.crouchEyeHeight, crouchBlend_),
                               eyeCeiling_ - feetPosition_.y - 0.08f);
    return Vector3Add(feetPosition_, {0.0f, eye, 0.0f});
}

BoundingBox CharacterController::bounds() const {
    return {{feetPosition_.x - config_.radius, feetPosition_.y, feetPosition_.z - config_.radius},
            {feetPosition_.x + config_.radius,
             feetPosition_.y + (crouched_ ? config_.crouchHeight : config_.height),
             feetPosition_.z + config_.radius}};
}

bool CharacterController::canStand(const std::vector<Solid> &solids) const {
    const auto current = bounds();
    for (const auto &solid : solids) {
        const auto &b = solid.bounds;
        if (overlaps(current.min.x, current.max.x, b.min.x, b.max.x) &&
            overlaps(current.min.z, current.max.z, b.min.z, b.max.z) &&
            overlaps(feetPosition_.y, feetPosition_.y + config_.height, b.min.y, b.max.y))
            return false;
    }
    return true;
}

float CharacterController::moveAxis(int axis, float distance, const std::vector<Solid> &solids) {
    if (distance == 0.0f)
        return 0.0f;
    const auto start = bounds();
    const int otherA = (axis + 1) % 3;
    const int otherB = (axis + 2) % 3;
    float allowedDistance = distance;
    bool collided = false;

    // Varre o deslocamento ate a face mais proxima. Isso evita atravessar uma
    // parede fina mesmo quando a posicao final ficaria do outro lado dela.
    for (const auto &solid : solids) {
        const auto &box = solid.bounds;
        if (!overlaps(component(start.min, otherA), component(start.max, otherA), component(box.min, otherA),
                      component(box.max, otherA)) ||
            !overlaps(component(start.min, otherB), component(start.max, otherB), component(box.min, otherB),
                      component(box.max, otherB))) {
            continue;
        }
        if (distance > 0.0f) {
            const float gap = component(box.min, axis) - component(start.max, axis);
            if (gap >= -0.00001f && gap <= allowedDistance) {
                allowedDistance = std::max(0.0f, gap);
                collided = true;
            }
        } else {
            const float gap = component(box.max, axis) - component(start.min, axis);
            if (gap <= 0.00001f && gap >= allowedDistance) {
                allowedDistance = std::min(0.0f, gap);
                collided = true;
            }
        }
    }

    componentRef(feetPosition_, axis) += allowedDistance;
    if (axis == 1 && collided) {
        if (distance < 0.0f)
            grounded_ = true;
        verticalVelocity_ = 0.0f;
    }
    return allowedDistance;
}

Vector3 CharacterController::moveHorizontal(Vector3 displacement, const std::vector<Solid> &solids) {
    const Vector3 start = feetPosition_;
    const float movedX = moveAxis(0, displacement.x, solids);
    const float movedZ = moveAxis(2, displacement.z, solids);
    const Vector3 ordinaryPosition = feetPosition_;
    const bool blocked =
        std::abs(movedX - displacement.x) > 0.000001f || std::abs(movedZ - displacement.z) > 0.000001f;
    if (!blocked || !grounded_ || verticalVelocity_ > 0.0f || config_.stepHeight <= 0.0f)
        return {movedX, 0, movedZ};

    // Compara o caminho normal com uma tentativa de subir, avancar e apoiar.
    // A subida tambem e varrida: um teto baixo limita o espaco disponivel.
    const float savedVelocity = verticalVelocity_;
    feetPosition_ = start;
    const float rise = moveAxis(1, config_.stepHeight, solids);
    const float stepX = moveAxis(0, displacement.x, solids);
    const float stepZ = moveAxis(2, displacement.z, solids);
    grounded_ = false;
    moveAxis(1, -rise - 0.0001f, solids);

    const float ordinaryProgress = (ordinaryPosition.x - start.x) * (ordinaryPosition.x - start.x) +
                                   (ordinaryPosition.z - start.z) * (ordinaryPosition.z - start.z);
    const float steppedProgress = (feetPosition_.x - start.x) * (feetPosition_.x - start.x) +
                                  (feetPosition_.z - start.z) * (feetPosition_.z - start.z);
    if (grounded_ && feetPosition_.y - start.y <= config_.stepHeight + 0.00001f &&
        steppedProgress > ordinaryProgress + 0.00000001f) {
        verticalVelocity_ = 0.0f;
        return {stepX, 0, stepZ};
    }

    // Tentativa sem apoio ou sem progresso: preserva a colisao normal.
    feetPosition_ = ordinaryPosition;
    verticalVelocity_ = savedVelocity;
    grounded_ = true;
    return {movedX, 0, movedZ};
}

float CharacterController::terrainSupport(const HeightField &terrain) const {
    const float r = config_.radius * 0.65f;
    const auto p = feetPosition_;
    return std::max({terrain.heightAt(p.x, p.z), terrain.heightAt(p.x + r, p.z),
                     terrain.heightAt(p.x - r, p.z), terrain.heightAt(p.x, p.z + r),
                     terrain.heightAt(p.x, p.z - r)});
}

bool CharacterController::followTerrain(Vector3 previousPosition, bool wasGrounded,
                                        const HeightField &terrain, const std::vector<Solid> &solids) {
    const float support = terrainSupport(terrain);
    const float rise = support - feetPosition_.y;
    if (rise > 0.00001f) {
        const bool gentle = terrain.normalAt(feetPosition_.x, feetPosition_.z).y >=
                            std::cos(config_.maxSlopeDegrees * DEG2RAD);
        if (wasGrounded && verticalVelocity_ <= 0 && rise <= config_.stepHeight && gentle) {
            const float raised = moveAxis(1, rise, solids);
            if (raised + 0.00001f >= rise)
                return true;
        }
        // Nao atravessa encostas ou um teto que impede acompanhar a subida.
        feetPosition_ = previousPosition;
        return false;
    } else if (wasGrounded && verticalVelocity_ <= 0 && rise >= -0.18f) {
        // Mantem contato ao descer uma rampa, sem saltar da ponte para o fundo.
        moveAxis(1, rise, solids);
    }
    return true;
}

void CharacterController::update(const MovementInput &input, float deltaTime,
                                 const std::vector<Solid> &solids, const HeightField *terrain,
                                 const WaterSurface *water, std::shared_ptr<const CollisionWorld> world) {
    if (deltaTime <= 0.0f)
        return;
    if (world && (!motor_ || !motor_->belongsTo(world)))
        motor_ = std::make_unique<CapsuleMotor>(world, feetPosition_, config_.radius, config_.height,
                                                config_.crouchHeight, config_.maxSlopeDegrees);
    if (!world)
        motor_.reset();
    if (motor_)
        crouched_ = motor_->crouch(input.crouch && waterState_ != WaterState::Swimming);
    else if (input.crouch && waterState_ != WaterState::Swimming)
        crouched_ = true;
    else if (canStand(solids))
        crouched_ = false;
    crouchBlend_ = Lerp(crouchBlend_, crouched_ ? 1.0f : 0.0f, 1 - std::exp(-14 * std::min(deltaTime, 0.1f)));
    Vector3 direction{input.direction.x, 0.0f, input.direction.z};
    if (Vector3LengthSqr(direction) > 1.0f)
        direction = Vector3Normalize(direction);
    if (input.jumpPressed) {
        jumpBufferRemaining_ = std::max(.000001f, config_.jumpBufferTime);
        bufferedJumpReleased_ = false;
    }
    if (input.jumpReleased) {
        if (jumpBufferRemaining_ > 0)
            bufferedJumpReleased_ = true;
        if (!grounded_ && verticalVelocity_ > 0)
            jumpCut_ = true;
    }

    // Subpassos de no maximo 1/120 s estabilizam integracao e colisoes.
    // O comando fica pendente por uma janela curta e e consumido uma vez.
    float remaining = std::min(deltaTime, 0.1f);
    while (remaining > 0.000001f) {
        const float step = std::min(remaining, 1.0f / 120.0f);
        const auto *activeWater=water&&water->contains(feetPosition_)?water:nullptr;
        const float immersion=activeWater?activeWater->level-feetPosition_.y:0;
        float bottom=terrain?terrainSupport(*terrain):-1000.f;
        if(world&&activeWater) {
            const auto hit=world->raycast({Vector3Add(feetPosition_,{0,.1f,0}),{0,-1,0}},250);
            if(hit.hit)bottom=hit.point.y;
        }
        // Histerese evita alternar entre andar e nadar na linha da praia.
        const bool wasSwimming = waterState_ == WaterState::Swimming;
        const bool swimming = activeWater && immersion > (wasSwimming ? 0.65f : 1.20f) &&
                              activeWater->level - bottom > (wasSwimming ? 1.0f : 1.20f);
        waterState_ = swimming ? WaterState::Swimming
                               : (activeWater && immersion > 0.08f ? WaterState::Wading : WaterState::Dry);
        float speed = input.sprint ? config_.sprintSpeed : config_.walkSpeed;
        if (crouched_)
            speed = config_.crouchSpeed;
        if (swimming)
            speed = input.sprint ? activeWater->fastSwimSpeed : activeWater->swimSpeed;
        else if (waterState_ == WaterState::Wading)
            speed = Lerp(speed, activeWater->wadeSpeed, std::clamp(immersion / 0.85f, 0.0f, 1.0f));
        if (swimming || crouched_) {
            jumpBufferRemaining_ = coyoteRemaining_ = 0;
            bufferedJumpReleased_ = false;
            if (swimming)
                jumpCut_ = false;
        } else {
            if (grounded_)
                coyoteRemaining_ = std::max(0.0f, config_.coyoteTime);
            if (jumpBufferRemaining_ > 0 && (grounded_ || coyoteRemaining_ > 0)) {
                // The launch uses the current directional command even from
                // rest or against a wall. Without one, retain approach momentum.
                if (Vector3LengthSqr(direction) > .0001f)
                    horizontalVelocity_ =
                        Vector3Scale(direction, std::max(speed, Vector3Length(horizontalVelocity_)));
                verticalVelocity_ = std::sqrt(2.0f * config_.gravity * config_.jumpHeight);
                airSpeedLimit_ = std::max(speed, Vector3Length(horizontalVelocity_));
                jumpCut_ = bufferedJumpReleased_;
                bufferedJumpReleased_ = false;
                grounded_ = false;
                jumpBufferRemaining_ = coyoteRemaining_ = 0;
            }
        }
        const bool wasGrounded = grounded_;
        if (grounded_ || swimming) {
            horizontalVelocity_ = Vector3Scale(direction, speed);
            airSpeedLimit_ = std::max(speed, Vector3Length(horizontalVelocity_));
            jumpCut_ = false;
        }
        Vector3 displacement = Vector3Scale(horizontalVelocity_, step);
        if (!swimming) {
            if (!grounded_) {
                Vector3 velocity{horizontalVelocity_.x, verticalVelocity_, horizontalVelocity_.z};
                const bool steering = Vector3LengthSqr(direction) > .0001f;
                const auto target = Vector3Scale(direction, airSpeedLimit_);
                auto change = Vector3Subtract(target, horizontalVelocity_);
                const float amount =
                    std::max(0.0f, steering ? config_.airAcceleration : config_.airBraking) * step;
                if (Vector3LengthSqr(change) > amount * amount)
                    change = Vector3Scale(Vector3Normalize(change), amount);
                const auto before = horizontalVelocity_;
                displacement = flightStep(velocity, step, config_, jumpCut_, Vector3Scale(change, 1 / step));
                horizontalVelocity_ = {velocity.x, 0, velocity.z};
                // Drag must not turn gentle braking into motion backwards.
                if (!steering && Vector3DotProduct(before, horizontalVelocity_) < 0)
                    horizontalVelocity_ = {};
                verticalVelocity_ = velocity.y;
            } else {
                displacement.y = verticalVelocity_ * step - .5f * config_.gravity * step * step;
                verticalVelocity_ -= config_.gravity * step;
            }
        }
        // During ascent, clear the ground/ledge before advancing. Testing the
        // horizontal path at the old foot height falsely blocked takeoff on
        // slopes and cancelled running momentum for the following frames.
        if(motor_&&swimming) {
            const float target=activeWater->level-activeWater->floatDepth+(input.swimUp?std::min(.22f,std::max(0.f,activeWater->floatDepth-.72f)):0);
            verticalVelocity_+=((target-feetPosition_.y)*22-verticalVelocity_*8)*step;
            verticalVelocity_=std::clamp(verticalVelocity_,-4.f,3.f);
            displacement.y=verticalVelocity_*step;
        }
        if (motor_) {
            // Gravity/control was integrated above; Jolt sweeps the resulting
            // displacement, resolves contacts and handles slopes/stairs.
            const auto contact = motor_->move(Vector3Scale(displacement, 1 / step), step, config_.stepHeight,
                                              wasGrounded && !swimming && displacement.y <= 0);
            feetPosition_ = contact.position;
            horizontalVelocity_ = {contact.velocity.x, 0, contact.velocity.z};
            grounded_ = !swimming && contact.grounded && displacement.y <= .00001f;
            if (grounded_ || (displacement.y > 0 && contact.velocity.y <= 0))
                verticalVelocity_ = 0;
            if (grounded_)
                jumpCut_ = false;
            remaining -= step;
            jumpBufferRemaining_ = std::max(0.f, jumpBufferRemaining_ - step);
            if (jumpBufferRemaining_ == 0)
                bufferedJumpReleased_ = false;
            coyoteRemaining_ = std::max(0.f, coyoteRemaining_ - step);
            continue;
        }
        const bool rising = !swimming && displacement.y > 0;
        if (rising)
            moveAxis(1, displacement.y, solids);
        const Vector3 horizontalStart = feetPosition_;
        const auto moved = moveHorizontal({displacement.x, 0, displacement.z}, solids);
        if (swimming && terrain && terrainSupport(*terrain) > feetPosition_.y)
            verticalVelocity_ = std::min(0.0f, verticalVelocity_);
        const bool terrainBlocked =
            terrain && !followTerrain(horizontalStart, wasGrounded || swimming, *terrain, solids);
        // Contact cancels only the blocked component, retaining tangential
        // motion. Air control can accelerate again once the way is clear.
        if (terrainBlocked || std::abs(moved.x - displacement.x) > .000001f)
            horizontalVelocity_.x = 0;
        if (terrainBlocked || std::abs(moved.z - displacement.z) > .000001f)
            horizontalVelocity_.z = 0;
        grounded_ = false;
        if (swimming) {
            // Mola amortecida: queda na agua perde velocidade e estabiliza com
            // cabeca acima da superficie. Espaco aumenta a flutuacao, sem voo.
            const float target = activeWater->level - activeWater->floatDepth + (input.swimUp ? std::min(.22f,std::max(0.f,activeWater->floatDepth-.72f)) : 0.f);
            verticalVelocity_ += ((target - feetPosition_.y) * 22.0f - verticalVelocity_ * 8.0f) * step;
            verticalVelocity_ = std::clamp(verticalVelocity_, -4.0f, 3.0f);
            displacement.y = verticalVelocity_ * step;
        }
        // Descending contacts use the advanced X/Z, so landing on the side of
        // a platform stays possible without pulling the character through it.
        if (!rising)
            moveAxis(1, displacement.y, solids);
        if (terrain && verticalVelocity_ <= 0) {
            const float support = terrainSupport(*terrain);
            if (feetPosition_.y <= support + 0.00001f) {
                feetPosition_.y = support;
                verticalVelocity_ = 0;
                grounded_ = true;
            }
        }
        if (grounded_)
            jumpCut_ = false;
        remaining -= step;
        jumpBufferRemaining_ = std::max(0.0f, jumpBufferRemaining_ - step);
        if (jumpBufferRemaining_ == 0)
            bufferedJumpReleased_ = false;
        coyoteRemaining_ = std::max(0.0f, coyoteRemaining_ - step);
    }
    eyeCeiling_ = 1000000;
    const auto body = bounds();
    if (world) {
        const auto hit = world->raycast({Vector3Add(feetPosition_, {0, .1f, 0}), {0, 1, 0}}, config_.height);
        if (hit.hit)
            eyeCeiling_ = feetPosition_.y + .1f + hit.distance;
    }
    for (const auto &solid : solids) {
        if (world)
            break;
        const auto &b = solid.bounds;
        if (b.min.y > feetPosition_.y && overlaps(body.min.x, body.max.x, b.min.x, b.max.x) &&
            overlaps(body.min.z, body.max.z, b.min.z, b.max.z))
            eyeCeiling_ = std::min(eyeCeiling_, b.min.y);
    }
    if (crouched_) {
        const float clearance = eyeCeiling_ - feetPosition_.y - 0.02f;
        const float required =
            std::clamp((config_.height - clearance) / (config_.height - config_.crouchHeight), 0.0f, 1.0f);
        crouchBlend_ = std::max(crouchBlend_,
                                required); // Never animate the head through a low ceiling.
    }
}

} // namespace engine
