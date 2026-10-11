// The swing kick's CheckTransitions on the host (kickcheck.h).
#include "kickcheck.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/melee_transition.h"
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

// The windows' combat query (0xfc9d20 on [cache+0x208], 0xfc5590 + 0xfc7740 into the buffer, 0xfbe2c0's kind) and the
// melee manager's 0x10b6c30 after a hit: its slow-motion channel 4 off (no slow motion on the host) and +0x140 bit 5.
struct Combat {
    KickHost& h;
    msm2::state::WamAttack q{};
    explicit Combat(KickHost& host) : h(host) {}
    bool active() { return st::WamPickerActive(h.wam().picker()); }
    bool query(float* start) {
        const bool hit = h.wam().query(q);
        *start = q.start;
        return hit;
    }
    int32_t kind() {
        const msm2::wam::WamMove* m = h.wam().move(q.move);
        if (!m) throw std::logic_error("melee window: the combat query's move does not resolve");
        return m->kind;
    }
    void attackStart() { h.wam().meleeManager().flags &= 0xdf; }
};

// 0x11a0420's callees over the host's ground states.
struct GroundEnv final : st::AnimTransitionEnv {
    const KickCheckFrame& f;
    KickHost& h;
    Combat c;
    bool melee;
    GroundEnv(const KickCheckFrame& f, KickHost& h, bool melee) : f(f), h(h), c(h), melee(melee) {}

    float TimeInPhase() override { return f.clipTime; }
    bool LayerEnded() override { return ended(f); }
    bool ModeB() override { return false; }  // mode 3 at 0xb220430 is outside the host's Peter/Miles modes
    Vec3 MoverVelocity() override { return f.moverVel; }
    bool Combat208(bool* hit, float* start, int32_t* kind) override {
        if (!c.active()) return false;
        *hit = c.query(start);
        if (*hit) *kind = c.kind();
        return true;
    }
    bool IsMelee() override { return melee; }  // 0x124bba0: TweakSyncLocal / MeleeAirLocal
    uint8_t JumpType() override { return 0; }  // vf16 0x119f390 without CustomJumpAnim
    uint32_t JumpFlags() override { return 0xa0; }  // vf17 0x119f3a0
    bool Alerted() override { return h.aimType() != 0; }
    bool ActionHeld(uint32_t action) override { return h.actionHeld(action); }
    void TmStamp() override { h.tmStamp(); }

    bool Death() override { return false; }
    bool Swim() override { return h.swim(0, false, nullptr); }
    bool Fall(const Vec3& vel, bool force) override { return h.fall(vel, force, nullptr); }
    bool Parry(bool) override { return false; }
    bool Tm1c0() override { return false; }
    bool Tm688() override { return h.weaponFire(); }
    bool Roll(float window, uint32_t flags) override { return h.groundRoll(window, flags); }
    bool Melee() override { return h.melee(c.q); }
    bool Tm1f8() override { return false; }
    bool Tm170(float) override { return h.airMelee(); }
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
    Combat c;
    bool tagRead = false;
    AirEnv(const KickCheckFrame& f, KickHost& h) : f(f), h(h), c(h) {}

    float TimeInPhase() override { return f.clipTime; }
    bool LayerEnded() override { return ended(f); }
    bool ModeB() override { return false; }
    bool CombatActive() override { return c.active(); }
    bool CombatQuery(float* start) override { return c.query(start); }
    void AttackStart() override { c.attackStart(); }
    int32_t CombatKind() override { return c.kind(); }
    Vec3 MoverVelocity() override { return f.moverVel; }
    float MoverF6dc() override { return f.moverF6dc; }
    uint32_t AnimTag(uint32_t key) override {
        if (key != kCombatLocation) unreachable("anim tag");
        if (f.graph) return f.graph->Tag(key);
        tagRead = true;
        return 0;
    }
    bool ActorForward(Vec3* row2, float* scale) override {
        *row2 = {f.hero.r[2].x, f.hero.r[2].y, f.hero.r[2].z};
        *scale = 1.0f;
        return true;
    }
    const uint32_t* AnimOverrideKey() override { unreachable("the request's +0x25 bit 0"); }
    void TmStamp() override { h.tmStamp(); }

    bool Swim() override { return h.swim(0x7855324c, false, nullptr); }
    bool Tm1c0() override { return false; }
    bool Parry(bool) override { return false; }
    bool Roll(float window, uint32_t flags) override { return h.airRoll(window, flags); }
    bool Melee() override { return h.melee(c.q); }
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

}  // namespace

