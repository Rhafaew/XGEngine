#include "game/MixamoAnimator.hpp"
#include "game/NeutralIdle.hpp"
#include "game/ExplorerAssets.hpp"
#include "game/ExplorerRig.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace game {
namespace {
float ease(float t) { t=std::clamp(t,0.0f,1.0f);return t*t*(3-2*t); }
CharacterSkinPose blend(const CharacterSkinPose& a,const CharacterSkinPose& b,float weight) {
    CharacterSkinPose pose;
    for(int i=0;i<20;++i) {
        pose[i].position=Vector3Lerp(a[i].position,b[i].position,weight);
        pose[i].rotation=QuaternionNormalize(QuaternionSlerp(a[i].rotation,b[i].rotation,weight));
    }
    return pose;
}
constexpr int parent[]{-1,0,1,2,3,4,3,6,7,0,9,10,11,3,13,14,0,16,17,18};
Quaternion heading(Vector3 forward) { return QuaternionFromAxisAngle({0,1,0},std::atan2(forward.x,forward.z)); }
struct Ground { float y; Vector3 normal{0,1,0}; bool found=false; };
Ground groundAt(Vector3 point,float ceiling,const engine::Scene& scene) {
    Ground result{-1000};
    if(scene.terrain) {
        const float y=scene.terrain->heightAt(point.x,point.z);
        if(y<=ceiling) result={y,scene.terrain->normalAt(point.x,point.z),true};
    }
    for(const auto& solid:scene.solids) {
        const auto b=solid.bounds;
        if(point.x>=b.min.x && point.x<=b.max.x && point.z>=b.min.z && point.z<=b.max.z && b.max.y<=ceiling && b.max.y>result.y)
            result={b.max.y,{0,1,0},true};
    }
    result.found=result.found && result.y>=ceiling-1.17f;
    return result;
}
// Preserve bind lengths even while blending clips with different postures.
void forwardKinematics(CharacterSkinPose& skin,CharacterSkinPose target) {
    for(int i=1;i<20;++i) {
        const int p=parent[i];
        const auto rest=Vector3Subtract(explorerRest[i],explorerRest[p]);
        auto offset=Vector3RotateByQuaternion(rest,skin[p].rotation);
        if(i==6 || i==13) // Retain captured clavicle motion (the clavicle is grouped at the chest).
            offset=Vector3Scale(Vector3Normalize(Vector3Subtract(target[i].position,target[p].position)),Vector3Length(rest));
        skin[i].position=Vector3Add(skin[p].position,offset);
    }
}
}

CharacterSkinPose MixamoClip::sample(float seconds) const {
    if(!std::isfinite(seconds)) seconds=0;
    float time=looping ? std::fmod(seconds,duration()) : std::clamp(seconds,0.0f,duration());
    if(time<0) time+=duration();
    const float frame=time*fps;
    const auto index=std::min(static_cast<std::size_t>(frame),frames.size()-2);
    return blend(frames[index],frames[index+1],std::clamp(frame-index,0.0f,1.0f));
}

const MixamoClip& mixamoClip(MixamoMotion motion) {
    static const auto clips=[] {
        std::array<MixamoClip,static_cast<int>(MixamoMotion::Count)> result;
        const auto* cursor=assets::mixamoMotions;
        const auto* end=cursor+assets::mixamoMotionsSize;
        const auto read=[&](void* out,std::size_t size) {
            if(size>static_cast<std::size_t>(end-cursor)) throw std::runtime_error("Biblioteca Mixamo incompleta.");
            std::memcpy(out,cursor,size);cursor+=size;
        };
        char magic[8];unsigned int count;
        read(magic,8);read(&count,4);
        if(std::memcmp(magic,"VALANM01",8) || count!=result.size()) throw std::runtime_error("Biblioteca Mixamo invalida.");
        for(auto& clip:result) {
            unsigned int frames,loop;read(&frames,4);read(&loop,4);
            read(&clip.fps,4);read(&clip.cycleDistance,4);read(&clip.phaseOffset,4);
            read(&clip.takeoff,4);read(&clip.apex,4);read(&clip.landing,4);
            if(frames<2 || frames>2000 || loop>1 || !std::isfinite(clip.fps) || clip.fps<1 || clip.fps>240 ||
                !std::isfinite(clip.cycleDistance) || clip.cycleDistance<0 || clip.cycleDistance>20 ||
                !std::isfinite(clip.phaseOffset) || clip.phaseOffset<0 || clip.phaseOffset>1 ||
                !std::isfinite(clip.takeoff+clip.apex+clip.landing) || clip.takeoff<0 || clip.takeoff>clip.apex ||
                clip.apex>clip.landing || clip.landing>(frames-1)/clip.fps)
                throw std::runtime_error("Metadados de animacao Mixamo invalidos.");
            clip.looping=loop!=0;clip.frames.resize(frames);
            for(auto& frame:clip.frames) for(auto& joint:frame) {
                read(&joint.position,sizeof(Vector3));read(&joint.rotation,sizeof(Quaternion));
                if(!std::isfinite(Vector3Length(joint.position)) || Vector3Length(joint.position)>4 ||
                    !std::isfinite(QuaternionLength(joint.rotation)) || std::abs(QuaternionLength(joint.rotation)-1)>.001f)
                    throw std::runtime_error("Quadro de animacao Mixamo invalido.");
            }
        }
        if(cursor!=end) throw std::runtime_error("Biblioteca Mixamo contem dados extras.");
        return result;
    }();
    const auto index=static_cast<std::size_t>(motion);
    if(index>=clips.size()) throw std::out_of_range("Animacao Mixamo desconhecida.");
    return clips[index];
}

