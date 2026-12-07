#include "game/NeutralIdle.hpp"
#include "game/ExplorerAssets.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace game {
namespace {
Quaternion facing(Vector3 forward, Vector3 up = {0,1,0}) {
    const auto right = Vector3Normalize(Vector3CrossProduct(up,forward));
    const auto f = Vector3Normalize(Vector3CrossProduct(right,up));
    Matrix m=MatrixIdentity();
    m.m0=right.x;m.m1=right.y;m.m2=right.z;
    m.m4=up.x;m.m5=up.y;m.m6=up.z;
    m.m8=f.x;m.m9=f.y;m.m10=f.z;
    return QuaternionFromMatrix(m);
}
}

NeutralIdle::NeutralIdle() {
    const auto* cursor=assets::neutralIdle;
    const auto* end=cursor+assets::neutralIdleSize;
    const auto read=[&](void* dest,std::size_t size) {
        if (size>static_cast<std::size_t>(end-cursor)) throw std::runtime_error("Clip Mixamo incompleto.");
        std::memcpy(dest,cursor,size);cursor+=size;
    };
    char magic[8];unsigned int joints=0,count=0;
    read(magic,8);read(&joints,4);read(&count,4);read(&fps_,4);
    if (std::memcmp(magic,"VALIDL01",8) || joints!=20 || count<2 || count>2000 || !std::isfinite(fps_) || fps_<1 || fps_>240)
        throw std::runtime_error("Clip Mixamo invalido.");
    frames_.resize(count);
    for (auto& frame:frames_) for (auto& joint:frame) {
        read(&joint.position,sizeof(Vector3));read(&joint.rotation,sizeof(Quaternion));
        const auto p=joint.position;const auto q=joint.rotation;
        if (!std::isfinite(p.x+p.y+p.z+q.x+q.y+q.z+q.w) || Vector3Length(p)>4 ||
            std::abs(QuaternionLength(q)-1)>.001f) throw std::runtime_error("Pose Mixamo invalida.");
    }
    if (cursor!=end) throw std::runtime_error("Clip Mixamo contem dados extras.");
}

const NeutralIdle& neutralIdle() { static const NeutralIdle clip;return clip; }

CharacterSkinPose NeutralIdle::sample(float seconds) const {
    if (!std::isfinite(seconds)) seconds=0;
    float time=std::fmod(seconds,duration());
    if (time<0) time+=duration();
    const float frame=time*fps_;
    const auto index=std::min(static_cast<std::size_t>(frame),frames_.size()-2);
    const float blend=std::clamp(frame-index,0.0f,1.0f);
    CharacterSkinPose pose;
    for (std::size_t i=0;i<pose.size();++i) {
        pose[i].position=Vector3Lerp(frames_[index][i].position,frames_[index+1][i].position,blend);
        pose[i].rotation=QuaternionNormalize(QuaternionSlerp(frames_[index][i].rotation,frames_[index+1][i].rotation,blend));
    }
    return pose;
}

CharacterSkinPose proceduralSkinPose(const ExplorerPose& pose,const std::array<Vector3,20>& rest) {
    CharacterSkinPose result;
    const auto bone=[&](int index,Vector3 start,Vector3 end,Vector3 restDirection,Quaternion basis) {
        const auto current=Vector3Normalize(Vector3Subtract(end,start));
        const auto original=Vector3Normalize(Vector3RotateByQuaternion(restDirection,basis));
        result[index]={start,QuaternionMultiply(QuaternionFromVector3ToVector3(original,current),basis)};
    };
    result[0]={pose.pelvis,pose.pelvisRotation};
    const Vector3 spine[]{pose.lumbar,pose.thorax,pose.chest,pose.neck,pose.head};
    const Quaternion basis[]{pose.lumbarRotation,pose.thoraxRotation,pose.chestRotation,
        QuaternionSlerp(pose.chestRotation,pose.headRotation,.5f)};
    for (int i=1;i<5;++i) bone(i,spine[i-1],spine[i],Vector3Subtract(rest[i+1],rest[i]),basis[i-1]);
    result[5]={pose.head,pose.headRotation};
    for (int side=0;side<2;++side) {
        const int arm=side==0?6:13;
        bone(arm,pose.shoulder[side],pose.elbow[side],Vector3Subtract(rest[arm+1],rest[arm]),pose.chestRotation);
        bone(arm+1,pose.elbow[side],pose.hand[side],Vector3Subtract(rest[arm+2],rest[arm+1]),pose.chestRotation);
        bone(arm+2,pose.hand[side],Vector3Add(pose.hand[side],Vector3Subtract(pose.hand[side],pose.elbow[side])),
            Vector3Subtract(rest[arm+2],rest[arm+1]),pose.chestRotation);
    }
    for (int side=0;side<2;++side) {
        const int leg=side==0?9:16;
        const auto& foot=pose.foot[side];
        const auto hip=Vector3Add(result[0].position,Vector3RotateByQuaternion(Vector3Subtract(rest[leg],rest[0]),result[0].rotation));
        const auto solved=solveLeg(hip,foot.ankle,foot.bendForward);
        result[leg]={hip,legRotation(Vector3Subtract(rest[leg+1],rest[leg]),Vector3Subtract(solved.knee,hip),foot.bendForward)};
        result[leg+1]={solved.knee,legRotation(Vector3Subtract(rest[leg+2],rest[leg+1]),Vector3Subtract(solved.ankle,solved.knee),foot.bendForward)};
        result[leg+2]={solved.ankle,QuaternionMultiply(facing(foot.forward,foot.normal),QuaternionFromAxisAngle({1,0,0},foot.pitch))};
        result[leg+3]={Vector3Add(solved.ankle,Vector3RotateByQuaternion(Vector3Subtract(rest[leg+3],rest[leg+2]),result[leg+2].rotation)),result[leg+2].rotation};
    }
    return result;
}
CharacterSkinPose characterSkinPose(const ExplorerPose& pose,const std::array<Vector3,20>& rest) {
    return pose.nativeValid ? pose.nativeSkin : proceduralSkinPose(pose,rest);
}
} // namespace game
