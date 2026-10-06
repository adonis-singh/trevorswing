// MSM2 HeroStateVaultDismount on the host, all port code (port/state/vault_dismount.cpp): the drop down the far side
// of a low wall that SprintMountToVault requests when its clip ends. The processor plays the clip with its
// horizontal root motion and scales the vertical motion to reach the ground its sweeps find; the driver leaves at the
// clip's exit events.
//   entry frame:  enter() = driver OnEnter 0x133de80, processor OnEnter 0x133cf90; motion()
//   later frames: check() = CheckTransitions 0x133e050 (an exit runs both OnExits), else motion()
// motion() = driver batch 0x133e410, processor batch 0x133d320, then the camera callback 0x133e700 (camera manager
// update). The graph advances between check() and motion().
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <memory>

#include "msm2/state_vault_dismount.h"
#include "scaledledge.h"

namespace msm2::tracker {
class TrackerHost;
}

namespace msm2host {

class SwingAnim;

struct VaultDismountFrame {
    double now;                          // game clock 0xc10e6e0
    float dt;
    uint32_t frame;                      // frame counter 0xc10e708 (collision results are read on a later frame)
    Mat4 hero;                           // hero world matrix (feet origin)
    msm2::Mat3 camera;                   // camera rotation: +0x18 of cm vf+0x78 is its forward row
    uint8_t moverF716;                   // MoverStandard +0x716
    msm2::state::TransitionManager* tm;
    World* world;
    uint8_t* moverImage;                 // MoverStandard image; the processor writes +0x154 and +0x77c
    msm2::tracker::Tracker* tracker;     // [cache+0x250]: the processor OnEnter sets fall mode 3
    msm2::tracker::TrackerHost* trackerHost;
};

// The HeroCameraManager calls of the driver.
class VaultDismountCamera {
public:
    virtual ~VaultDismountCamera() = default;
    virtual Vec3 target() = 0;                     // cm vf+0x120(&buf, 0) +0x30
    virtual void enter() = 0;                      // cm +0x80 = 3, +0x84 = 2
    virtual void targetAt(const Vec3& p, bool blend) = 0;  // 0x1061090(cm, 0, &p, blend)
    virtual uint32_t handle() = 0;                 // cm +0x220
    virtual void release() = 0;                    // 0x105c380(cm, 0, 0)
    // 0x29bd7b0(h) is a FollowModifierTargetFacing (0xae74670): 0x9ad7c0(it, dir), true; else false.
    virtual bool facingUpdate(uint32_t h, const Vec3& dir) = 0;
    virtual uint32_t facingCreate(const Vec3& dir) = 0;  // 0x105fce0(cm, &h, 0, {dir, 360, 720, 0.5, .., -1})
};

// The exits of the state; true when the host took the transition. The state then runs its OnExits.
class VaultDismountHost {
public:
    virtual ~VaultDismountHost() = default;
    // TM +0x68 (0, 0, 0, anim != 0, anim or -1, 0, 1.0, ...): HeroStateIdle with the idle outro clip.
    virtual bool idle(uint32_t anim) = 0;
    // TM +0x70 (type, 0, 0, 0, anim, anim, 0x6c5e4010, 0.0, ...): HeroStateRun with the move outro clip.
    virtual bool move(uint8_t type, uint32_t anim) = 0;
    // TM +0x6f0 (0x1134ec0 data, +0x10 = strafe): HeroStateStrafeStand.
    virtual bool strafe(bool strafe) = 0;
    // TM +0xb0 TransitionFall(&(0, 0, 0), 1, null).
    virtual bool fall() = 0;
    // RequestTransition HeroStateJumpLandIdle 0xb250bc0 (data 0x1365e90: +0x48 anim, +0x33 f33).
    virtual bool landIdle(uint32_t anim, uint8_t f33) = 0;
    // RequestTransition HeroStateJumpLand 0xb246af0 (data 0x12e5f60: +0x48 anim, +0x45 f45).
    virtual bool land(uint32_t anim, uint8_t f45) = 0;
};

class HostVaultDismount {
public:
    explicit HostVaultDismount(SwingAnim& anim);
    ~HostVaultDismount();

    // The request (data 0x133d560): +0x30 anim, +0x34 radius, +0x38 bits, +0x24 dir when dir is set.
    void enter(uint32_t anim, float radius, uint8_t bits, const Vec3* dir, const VaultDismountFrame& f,
               VaultDismountCamera& cam);
    // True when the state left (the host took an exit and both OnExits ran).
    bool check(const VaultDismountFrame& f, VaultDismountHost& h, VaultDismountCamera& cam);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const VaultDismountFrame& f, VaultDismountHost& h, VaultDismountCamera& cam);
    // MoverStandard_Move of this frame.
    HostScaledLedge::Motion motion(const VaultDismountFrame& f, VaultDismountCamera& cam);

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
