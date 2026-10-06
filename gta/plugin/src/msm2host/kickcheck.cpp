// The swing kick's CheckTransitions on the host (kickcheck.h).
#include "kickcheck.h"

#include <stdexcept>
#include <string>

#include "msm2/state_idle.h"
#include "msm2/transition_window.h"
#include "msm2/transition_window_air.h"

namespace msm2host {

namespace st = msm2::state;

namespace {

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("HostKickCheck: unreachable for the no-target swing kick: ") + what);
}

constexpr float kDefaultWindow = 0.2f;  // .data 0x99e7aac
constexpr uint32_t kCombatLocation = 0x3b8958d4;
// The melee driver's globals: .data 0x99c181c and the landings' type ids (crc32 of the class names, static
// initializers 0x13f9e0 / 0x13fb10), read on the landing paths the swing kick never takes.
constexpr st::MeleeCheckGlobals kGlobals{0.04f, 0xce4e34fc, 0xa0a6ac58, 0xfc3aa5a3};
// TweakSyncLocal vf27's TransitionWallGrasp arguments, .data 0x99e8048 / 0x99e804c / byte 0x99e8050.
constexpr st::TweakSyncVf27Globals kVf27{0.5f, 0.8f, 1};

// The kick clip on layer 0: graph +0xa8 bit 0 once it has played to its end (non-looping, NearEnd(0)).
bool ended(const KickCheckFrame& f) { return float(msm2::sf(f.clipDuration) - msm2::sf(f.clipTime)) <= 0.0f; }

// 0x11a0420's callees over the host's ground states.
struct GroundEnv final : st::AnimTransitionEnv {
    const KickCheckFrame& f;
    KickHost& h;
    const st::WamPicker& picker;
    GroundEnv(const KickCheckFrame& f, KickHost& h, const st::WamPicker& p) : f(f), h(h), picker(p) {}

    float TimeInPhase() override { return f.clipTime; }
    bool LayerEnded() override { return ended(f); }
    bool ModeB() override { return false; }  // mode 3 at 0xb220430 is outside the host's Peter/Miles modes
    Vec3 MoverVelocity() override { return f.moverVel; }
    bool Combat208(bool*, float*, int32_t*) override {
        if (st::WamPickerActive(picker)) unreachable("the WAM attack query 0xfc7740 (picker move set)");
        return false;
    }
    bool IsMelee() override { return true; }   // 0x124bba0: TweakSyncLocal is a HeroStateMeleeBaseLocal
    uint8_t JumpType() override { return 0; }  // 0x124ad30 without CustomJumpAnim: 0x119f390
    uint32_t JumpFlags() override { return 0xa0; }  // 0x124ad60 -> 0x119f3a0
    bool Alerted() override { return h.aimType() != 0; }
    bool ActionHeld(uint32_t action) override { return h.actionHeld(action); }
    void TmStamp() override { h.tmStamp(); }