void MixamoAnimator::update(Vector3 root,Vector3 velocity,bool grounded,bool swimming,float dt,
    const engine::Scene& scene,ExplorerPose& pose) {
    const auto& walk=mixamoClip(MixamoMotion::Walk);
    const auto& run=mixamoClip(MixamoMotion::Run);
    const auto& jump=mixamoClip(MixamoMotion::Jump);
    const auto& down=mixamoClip(MixamoMotion::CrouchDown);
    const auto& up=mixamoClip(MixamoMotion::CrouchUp);
    const float speed=Vector3Length({velocity.x,0,velocity.z});
    time_+=dt;
    run_=Lerp(run_,ease((speed-1.8f)/3.2f),1-std::exp(-7*dt));
    if(grounded && !swimming) phase_+=speed*dt/std::max(.5f,Lerp(walk.cycleDistance,run.cycleDistance,run_));
    phase_-=std::floor(phase_);
    auto raw=blend(walk.sample((phase_+walk.phaseOffset)*walk.duration()),
        run.sample((phase_+run.phaseOffset)*run.duration()),run_);
    auto idle=neutralIdle().sample(time_);
    // The legacy idle clip still includes a small XZ root offset.
    const auto idleRoot=idle[0].position;
    for(auto& joint:idle) {joint.position.x-=idleRoot.x;joint.position.z-=idleRoot.z;}
    raw=blend(idle,raw,pose.locomotion);
    if(pose.crouch>previousCrouch_+.00001f) rising_=false;
    else if(pose.crouch<previousCrouch_-.00001f) rising_=true;
    previousCrouch_=pose.crouch;
    if(pose.crouch>0) {
        const auto rest=mixamoClip(MixamoMotion::CrouchIdle).sample(time_);
        auto crouched=rising_ ? blend(rest,up.sample((1-pose.crouch)*up.duration()),ease((1-pose.crouch)*5)) :
            blend(down.sample(pose.crouch*down.duration()),rest,ease((pose.crouch-.8f)*5));
        raw=blend(raw,crouched,ease(pose.crouch*4));
    }
    if(!grounded && !swimming) {
        if(wasGrounded_ || !initialized_) launchSpeed_=std::max(2.0f,velocity.y>0 ? velocity.y : 5.42f);
        jumpClock_=velocity.y>0 ? Lerp(jump.takeoff,jump.apex,ease(1-velocity.y/launchSpeed_)) :
            Lerp(jump.apex,jump.landing,ease(-velocity.y/launchSpeed_));
    } else if(!wasGrounded_ && !swimming) jumpClock_=jump.landing;
    else jumpClock_+=dt*2;
    const float jumpTarget=swimming ? 0 : !grounded ? 1 : 1-ease((jumpClock_-jump.landing)/.4f);
    jumpWeight_=Lerp(jumpWeight_,jumpTarget,1-std::exp(-22*dt));
    raw=blend(raw,jump.sample(jumpClock_),jumpWeight_);
    pose.gaitPhase=phase_;
    pose.runWeight=run_;
    pose.clipMix=pose.swimming>.5f ? "Nado procedural" : jumpWeight_>.5f ? "Jump" :
        pose.crouch>.5f ? (pose.crouch>.96f ? "Crouch Idle 01" : rising_ ? "Crouch To Stand" : "Standing To Crouched") :
        pose.locomotion<.5f ? "Neutral Idle" : run_>.5f ? "Standard Run + Walking" : "Walking + Standard Run";
    wasGrounded_=grounded;
    filtered_=initialized_ ? blend(filtered_,raw,1-std::exp(-35*dt)) : raw;
    raw=filtered_;
    const auto yaw=heading(pose.forward);
    CharacterSkinPose skin;
    for(int i=0;i<20;++i) skin[i]={Vector3Add(root,Vector3RotateByQuaternion(raw[i].position,yaw)),QuaternionMultiply(yaw,raw[i].rotation)};
    forwardKinematics(skin,skin);
    const auto procedural=proceduralSkinPose(pose,explorerRest);
    // Swimming and crouch-walking have no matching supplied clip. Blend the
    // existing solver for those parts, preserving captured crouched upper body.
    skin=blend(skin,procedural,pose.swimming);
    forwardKinematics(skin,skin);
    if(grounded && pose.crouch>0) {
        const float maxHead=root.y+1.80f-.50f*pose.crouch-.015f;
        const float excess=std::max(0.0f,skin[5].position.y+explorerHeadTopOffset-maxHead);
        for(auto& joint:skin) joint.position.y-=excess;
    }
    Vector3 targets[2];Quaternion footRotation[2],toeRotation[2];Vector3 poles[2];bool supported[2]{};
    for(int side=0;side<2;++side) {
        const int leg=side==0?9:16,ankle=leg+2;
        auto target=skin[ankle].position;
        auto rotation=skin[ankle].rotation;
        const auto toeRelative=QuaternionMultiply(QuaternionInvert(rotation),skin[ankle+1].rotation);
        const float fallback=std::max(pose.swimming,pose.crouch*pose.locomotion);
        target=Vector3Lerp(target,pose.foot[side].ankle,fallback);
        rotation=QuaternionSlerp(rotation,procedural[ankle].rotation,fallback);
        auto& support=support_[side];
        const bool contact=grounded && !swimming && raw[ankle].position.y<explorerAnkleHeight+.045f && fallback<.1f;
        if(!contact) support.active=support.released=false;
        if(contact && !support.active && !support.released) support={target,pose.forward,true,false};
        if(support.active) {
            if(speed<.05f) support.ankle=Vector3Lerp(support.ankle,target,1-std::exp(-10*dt));
            const float angle=std::acos(std::clamp(Vector3DotProduct(support.heading,pose.forward),-1.0f,1.0f));
            const auto error=Vector3Subtract(support.ankle,root);
            const Vector3 right{pose.forward.z,0,-pose.forward.x};
            const float lateral=(side==0?-1.0f:1.0f)*Vector3DotProduct(error,right);
            if(angle>24*DEG2RAD || Vector3Length({error.x,0,error.z})>.55f || lateral<.02f || lateral>.35f) {
                support.active=false;support.released=true;
            } else { target.x=support.ankle.x;target.z=support.ankle.z; }
        }
        auto ground=groundAt(target,root.y+.52f,scene);
        if(grounded && ground.found && !swimming) {
            const auto tilt=QuaternionFromVector3ToVector3({0,1,0},ground.normal);
            rotation=QuaternionMultiply(tilt,rotation);
            const float sole=std::min(Vector3RotateByQuaternion({0,-explorerAnkleHeight,-.07f},rotation).y,
                Vector3RotateByQuaternion({0,-explorerAnkleHeight,.19f},rotation).y);
            const float minimum=ground.y+.012f-sole;
            target.y=std::max(target.y,minimum);
            supported[side]=contact || fallback>.5f;
            if(supported[side]) target.y=minimum;
        }
        pose.ankleContact[side]=supported[side];
        targets[side]=target;footRotation[side]=rotation;
        toeRotation[side]=QuaternionMultiply(rotation,QuaternionSlerp(toeRelative,{0,0,0,1},fallback));
        poles[side]=Vector3Subtract(skin[leg+1].position,skin[leg].position);
    }
    // Lower the pelvis when a planted ankle cannot be reached; never stretch.
    if(grounded) for(int side=0;side<2;++side) if(supported[side]) {
        const int leg=side==0?9:16;
        const auto hipOffset=Vector3Subtract(skin[leg].position,skin[0].position);
        const auto delta=Vector3Subtract(targets[side],skin[leg].position);
        const float reach=explorerThighLength+explorerShinLength-.005f;
        const float height=std::sqrt(std::max(.01f,reach*reach-delta.x*delta.x-delta.z*delta.z));
        const float excess=std::max(0.0f,skin[0].position.y-(targets[side].y+height-hipOffset.y));
        for(auto& joint:skin) joint.position.y-=excess;
    }
    for(int side=0;side<2;++side) {
        const int leg=side==0?9:16;
        const auto hip=skin[leg].position;
        const auto solved=solveLeg(hip,targets[side],poles[side]);
        const Vector3 positions[]{hip,solved.knee,solved.ankle};
        for(int i=0;i<2;++i) {
            const auto old=Vector3RotateByQuaternion(Vector3Subtract(explorerRest[leg+i+1],explorerRest[leg+i]),skin[leg+i].rotation);
            const auto direction=Vector3Subtract(positions[i+1],positions[i]);
            skin[leg+i].position=positions[i];
            skin[leg+i].rotation=QuaternionNormalize(QuaternionMultiply(QuaternionFromVector3ToVector3(old,direction),skin[leg+i].rotation));
        }
        skin[leg+2]={solved.ankle,footRotation[side]};
        skin[leg+3]={Vector3Add(solved.ankle,Vector3RotateByQuaternion(Vector3Subtract(explorerRest[leg+3],explorerRest[leg+2]),footRotation[side])),toeRotation[side]};
    }
    pose.nativeSkin=skin;pose.nativeValid=true;initialized_=true;
}
} // namespace game
