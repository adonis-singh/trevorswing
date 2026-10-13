// HeroAimManagerLocal ([cache+0x128]) on the host: its activation 0x10455e0's words and, once per traversal frame
// before the hero states, the update 0x104c100 (msm2::aim, port/aimmode/manager.cpp). Its +0x68, the aim type, is
// what every hosted "[cache+0x128] +0x68" reader takes (TransitionIdle, TM +0x298, the Idle / JumpLandIdle /
// RollLand / Run checks, the swing start and the landing in the air).
//
// Answers (docs/log/claude-aim.md): the ability lock and HeroMacroState flags are the host's; the binding queries are
// HostTmInput's; the camera is the host camera (the camera system's active camera while the traversal runs: 0x105e270
// true; 0x105e100's +0x1ac camera never exists); the cut 0x105bf70 is HostCamera::cut / cutPush and the LookCameraMover
// +0x282 the host mover's gyro_on; the PerchTargeting +0xf9c is the host's. HeroAimModeConfig is hero_aimmode.config
// (MinAimModeDuration 0, TimeScaleData 0.2 / 0.25 / 8 / 0; AimingRequiresRepress unset there: 0). Not hosted, named:
// game setting 0x54 (not in the input snapshot; +0xca5c keeps the activation's 0, read only by the unhosted 0x1047c70 /
// 0x1047ce0 / 0x104eaa0), the gadgets RemoteHackManager (+0xba78, 0xfebb40) and InvestigationScannerControl (+0xba7c
// +0x48), combat actions ([cache+0xd0] 0x115bac0 answers none), the aim target entity behind +0xb9e0 (0x10434b0; +0xb9e0 keeps the activation's 0), the slow
// motion's countdown (0x104b360 / 0x104de00; TimeScale throws) and the aim events (MSM2 audio, no GTA receiver).
// Selector [cache+0x78] 0x1069280: 0 or 1 on every recorded call (mount.cpp), never 4 / 6, which is all it reads.
// Setting 0x53 test 0xbbc910: 0 on all 106,129 recorded calls (testset.1004-0159 gate_bbc).
//
// The camera view collision (msm2/aim_view.h): record 0, whose point AimAngleGeneratorLocal's source 0x40 takes in aim
// mode, runs each frame after the update: its result 0x104a090 (ClassInfo +0x10 batch 0x104da90), then its request
// 0x1049bd0 (+0x28 batch 0x104cae0) on the host camera and the hero's transform (no combat weapon, so range 256 and the
// hero's transform as the body; the lock-on +0xca74 is 0). Not MSM2 here, named: the queries are the World's GTA
// ray and 0.06 m sweep, done when issued and read at the next frame's result (MSM2's are asynchronous; the frame they
// finish in and the order of the +0x00 / +0x10 / +0x28 batches against each other are not recorded); a GTA hit has no
// MSM2 entity (0x2bf1720: none, so the ray's result is the one taken), hit flags (0) or material (0); the handles are
// the host's query serials. Records 1..4 (their points: 0x1048750 modes 1..4, read by the gadget aims) do not run.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/ability_lock.h"
#include "msm2/aim_manager.h"
#include "msm2/math.h"

namespace msm2host {

class HostTmInput;
class World;

// What the update reads from the host this frame.
struct AimManagerFrame {
    float dt;                       // the aim batch 0x104d500's dt
    double frameDt;                 // f64 0xc10e700
    double now;                     // game clock 0xc10e6e0 (ability lock times)
    HostTmInput* input;             // the aim bindings and HeroButtonCache (after HostTmInput::frame)
    msm2::abilitylock::Lock* lock;  // [cache+0x60]
    uint32_t macro;                 // HeroMacroState +0x4c
    bool cameraActive;              // 0x105e270: the host camera is the camera system's active camera
    uint8_t perchLock;              // [cache+0x248] PerchTargeting +0xf9c
    msm2::Mat4 camera;              // [cache+0x108] vf+0x80
    msm2::Mat4 hero;                // the hero's transform
    World* world;                   // the view collision's queries
};

// The update's camera calls.
class AimManagerHost {
public:
    virtual ~AimManagerHost() = default;
    virtual void cameraCut(float time) = 0;      // 0x105bf70(cm, time, &zero, 0, 0) on the active hero camera
    virtual void lookMoverGyro(uint8_t v) = 0;   // the camera actor's LookCameraMover +0x282
    virtual void targetTick() = 0;               // 0xfc6450([cache+0x208], 0.0): the attack picker's buffered press is dropped
};

class HostAimManager {
public:
    HostAimManager();
    ~HostAimManager();
    void activate();  // 0x10455e0's words: the traversal's mode entry
    void frame(const AimManagerFrame& f, AimManagerHost& h);
    int32_t type() const;  // +0x68
    // 0x1048750(m, &out, mode): the view collision record's aim point.
    msm2::Vec3 viewPoint(int32_t mode) const;

private:
    std::unique_ptr<msm2::aim::AimManager> m_;
    // Record 0's queries issued by the last request: their first hits (none: no hit).
    struct Query {
        uint32_t handle;
        bool hit;
        msm2::aim::ViewHit result;
    };
    Query ray_{}, sweep_{};
    uint32_t serial_ = 0;
};

}  // namespace msm2host
