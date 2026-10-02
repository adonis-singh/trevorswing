// MSM2 HeroStateJumpOverLedge and HeroStateWallRunTopCrest on the host, all port code (port/state/air_crest.cpp,
// docs/re/swing-state-machine.md "Jump over ledge and wall run top crest"). Both states are a HeroStateJump driver
// (AirDriver's) with a tail at +0x3a0 (OverLedgeTail; TopCrest adds TopCrestTail +0x498..+0x4f8). This file is the
// OverLedge part:
//   HTM +0x608 TransitionWallRunTopCrest 0x1129d30:  topCrest()
//   HTM +0x600 TransitionJumpOverLedge 0x1129910:    jumpOverLedge()
//   OnEnter 0x12f35c0 / 0x1434000 after JumpOnEnter:  OverLedgeEnter, the calls of OverLedgeEnterTail (TopCrest: then
//                                                     TopCrestEnterTail)
//   Motion vf41 with the vf56 / vf57 overrides:       OverLedgeMotionCalls for AirMotionOverLedge
//   CheckTransitions 0x12f3970:                       check() over the caller's AirCheckTransitions
//   OnExit 0x12f39d0:                                 exit() over the caller's JumpOnExit
// Ledge handles are the LS LedgePath entities (ZipLedgeWorld: path index + 1, high dword 0), resolved through `ledges`. camMgr is the
// HeroCameraManager bytes the host keeps (the hint at +0x14c..+0x158). MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/ledge.h"
#include "msm2/state_air_crest.h"

namespace msm2host {

class HostCamera;
class CameraTargetCalls;

// tools/overledge_tuning.py snapshot (.tsol).
struct OverLedgeTuning {
    msm2::state::TopCrestConfig cfg;   // 0x107dd60([cache+0x80]) + 0xf0: HeroWallRunConfig CrestVaultData
    msm2::state::TopCrestRow rows[3];  // CrestVaultData.OutSpeedData (0x1fd18d0(cfg, i))
    uint32_t typeId;                   // HeroStateJumpOverLedge transition data type id, global 0xb24762c
};
std::unique_ptr<OverLedgeTuning> loadOverLedgeTuning(const std::string& path);

// LedgeRef_Build(handle, t, flag) on an LS LedgePath handle.
msm2::state::LedgeRef BuildLedgeRef(msm2::ledge::RefLookup& ledges, uint64_t handle, float t, bool flag);
// [0x28a8970(&entity)] on an LS LedgePath entity: its world matrix with unit scale (MSM2's building ledge entities in
// dev/corners_turns: rotation identity, scale 1), in out; null when the entity does not resolve.
const msm2::state::EntityTransform* LedgeEntityTransform(msm2::ledge::RefLookup& ledges, uint32_t entity,
                                                         msm2::state::EntityTransform& out);

// The hero-side answers of the two request transitions: the jump button (HeroButtonCache [tm+0x60]) and the
// traversal tracker [[tm+0x658]+0x250].
class OverLedgeHero {
public:
    virtual ~OverLedgeHero() = default;
    virtual bool jumpPressed() = 0;                   // HeroButtonCache_Pressed 0x1056720(cache, 0xd69724b0, 0.25, 0, 0)
    virtual void consumeJump() = 0;                   // HeroButtonCache_Consume 0x1056b90(cache, 0xd69724b0, 0, 0, 0)
    virtual bool heroE38() = 0;                       // byte [[tm+0x50]+0xe38]
    virtual float trackerMomentum() = 0;              // 0xf2f7b0(tracker)
    virtual void releaseBlend(float a, float b) = 0;  // HTT_SetReleaseBlend 0xf33110
    virtual void setF3d0(float x) = 0;                // 0xf332d0
    virtual void setF3d4(float x) = 0;                // 0xf32840
    virtual void setF3d8(float x) = 0;                // 0xf32890
    virtual void jumpBlend(float a, float b) = 0;     // HTT_SetJumpBlend 0xf33280
    virtual float heroGravity() = 0;                  // 0xf2fcf0([tm+0x10]): component +0x158, else 22
};

// The OnEnter tail's engine calls on the host. now: the frame's g_now (the camera settle's start time).
class OverLedgeEnter final : public msm2::state::OverLedgeEnterCalls {
public:
    OverLedgeEnter(msm2::ledge::RefLookup& ledges, HostCamera& camera, CameraTargetCalls& target, uint8_t* camMgr,
                   double now)
        : ledges_(ledges), camera_(camera), target_(target), camMgr_(camMgr), now_(now) {}

