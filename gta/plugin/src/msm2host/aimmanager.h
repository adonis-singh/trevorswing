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
// +0x48), combat actions ([cache+0xd0] 0x115bac0 answers none), the [cache+0x208] lock-on (0xfc6450 changes nothing
// without its +0x320), the aim target entity behind +0xb9e0 (0x10434b0; +0xb9e0 keeps the activation's 0), the slow
// motion's countdown (0x104b360 / 0x104de00; TimeScale throws) and the aim events (MSM2 audio, no GTA receiver).
// Selector [cache+0x78] 0x1069280: 0 or 1 on every recorded call (mount.cpp), never 4 / 6, which is all it reads.
// Setting 0x53 test 0xbbc910: 0 on all 106,129 recorded calls (testset.1004-0159 gate_bbc).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/ability_lock.h"
#include "msm2/aim_manager.h"

namespace msm2host {

class HostTmInput;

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
};

// The update's camera calls.
class AimManagerHost {
public:
    virtual ~AimManagerHost() = default;
    virtual void cameraCut(float time) = 0;      // 0x105bf70(cm, time, &zero, 0, 0) on the active hero camera
    virtual void lookMoverGyro(uint8_t v) = 0;   // the camera actor's LookCameraMover +0x282
};

class HostAimManager {
public:
    HostAimManager();
    ~HostAimManager();
    void activate();  // 0x10455e0's words: the traversal's mode entry
    void frame(const AimManagerFrame& f, AimManagerHost& h);
    int32_t type() const;  // +0x68

private:
    std::unique_ptr<msm2::aim::AimManager> m_;
};

}  // namespace msm2host