    bool Death() override { return false; }
    bool Swim() override { return h.swim(0, false, nullptr); }
    bool Fall(const Vec3& vel, bool force) override { return h.fall(vel, force, nullptr); }
    bool Parry(bool) override { return false; }
    bool Tm1c0() override { return false; }
    bool Tm688() override { return false; }
    bool Roll(float, uint32_t) override { return false; }
    bool Melee() override { unreachable("TM +0x168 after a combat hit"); }
    bool Tm1f8() override { return false; }
    bool Tm170(float) override { return false; }
    bool Tm260() override { return false; }
    bool Tm4b0() override { return false; }
    bool Idle(bool a4) override {
        return h.idle({true, false, a4, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool GroundJump(uint8_t type, uint32_t flags, float window) override { return h.groundJump(type, flags, window); }
    bool WebYank() override { return false; }
    bool WebZip() override { return h.groundWebZip(); }
    bool AimPreFire(uint32_t) override { return false; }
    bool Perch() override { return h.groundPerch(); }
    bool AimIdle(uint32_t anim) override { return h.aimIdle(anim); }
    bool Strafe() override { return false; }
    bool Run(int32_t mode, bool a4) override { return h.run(mode, a4); }
    bool StrafeStand(bool) override { return false; }
};

// 0x119fb80's callees over the host's air states.
struct AirEnv final : st::AirTransitionEnv {
    const KickCheckFrame& f;
    KickHost& h;
    const st::WamPicker& picker;
    bool tagRead = false;
    AirEnv(const KickCheckFrame& f, KickHost& h, const st::WamPicker& p) : f(f), h(h), picker(p) {}

    float TimeInPhase() override { return f.clipTime; }
    bool LayerEnded() override { return ended(f); }
    bool ModeB() override { return false; }
    bool CombatActive() override {
        if (st::WamPickerActive(picker)) unreachable("the WAM attack query 0xfc7740 (picker move set)");
        return false;
    }
    bool CombatQuery(float*) override { unreachable("0xfc7740"); }
    void AttackStart() override { unreachable("0x10b6c30 after a combat hit"); }
    int32_t CombatKind() override { unreachable("0xfbe2c0 after a combat hit"); }
    Vec3 MoverVelocity() override { return f.moverVel; }
    float MoverF6dc() override { return f.moverF6dc; }
    uint32_t AnimTag(uint32_t key) override {
        if (key != kCombatLocation) unreachable("anim tag");
        tagRead = true;
        return 0;
    }
    bool ActorForward(Vec3* row2, float* scale) override {
        *row2 = {f.hero.r[2].x, f.hero.r[2].y, f.hero.r[2].z};
        *scale = 1.0f;
        return true;
    }
    const uint32_t* AnimOverrideKey() override { unreachable("the request's +0x25 bit 0 (0x119fb80 gets no request)"); }
    void TmStamp() override { h.tmStamp(); }

    bool Swim() override { return h.swim(0x7855324c, false, nullptr); }
    bool Tm1c0() override { return false; }
    bool Parry(bool) override { return false; }
    bool Roll(float, uint32_t) override { unreachable("TM +0xc8 after a combat hit"); }
    bool Melee() override { unreachable("TM +0x168 after a combat hit"); }
    bool Tm1f8() override { return false; }
    bool Tm688() override { return false; }
    bool Tm98() override { return false; }
    bool Tm170(float) override { return h.airMelee(); }
    bool WebLineFire() override { return false; }
    bool Tm4b0() override { return false; }
    bool Tm140() override { return false; }
    bool WebYank() override { return false; }
    bool WebZip(uint32_t f04) override { return h.airWebZip(f04); }
    bool Jump(float window, const st::SwingJumpData& d) override { return h.airJump(window, d); }
    bool Perch() override { return h.airPerch(); }
    bool Swing(const st::SwingRequest& r) override { return h.airSwing(r); }
    // force is kCombatLocation != kCombatLocationGround (or the request's); TransitionFall reads it only within 0.07 s
    // of the ground (mover +0x6dc >= -0.07).
    bool Fall(const Vec3& vel, bool force, const st::FallRequest* req) override {
        if (tagRead && !(-0.07f > f.moverF6dc))
            unreachable("kCombatLocation 0x3b8958d4 (not recorded during kicks) decides this fall");
        return h.fall(vel, force, req);
    }
    bool Idle() override {
        return h.idle({true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
};

// 0x1249e80's callees.
struct CheckEnv final : st::MeleeCheckEnv, st::TweakSyncVf27Env {
    const KickCheckFrame& f;
    msm2::swingkick::TweakSync& s;
    st::MeleeDriver& d;
    st::WamPicker& picker;
    uint32_t moveFlags;
    KickHost& h;
    CheckEnv(const KickCheckFrame& f, msm2::swingkick::TweakSync& s, st::MeleeDriver& d, st::WamPicker& p,
             uint32_t moveFlags, KickHost& h)
        : f(f), s(s), d(d), picker(p), moveFlags(moveFlags), h(h) {}

    bool Impact(st::MeleeImpact*) override { return false; }
    float GraphTime() override { return f.clipTime; }
    bool GraphA0() override { return true; }
    bool GraphA8() override { return ended(f); }
    bool ActorF60() override { return false; }
    bool Target() override { return false; }
    float MoverF6dc() override { return f.moverF6dc; }
    bool JumpPressed(float window) override { return h.jumpPressed(window); }
    void Notify178A() override {}
    void Notify178B() override {}
    bool TargetFlag8() override { unreachable("0xfdd430 (one target)"); }
    bool Tm138(uint32_t) override { unreachable("TM +0x138 (one target)"); }
    bool Tm148(const st::TransitionWindow&, float, bool, uint8_t*) override { unreachable("TM +0x148 (one target)"); }
    const float* LockOn() override { return st::WamPickerLockOn(picker); }
    bool Move() override { return true; }
    bool MoveOutro(uint32_t*) override { return false; }
    bool RequestOutro(const st::MeleeOutroData&) override { unreachable("HeroStateMeleeOutro"); }
    bool Web() override { return d.web != 0; }
    bool HasButtons() override { return true; }
    float WebTime() override { unreachable("0x1580b10 (web handle)"); }
    void TimeScaleClear() override { unreachable("0x2db0240 (web handle)"); }
    bool GroundJump() override { unreachable("TM +0x2a8(0, 0x4005) (web handle)"); }
    void WebRelease() override { unreachable("0x1580b50 (web handle)"); }
    Vec3 MoverVelocity() override { unreachable("UseLandingState"); }
    float StickMag() override { unreachable("UseLandingState"); }
    uint8_t TmStance() override { unreachable("UseLandingState"); }
    bool RequestLand(const st::MeleeLandData&) override { unreachable("HeroStateMeleeLand (UseLandingState)"); }
    bool RequestLandIdle(const st::MeleeLandIdleData&) override {
        unreachable("HeroStateMeleeLandIdle (UseLandingState)");
    }
    bool Vf27(uint32_t) override { return st::TweakSyncVf27(d, int8_t(s.phase), kVf27, *this); }
    bool Vf25() override { return true; }  // HeroStateMeleeBaseLocal vf25 0x124ad70
    bool Vf26() override { return true; }  // vf26 0x124ad80
    bool AnimTransition(const st::TransitionWindow& w, uint32_t mask) override {
        GroundEnv env(f, h, picker);
        return st::AnimTransition(w, mask, nullptr, kDefaultWindow, f.tm7c4, env);
    }
    bool Notify178C() override { return false; }
    float GraphRate() override { return f.clipRate; }
    void LockOnTick(const st::TransitionWindow& w) override { st::WamPickerWindow(picker, w, true); }
    bool Window(const st::TransitionWindow& w, uint32_t mask) override {
        AirEnv env(f, h, picker);
        return st::AirTransition(w, mask, nullptr, kDefaultWindow, env);
    }

    // ---- TweakSyncVf27Env
    uint32_t MoveFlags() override { return moveFlags; }
    // The kick's root component (TweakSync +0x458) drives the hero (HostSwingKick's root motion); 0x36a1040 is read
    // only to skip the dodge against a target.
    bool RootResolve() override { return true; }
    bool RootSynced() override { return true; }
    bool TmD0() override { return h.dodgeToWall(); }
    bool Tm668(float a, uint8_t p3, float p4, uint8_t p5) override { return h.wallGrasp(a, p3 != 0, p4, p5); }
};

}  // namespace

void HostKickCheck::enter(const Mat4& hero) {
    d_ = {};
    d_.f170 = hero.r[3].y;  // vf10: the actor transform +0x34
    picker_ = {};           // 0xfc6590: move 0, lock-on entry 0
}

bool HostKickCheck::check(const KickCheckFrame& f, msm2::swingkick::TweakSync& s, uint32_t moveFlags, KickHost& h) {
    CheckEnv env(f, s, d_, picker_, moveFlags, h);
    return st::MeleeCheckTransitions(d_, reinterpret_cast<st::MeleeProc&>(s), kGlobals, env);
}

}  // namespace msm2host