bool MeleeGroundWindow(const KickCheckFrame& f, KickHost& h, const st::TransitionWindow& w, uint32_t mask,
                       const st::AnimTransitionRequest* q) {
    GroundEnv env(f, h, true);
    return st::AnimTransition(w, mask, q, kDefaultWindow, f.tm7c4, env);
}

bool DriverGroundWindow(const KickCheckFrame& f, KickHost& h, const st::TransitionWindow& w, uint32_t mask,
                        const st::AnimTransitionRequest* q) {
    GroundEnv env(f, h, false);
    return st::AnimTransition(w, mask, q, kDefaultWindow, f.tm7c4, env);
}

bool MeleeAirWindow(const KickCheckFrame& f, KickHost& h, const st::TransitionWindow& w, uint32_t mask,
                    const st::AnimTransitionRequest* q) {
    AirEnv env(f, h);
    return st::AirTransition(w, mask, q, kDefaultWindow, env);
}

namespace {

// 0x1249e80's callees.
struct CheckEnv final : st::MeleeCheckEnv, st::TweakSyncVf27Env, st::MeleeTargetEnv {
    const KickCheckFrame& f;
    msm2::swingkick::TweakSync& s;
    st::MeleeDriver& d;
    uint32_t moveFlags;
    KickHost& h;
    CheckEnv(const KickCheckFrame& f, msm2::swingkick::TweakSync& s, st::MeleeDriver& d, uint32_t moveFlags, KickHost& h)
        : f(f), s(s), d(d), moveFlags(moveFlags), h(h) {}

    bool Impact(st::MeleeImpact*) override { return false; }
    float GraphTime() override { return f.clipTime; }
    bool GraphA0() override { return true; }
    bool GraphA8() override { return ended(f); }
    bool ActorF60() override { return false; }
    bool Target() override { return h.wam().actorOf(d.target) != 0; }  // 0x28a8970(&+0x14c)
    float MoverF6dc() override { return f.moverF6dc; }
    bool JumpPressed(float window) override { return h.jumpPressed(window); }
    void Notify178A() override {}
    void Notify178B() override {}
    // A kick at a ped (one target): 0xfdd430(target, 8) its WAMTarget (+0x108 | +0x10c) & 8 (launched), TM +0x148
    // 0x11083e0 the melee target window (as HeroStateMeleeSyncedLocal's, melee.cpp).
    bool TargetFlag8() override {
        const uint8_t* wt = h.wam().wamTargetOf(h.wam().actorOf(d.target));
        if (!wt) return false;
        uint32_t a, b;
        std::memcpy(&a, wt + 0x108, 4);
        std::memcpy(&b, wt + 0x10c, 4);
        return ((a | b) & 8) != 0;
    }
    bool Tm138(uint32_t) override { unreachable("TM +0x138 TransitionJumpToAirTarget (a launched target)"); }
    bool Tm148(const st::TransitionWindow& w, float time, bool impact, uint8_t* out) override {
        return st::TmMeleeTarget(Target(), w, time, impact, out, *this);
    }
    bool LockOn(float* f08) override {
        const st::WamPicker& p = h.wam().picker();
        if (!p.lock.move) return false;
        *f08 = p.lock.to;
        return true;
    }
    // TM +0x140 0x1108130 (HeroStateJumpToAirTarget after a hit) is not hosted: it declines.
    bool Attack() override { return false; }
    const float* LockOn() override { return st::WamPickerLockOn(h.wam().picker()); }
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
        return MeleeGroundWindow(f, h, w, mask, nullptr);
    }
    bool Notify178C() override { return false; }
    float GraphRate() override { return f.clipRate; }
    void LockOnTick(const st::TransitionWindow& w) override { st::WamPickerWindow(h.wam().picker(), w, true); }
    bool Window(const st::TransitionWindow& w, uint32_t mask) override { return MeleeAirWindow(f, h, w, mask, nullptr); }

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

void HostKickCheck::enter(const Mat4& hero, uint32_t move, const uint32_t* targets, int32_t count) {
    d_ = {};
    d_.f170 = hero.r[3].y;  // vf10: the actor transform +0x34
    d_.move = move;
    d_.count = count < 2 ? count : 2;
    for (int32_t i = 0; i < d_.count; ++i) d_.targets[i] = targets[i];
    d_.target = d_.count > 0 ? d_.targets[0] : 0;
}

bool HostKickCheck::check(const KickCheckFrame& f, msm2::swingkick::TweakSync& s, uint32_t moveFlags, KickHost& h) {
    CheckEnv env(f, s, d_, moveFlags, h);
    return st::MeleeCheckTransitions(d_, reinterpret_cast<st::MeleeProc&>(s), kGlobals, env);
}

}  // namespace msm2host