    msm2::state::LedgeRef BuildLedgeRef(const uint8_t (&handle)[8], float t, bool flag) override;
    uint32_t ResolveHandle(const uint8_t (&handle)[8]) override;
    const msm2::state::EntityTransform* PlatformTransform(uint32_t platform) override;
    void CameraHold() override;
    void CameraTopCrest() override;
    void CameraHintSet(const msm2::Vec3& v) override;

private:
    msm2::ledge::RefLookup& ledges_;
    HostCamera& camera_;
    CameraTargetCalls& target_;
    uint8_t* camMgr_;
    double now_;
    msm2::state::EntityTransform plat_{};
};

// HeroCameraManager +0x14c..+0x158 = 0 (CameraHintClear of OnExit and of vf56).
void OverLedgeCameraHintClear(uint8_t* camMgr);

// The OverLedge motion's calls beyond AirMotionEnv. position: Driver_ActorPosition 0x29ba760 (the hero transform's
// row 3).
class OverLedgeMotionCalls final : public msm2::state::AirCrestCalls {
public:
    OverLedgeMotionCalls(const msm2::Vec3& position, uint8_t* camMgr) : position_(position), camMgr_(camMgr) {}
    msm2::Vec3 ActorPosition() override { return position_; }
    void CameraHintClear() override { OverLedgeCameraHintClear(camMgr_); }

private:
    msm2::Vec3 position_;
    uint8_t* camMgr_;
};

class HostOverLedge {
public:
    explicit HostOverLedge(const OverLedgeTuning& t) : t_(t) {}

    // The requested state of the last transition that returned true and its transition data.
    enum class Kind { JumpOverLedge, TopCrest };
    Kind kind() const { return kind_; }
    const msm2::state::OverLedgeData& request() const { return req_; }
    // A JumpOverLedge request another state built (ScaledAnimToLedge's CheckTransitions 0x121f7b0 / 0x121ee60).
    void requested(const msm2::state::OverLedgeData& d) { kind_ = Kind::JumpOverLedge, req_ = d; }

    // 0x1129d30(tm, &ref, speed, force); heroY = tm +0x714.
    bool topCrest(float heroY, const msm2::state::LedgeRef& ref, float speed, bool force, OverLedgeHero& hero);
    // 0x1129910(tm, speed, handle, t, flag, anim); heroY = tm +0x714.
    bool jumpOverLedge(float heroY, float speed, uint32_t handle, float t, bool flag, uint32_t anim,
                       msm2::ledge::RefLookup& ledges, OverLedgeHero& hero);

    // CheckTransitions 0x12f3970; jumpChecks() is the caller's AirCheckTransitions 0x12e8950.
    template <class F>
    static bool check(float vy, const msm2::state::OverLedgeTail& tail, F jumpChecks);
    // OnExit 0x12f39d0; jumpOnExit() is the caller's JumpOnExit 0x12e8050.
    template <class F>
    static void exit(msm2::state::OverLedgeTail& tail, uint8_t* camMgr, F jumpOnExit);

private:
    const OverLedgeTuning& t_;
    Kind kind_ = Kind::JumpOverLedge;
    msm2::state::OverLedgeData req_{};
};

template <class F>
bool HostOverLedge::check(float vy, const msm2::state::OverLedgeTail& tail, F jumpChecks) {
    struct Calls final : msm2::state::OverLedgeCheckCalls {
        F& f;
        explicit Calls(F& f) : f(f) {}
        bool Pickup() override { return false; }  // 0x1130c50: false without the [cache+0x2d8] object (none on the host)
        bool JumpChecks() override { return f(); }
    } c{jumpChecks};
    return msm2::state::OverLedgeCheckTransitions(vy, tail, c);
}

template <class F>
void HostOverLedge::exit(msm2::state::OverLedgeTail& tail, uint8_t* camMgr, F jumpOnExit) {
    struct Calls final : msm2::state::OverLedgeExitCalls {
        uint8_t* cam;
        F& f;
        Calls(uint8_t* cam, F& f) : cam(cam), f(f) {}
        void JumpOnExit() override { f(); }
        void LedgeEvent(uint32_t) override {}  // event 0x2a3eea0: no listener of it is hosted
        void CameraHintClear() override { OverLedgeCameraHintClear(cam); }
    } c{camMgr, jumpOnExit};
    msm2::state::OverLedgeOnExit(tail, c);
}

}  // namespace msm2host
