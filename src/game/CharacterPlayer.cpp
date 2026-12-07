#include "engine/NativeFiles.hpp"
#include "game/CharacterPlayer.hpp"
#include "engine/CollisionWorld.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
namespace game {
namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
Transform mix(Transform a, Transform b, float t) {
    return {Vector3Lerp(a.translation, b.translation, t),
            QuaternionNormalize(QuaternionSlerp(a.rotation, b.rotation, t)),
            Vector3Lerp(a.scale, b.scale, t)};
}
Transform local(Transform child, Transform parent) {
    return {Vector3Divide(Vector3RotateByQuaternion(Vector3Subtract(child.translation, parent.translation),
                                                    QuaternionInvert(parent.rotation)),
                          parent.scale),
            QuaternionNormalize(QuaternionMultiply(QuaternionInvert(parent.rotation), child.rotation)),
            Vector3Divide(child.scale, parent.scale)};
}
Transform world(Transform child, Transform parent) {
    return {Vector3Add(
                parent.translation,
                Vector3RotateByQuaternion(Vector3Multiply(child.translation, parent.scale), parent.rotation)),
            QuaternionNormalize(QuaternionMultiply(parent.rotation, child.rotation)),
            Vector3Multiply(parent.scale, child.scale)};
}
float groundAt(Vector3 p, float ceiling, const engine::Scene &scene) {
    if (scene.collisionWorld) {
        const auto hit = scene.collisionWorld->raycast({{p.x, ceiling, p.z}, {0, -1, 0}}, 4);
        return hit.hit && hit.normal.y > .1f ? hit.point.y : -INFINITY;
    }
    float result = -INFINITY;
    if (scene.terrain) {
        const auto y = scene.terrain->heightAt(p.x, p.z);
        if (y <= ceiling)
            result = y;
    }
    for (const auto &solid : scene.solids) {
        const auto b = solid.bounds;
        if (p.x >= b.min.x && p.x <= b.max.x && p.z >= b.min.z && p.z <= b.max.z && b.max.y <= ceiling)
            result = std::max(result, b.max.y);
    }
    return result;
}
float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
} // namespace
CharacterPlayer::CharacterPlayer(const engine::CharacterSettings &settings) : settings_(settings) {
    info_ = engine::inspectCharacter(settings.model);
    engine::validateCharacterBindings(settings, info_);
    try {
        engine::ensureNativeFileAccess();
        model_ = LoadModel(settings.model.u8string().c_str());
        check(model_.meshCount > 0 && model_.skeleton.boneCount == info_.bones.size() &&
                  model_.skeleton.bindPose,
              "Malha ou esqueleto do personagem nao carregou.");
        for (std::size_t i = 0; i < info_.bones.size(); ++i)
            check(info_.bones[i] == model_.skeleton.bones[i].name, "Ordem dos ossos difere do GLB.");
        clips_ = LoadModelAnimations(settings.model.u8string().c_str(), &clipCount_);
        check(clips_ && clipCount_ == int(info_.clips.size()), "Clipes do personagem nao carregaram.");
        for (int c = 0; c < clipCount_; ++c) {
            check(clips_[c].boneCount == info_.bones.size() && clips_[c].keyframeCount >= 2 &&
                      info_.clips[c].name == clips_[c].name,
                  "Clip incompativel com o esqueleto.");
            for (int f = 0; f < clips_[c].keyframeCount; ++f)
                for (std::size_t b = 0; b < info_.bones.size(); ++b) {
                    const auto &t = clips_[c].keyframePoses[f][b];
                    check(std::isfinite(Vector3Length(t.translation)) &&
                              std::abs(QuaternionLength(t.rotation) - 1) < .01f && t.scale.x > 0 &&
                              t.scale.y > 0 && t.scale.z > 0,
                          "Pose carregada invalida.");
                }
        }
        const auto bounds = GetModelBoundingBox(model_);
        bindFloor_ = bounds.min.y;
        bindHeight_ = bounds.max.y - bounds.min.y;
        check(std::isfinite(bindHeight_) && bindHeight_ > .01f && bindHeight_ < 10000,
              "Altura da malha invalida.");
        headTop_ = bounds.max.y - model_.skeleton.bindPose[info_.head].translation.y;
        std::vector<bool> done(info_.bones.size());
        for (std::size_t pass = 0; pass < info_.bones.size(); ++pass)
            for (std::size_t b = 0; b < done.size(); ++b)
                if (!done[b] && (info_.parents[b] < 0 || done[info_.parents[b]])) {
                    done[b] = true;
                    order_.push_back(int(b));
                }
        check(order_.size() == done.size(), "Esqueleto contem ciclo.");
        pose_.assign(model_.skeleton.bindPose, model_.skeleton.bindPose + info_.bones.size());
        findContacts();
    } catch (...) {
        release();
        throw;
    }
}
CharacterPlayer::~CharacterPlayer() { release(); }
void CharacterPlayer::release() {
    if (clips_)
        UnloadModelAnimations(clips_, clipCount_);
    clips_ = nullptr;
    std::set<unsigned int> textures;
    for (int m = 0; m < model_.materialCount; ++m)
        for (int n = 0; n < 12; ++n) {
            auto id = model_.materials[m].maps[n].texture.id;
            if (id && id != rlGetTextureIdDefault() && textures.insert(id).second)
                UnloadTexture(model_.materials[m].maps[n].texture);
        }
    if (model_.meshCount)
        UnloadModel(model_);
    model_ = {};
}
void CharacterPlayer::restartPlayback() {
    state_=-1;
    clipPhase_=clock_=swim_=swimClock_=0;
    fade_=1;
    launch_=5.42f;
    wasGrounded_=true;
    dirty_=true;
    local_.clear();
    from_.clear();
    footsteps_.clear();
    for (auto &foot : support_) foot={};
    pose_.assign(model_.skeleton.bindPose,model_.skeleton.bindPose+info_.bones.size());
}
void CharacterPlayer::configure(const engine::CharacterSettings &s) {
    std::error_code ec;
    check(s.model == settings_.model || std::filesystem::equivalent(s.model, settings_.model, ec), "Recarregue o personagem para trocar o GLB.");
    engine::validateCharacterBindings(s, info_);
    settings_ = s;
}
void CharacterPlayer::findContacts() {
    contacts_.resize(clipCount_);
    const float scale = settings_.height / bindHeight_;
    for (int c = 0; c < clipCount_; ++c) {
        const auto &clip = clips_[c];
        const int frames = clip.keyframeCount - 1; // Last baked frame repeats the first.
        for (int side = 0; side < 2; ++side) {
            const int foot = info_.leg[side][2];
            float low = INFINITY, high = -INFINITY;
            for (int f = 0; f < frames; ++f) {
                const float y = clip.keyframePoses[f][foot].translation.y;
                low = std::min(low, y);
                high = std::max(high, y);
            }
            if ((high - low) * scale < .015f)
                continue; // Idle/invalid locomotion binding must remain silent.
            const float contact = low + .2f * (high - low), lift = low + .55f * (high - low);
            bool raised = false;
            // Warm up one complete cycle so a contact spanning the seam is detected once.
            for (int f = 1; f <= frames * 2; ++f) {
                const float previous = clip.keyframePoses[(f - 1) % frames][foot].translation.y;
                const float y = clip.keyframePoses[f % frames][foot].translation.y;
                if (y >= lift)
                    raised = true;
                if (raised && y <= contact && previous > contact) {
                    raised = false;
                    if (f > frames) {
                        const float fraction = (previous - contact) / (previous - y);
                        const float seconds = (f - frames - 1 + fraction) / 60.f;
                        contacts_[c].push_back({seconds, side});
                    }
                }
            }
        }
        std::sort(contacts_[c].begin(), contacts_[c].end(),
                  [](const auto &a, const auto &b) { return a.seconds < b.seconds; });
    }
}
std::vector<Transform> CharacterPlayer::sample(int state, float seconds, bool loop, float *phase) const {
    const auto &binding = settings_.states.at(state);
    int index = 0;
    while (index < clipCount_ && binding.clip != clips_[index].name)
        ++index;
    check(index < clipCount_, "Clip ausente.");
    const auto &clip = clips_[index];
    const float duration = (clip.keyframeCount - 1) / 60.f;
    float time = loop ? std::fmod(std::max(seconds, 0.f), duration) : std::clamp(seconds, 0.f, duration);
    if(phase) *phase=time/duration;
    const float frame = std::min(time * 60, float(clip.keyframeCount - 1));
    const auto a = int(frame), b = std::min(a + 1, clip.keyframeCount - 1);
    const float blend = frame - a;
    std::vector<Transform> result(info_.bones.size());
    for (std::size_t n = 0; n < result.size(); ++n) {
        auto x = clip.keyframePoses[a][n], y = clip.keyframePoses[b][n];
        const int p = info_.parents[n];
        if (p >= 0) {
            x = local(x, clip.keyframePoses[a][p]);
            y = local(y, clip.keyframePoses[b][p]);
        }
        result[n] = mix(x, y, blend);
    }
    return result;
}
void CharacterPlayer::update(Vector3 root, Vector3 forward, Vector3 velocity, bool grounded, float crouch,
                             float dt, const engine::Scene &scene, bool swimming) {
    dt = std::clamp(dt, 0.f, .1f);
    footsteps_.clear();
    swim_+=(float(swimming)-swim_)*(1-std::exp(-8*dt));swimClock_+=dt;
    if(swimming){grounded=true;crouch=0;}
    const float speed = Vector3Length({velocity.x, 0, velocity.z});
    const int state = !grounded      ? int(engine::CharacterAnimationState::Jump)
                      : crouch > .5f ? (speed > .1f ? 5 : 4)
                      : speed<.1f ? 0 : speed>(settings_.walkSpeed + settings_.runSpeed) * .5f ? 2
                                                                                               : 1;
    if (state != state_) {
        from_ = local_;
        fade_ = 0;
        clock_ = 0;
        state_ = state;
        for (auto &s : support_)
            s.active = false;
    }
    const auto &binding = settings_.states[state];
    float timeRate = binding.rate;
    if (state == 1 || state == 2 || state == 5)
        timeRate *= std::clamp(speed / (state == 2 ? settings_.runSpeed : settings_.walkSpeed), .15f, 2.5f);
    const float previousClock = clock_;
    clock_ += dt * timeRate;
    if (grounded && !swimming && speed > .1f && dt > 0 &&
        (state == 1 || state == 2 || state == 5)) {
        int clip = 0;
        while (clip < clipCount_ && binding.clip != clips_[clip].name)
            ++clip;
        const float duration = (clips_[clip].keyframeCount - 1) / 60.f;
        // Compare intervals, not exact frames: supports low FPS and changed playback rates.
        for (int cycle = int(previousClock / duration); cycle <= int(clock_ / duration); ++cycle)
            for (const auto &contact : contacts_[clip]) {
                const float time = cycle * duration + contact.seconds;
                if (time > previousClock && time <= clock_)
                    footsteps_.push_back(contact.side);
            }
    }
    fade_ += dt / settings_.transition;
    float seconds = clock_;
    if (!grounded) {
        const auto it = std::find_if(info_.clips.begin(), info_.clips.end(),
                                     [&](const auto &c) { return c.name == binding.clip; });
        if (wasGrounded_)
            launch_ = std::max(velocity.y, 2.f);
        const float phase =
            velocity.y > 0 ? Lerp(settings_.jumpTakeoff, settings_.jumpApex, smooth(1 - velocity.y / launch_))
                           : Lerp(settings_.jumpApex, settings_.jumpLanding, smooth(-velocity.y / launch_));
        seconds = it->duration * phase;
    }
    wasGrounded_ = grounded;
    evaluate(state, seconds, root, forward, grounded, crouch, scene, smooth(fade_));
}
void CharacterPlayer::preview(int state, float seconds, Vector3 root, const engine::Scene &scene) {
    footsteps_.clear();
    swim_=0;
    if (!std::isfinite(seconds))
        seconds = 0;
    state_ = std::clamp(state, 0, engine::characterStateCount - 1);
    from_.clear();
    for (auto &s : support_)
        s.active = false;
    evaluate(state_, std::max(0.f, seconds) * settings_.states[state_].rate, root, {0, 0, 1}, state_ != 3,
             state_ >= 4 ? 1.f : 0.f, scene, 1);
}
void CharacterPlayer::previewClip(const std::string &clip, float seconds, Vector3 root,
                                  const engine::Scene &scene) {
    check(std::any_of(info_.clips.begin(), info_.clips.end(), [&](const auto &c) { return c.name == clip; }),
          "Clip de previa ausente.");
    const auto before = settings_;
    settings_.states[0] = {clip, 1};
    settings_.footIK = false;
    try {
        preview(0, seconds, root, scene);
        settings_ = before;
    } catch (...) {
        settings_ = before;
        throw;
    }
}
void CharacterPlayer::evaluate(int state, float seconds, Vector3 root, Vector3 forward, bool grounded,
                               float crouch, const engine::Scene &scene, float blend) {
    local_ = sample(state, seconds, state != 3, &clipPhase_);
    if (from_.size() == local_.size() && blend < 1)
        for (std::size_t n = 0; n < local_.size(); ++n)
            local_[n] = mix(from_[n], local_[n], blend);
    if(swim_>.001f) {
        const float phase=swimClock_*3.5f;
        auto rest=model_.skeleton.bindPose;
        for(std::size_t n=0;n<local_.size();++n) {
            auto target=info_.parents[n]<0?rest[n]:local(rest[n],rest[info_.parents[n]]);
            const auto &name=info_.bones[n];float rx=0,rz=0;
            for(int side=0;side<2;++side) {
                const float sign=side?1.f:-1.f,cycle=std::sin(phase+side*PI);
                if(int(n)==info_.leg[side][0])rx=.22f*cycle;
                if(int(n)==info_.leg[side][1])rx=.22f+.2f*std::max(0.f,-cycle);
                if(name.find(side?"RightArm":"LeftArm")!=std::string::npos){rx=.35f*cycle;rz=sign*(.65f+.18f*std::cos(phase));}
                if(name.find(side?"RightForeArm":"LeftForeArm")!=std::string::npos)rx=-.6f-.2f*cycle;
            }
            if(int(n)==info_.hips)rx=.12f;
            target.rotation=QuaternionMultiply(target.rotation,QuaternionFromEuler(rx,0,rz));
            local_[n]=mix(local_[n],target,swim_);
        }
    }
    for (auto n : order_)
        pose_[n] = info_.parents[n] < 0 ? local_[n] : world(local_[n], pose_[info_.parents[n]]);
    const auto bind = model_.skeleton.bindPose[info_.hips].translation;
    const auto hip = pose_[info_.hips].translation;
    float jumpRise = 0;
    if (state == 3) {
        auto first = sample(state, 0, false);
        std::vector<Transform> zero(first.size());
        for (auto n : order_)
            zero[n] = info_.parents[n] < 0 ? first[n] : world(first[n], zero[info_.parents[n]]);
        jumpRise = std::max(0.f, hip.y - zero[info_.hips].translation.y);
    }
    for (auto &p : pose_)
        p.translation = Vector3Subtract(p.translation, {hip.x - bind.x, jumpRise, hip.z - bind.z});
    const float scale = settings_.height / bindHeight_;
    const float yaw = std::atan2(forward.x, forward.z) + settings_.yaw * DEG2RAD;
    const auto offset = Vector3RotateByQuaternion(Vector3Scale({bind.x, bindFloor_, bind.z}, scale),
                                                  QuaternionFromAxisAngle({0, 1, 0}, yaw));
    const auto origin = Vector3Add(Vector3Subtract(root, offset), {0, settings_.groundOffset, 0});
    model_.transform = MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)),
                                      MatrixTranslate(origin.x, origin.y, origin.z));
    if (crouch > 0) {
        const float top =
            Vector3Transform(pose_[info_.head].translation, model_.transform).y + headTop_ * scale;
        const float excess = std::max(0.f, top - (root.y + settings_.height - .5f * crouch));
        for (auto &p : pose_)
            p.translation.y -= excess / scale;
    }
    if (grounded && settings_.footIK && swim_<.01f)
        groundFeet(scene, forward);
    else
        for (auto &s : support_)
            s.active = false;
    dirty_ = true;
}
Vector3 CharacterPlayer::boneWorld(int n) const {
    return Vector3Transform(pose_.at(n).translation, model_.transform);
}
void CharacterPlayer::rotateSubtree(int bone, Quaternion delta, Vector3 pivot) {
    for (auto n : order_) {
        int ancestor = n;
        while (ancestor >= 0 && ancestor != bone)
            ancestor = info_.parents[ancestor];
        if (ancestor < 0)
            continue;
        pose_[n].translation =
            Vector3Add(pivot, Vector3RotateByQuaternion(Vector3Subtract(pose_[n].translation, pivot), delta));
        pose_[n].rotation = QuaternionNormalize(QuaternionMultiply(delta, pose_[n].rotation));
    }
}
void CharacterPlayer::groundFeet(const engine::Scene &scene, Vector3 forward) {
    const float scale = settings_.height / bindHeight_;
    const auto inverse = MatrixInvert(model_.transform);
    for (int side = 0; side < 2; ++side) {
        const int h = info_.leg[side][0], k = info_.leg[side][1], f = info_.leg[side][2];
        auto target = boneWorld(f);
        const auto hip = boneWorld(h);
        const float floor = groundAt(target, hip.y + .1f, scene);
        if (!std::isfinite(floor)) {
            support_[side].active = false;
            continue;
        }
        const float sole =
            std::clamp((model_.skeleton.bindPose[f].translation.y - bindFloor_) * scale, .02f, .2f);
        const float lift = target.y - floor - sole;
        auto &support = support_[side];
        if (lift > .13f || Vector3Distance(support.point, target) > .28f ||
            Vector3DotProduct(support.heading, forward) < .7f)
            support.active = false;
        if (lift < .055f && !support.active) {
            support = {Vector3{target.x, floor + sole, target.z}, forward, true};
        }
        if (support.active)
            target = support.point;
        else
            target.y = std::max(target.y, floor + sole);
        target.y = std::max(target.y, floor + sole);
        const auto a = pose_[h].translation, b = pose_[k].translation, c = pose_[f].translation;
        const auto footRotation = pose_[f].rotation;
        const float upper = Vector3Distance(a, b), lower = Vector3Distance(b, c);
        if (upper < .0001f || lower < .0001f)
            continue;
        auto localTarget = Vector3Transform(target, inverse);
        auto direction = Vector3Subtract(localTarget, a);
        const float distance =
            std::clamp(Vector3Length(direction), std::abs(upper - lower) + .001f, (upper + lower) * .985f);
        direction = Vector3Normalize(direction);
        localTarget = Vector3Add(a, Vector3Scale(direction, distance));
        auto pole = Vector3Subtract(b, a);
        pole = Vector3Subtract(pole, Vector3Scale(direction, Vector3DotProduct(pole, direction)));
        if (Vector3Length(pole) < .001f) {
            pole = Vector3Subtract(Vector3Transform(forward, inverse), Vector3Transform({}, inverse));
            pole = Vector3Subtract(pole, Vector3Scale(direction, Vector3DotProduct(pole, direction)));
        }
        if (Vector3Length(pole) < .001f)
            pole = Vector3CrossProduct(direction, {1, 0, 0});
        const float along = (upper * upper - lower * lower + distance * distance) / (2 * distance);
        const auto knee = Vector3Add(
            Vector3Add(a, Vector3Scale(direction, along)),
            Vector3Scale(Vector3Normalize(pole), std::sqrt(std::max(0.f, upper * upper - along * along))));
        rotateSubtree(h, QuaternionFromVector3ToVector3(Vector3Subtract(b, a), Vector3Subtract(knee, a)), a);
        const auto newKnee = pose_[k].translation;
        rotateSubtree(k,
                      QuaternionFromVector3ToVector3(Vector3Subtract(pose_[f].translation, newKnee),
                                                     Vector3Subtract(localTarget, newKnee)),
                      newKnee);
        // An ankle is independent of the knee: retain authored sole orientation
        // after leg IK.
        rotateSubtree(f, QuaternionMultiply(footRotation, QuaternionInvert(pose_[f].rotation)),
                      pose_[f].translation);
    }
}
void CharacterPlayer::draw(Shader shader) const {
    for (int m = 0; m < model_.materialCount; ++m)
        model_.materials[m].shader = shader;
    if (dirty_) {
        ModelAnimPose frame = const_cast<Transform *>(pose_.data());
        ModelAnimation anim{};
        anim.boneCount = unsigned(pose_.size());
        anim.keyframeCount = 1;
        anim.keyframePoses = &frame;
        UpdateModelAnimation(model_, anim, 0);
        dirty_ = false;
    }
    DrawModel(model_, {}, 1, WHITE);
}
} // namespace game
