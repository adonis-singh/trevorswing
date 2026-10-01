#include "air.h"

#include <cfloat>

namespace msm2host {

using namespace msm2::state;

namespace {

// 0x99c1824, 0x99e7a94, 0x99e8150; the global swing request block is never live in the host (expiry -inf).
const AirGlobals kGlobals{0.12f, 2.2f, 0.2f, {{}, {}, -DBL_MAX}};
// HeroTraversalConfig StandardFallGravity (data/msm2/configs/core/traversal.txt).
constexpr float kFallGravity = 27.0f;

class Env final : public AirExitEnv, public SwingStartEnv {
public:
    Env(const JumpLocal& d, const AirFrame& f, AirHooks& h, const JumpProcessor& proc, const AirMover& mover)
        : d_(d), f_(f), h_(h), proc_(proc), mover_(mover) {}

    AirDriver::Result result = AirDriver::Result::None;
    TransitionManager* tm = nullptr;
    const FrameClock* clk = nullptr;

    // ---- AirExitEnv
    void StickDirection(Vec3* dir, float* mag, float) override {
        *dir = f_.stickDir;
        *mag = f_.stickMag;
    }
    Vec3 Forward() override { return f_.forward; }
    void StickTrack(const Vec3&, float) override {}
    const JumpProcessor& Processor() override { return proc_; }
    const AirEntity* Entity() override { return nullptr; }
    const HeroObj50* Hero50() override { return nullptr; }
    float Hero50Time() override { return 0; }
    float TimeInState() override { return static_cast<float>(f_.now - d_.enterTime); }
    bool SwingHeld() override { return f_.trigger > 0.12f; }
    bool AssistMode() override { return false; }
    Vec3 Position() override { return f_.pos; }
    float StateMinTime(uint32_t) override { return 0.2f; }  // 0xf3c5c0: 0.2 except type 0x3d
    uint32_t Anim344(uint64_t) override { return 0; }
    const AirMover& Mover() override { return mover_; }
    uint8_t TrackerF76f() override { return 0; }
    bool FallGate() override { return false; }
    void LandedEvent() override {}
    void FallDistanceStat(float) override {}
    bool Vf25() override { return false; }
    bool Vf26() override { return h_.grounded(); }
    bool Vf27() override { return false; }
    bool Landing() override {
        result = AirDriver::Result::Land;
        return true;
    }
    bool Vf29() override { return false; }
    void Vf31(SwingRequest&) override {}
    bool Vf32(bool) override { return false; }
    bool Vf33() override { return false; }
    bool Vf34() override { return false; }
    bool Vf35() override { return false; }
    bool Vf36() override { return false; }
    uint32_t Vf38() override { return 4; }
    bool Vf64() override { return true; }
    bool Vf66() override { return true; }
    bool Vf67() override { return true; }
    bool Vf68() override { return true; }
    bool Pickup() override { return false; }
    bool Idle() override { return false; }
    bool Tm308(const Vec3&, bool) override { return false; }
    bool WallVault(bool) override { return false; }
    bool Tm2b0(uint32_t, uint32_t) override { return false; }
    bool Jump(const SwingJumpData&) override { return false; }
    bool Tm6d0() override { return false; }
    bool Tm1c0() override { return false; }
    bool TmF8() override { return false; }
    bool Tm1f8() override { return false; }
    bool Tm170() override { return false; }
    bool WebYank() override { return false; }
    bool Tm130() override { return false; }
    bool Tm688() override { return false; }
    bool Tm140() override { return false; }
    bool Tm490() override { return false; }
    bool Tm128() override { return false; }
    bool WebLineFire() override { return false; }
    bool WingsuitGlide(uint32_t, const float*, uint32_t) override { return false; }
    bool SwingCorner() override { return false; }
    bool ChaseZip(const Vec3&, float) override { return false; }
    bool WallRun(uint32_t) override { return false; }
    bool Tm658(const Vec3&) override { return false; }
    bool LedgeCrest() override { return false; }
    bool Slipstream() override { return false; }
    bool Swing(const SwingRequest& p) override { return TransitionSwing(*tm, *clk, &p, *this); }
    bool GroundJump(bool, const Vec3*) override { return false; }
    bool Tm98() override { return false; }
    bool PointLaunch() override { return false; }
    bool Tm448() override { return false; }

    // ---- SwingStartEnv
    bool HunterPoint(uint32_t* handle) override {
        *handle = 1;
        return h_.hunterPoint();
    }
    bool SwingTrigger(float* value) override {
        *value = f_.trigger;
        return true;
    }
    bool AssistSetting() override { return false; }
    bool SwingPress(float* value) override {
        *value = f_.trigger;
        return true;
    }
    bool DiveAssist() override { return false; }
    float Setting5b() override { return 0; }
    float MoverF440() override { return h_.groundHeight(); }
    uint32_t HunterF68() override { return 0; }
    bool HunterFbc9() override { return false; }
    void SwingFailEvent() override {}
    bool DivePerk() override { return false; }
    uint8_t TrackerFcd0() override { return 0; }
    uint8_t TrackerFcb0() override { return 0; }
    uint8_t TrackerFcc0() override { return 0; }
    bool TrackerF310d0() override { return false; }
    bool RequestSwing(uint32_t, const SwingStartData& d) override {
        h_.startSwing(d);
        result = AirDriver::Result::Swing;
        return true;
    }
    void CommitHistory() override {}

private:
    const JumpLocal& d_;
    const AirFrame& f_;
    AirHooks& h_;
    const JumpProcessor& proc_;
    const AirMover& mover_;
};

}  // namespace

void AirDriver::reset() { tm_ = {}; }

void AirDriver::stateChanged(double now) { tm_.stateTime = now; }

void AirDriver::begin(uint32_t type, bool fall, const AirFrame& f, double since) {
    d_ = {};
    d_.dtScale = 1;
    d_.enterTime = since;
    d_.gravity = kFallGravity;
    d_.vy = f.vel.y;
    d_.f270 = -1;
    d_.f274 = -1;  // < 0: no early TransitionIdle branch
    d_.f288 = -1;  // no wingsuit timer
    d_.f2a4 = FLT_MAX;
    d_.f2a8 = FLT_MAX;
    d_.startY = f.pos.y;
    d_.type = type;
    // The trigger press is the host's mode-switch command, so it does not count as held from before the state.
    d_.swingHeld = 0;
    proc_ = {};
    proc_.start = f.pos;
    fall_ = fall;
    tm_.stateTime = since;
}

AirDriver::Result AirDriver::check(const AirFrame& f, AirHooks& hooks) {
    d_.vy = f.vel.y;
    tm_.heroVel = f.vel;
    tm_.camDir = f.camForward;
    tm_.f7d4 = f.stickMag;
    mover_.pos = f.pos;
    mover_.prevPos = f.prevPos;
    mover_.dt = f.dt;
    FrameClock clk{};
    clk.now = f.now;
    clk.frameDt = f.dt;
    clk.inputDt = f.dt;
    clk.frameValue = static_cast<float>(f.now);
    Env env(d_, f, hooks, proc_, mover_);
    env.tm = &tm_;
    env.clk = &clk;
    bool taken = fall_ ? FallCheckTransitions(d_, tm_, clk, kGlobals, env) : AirCheckTransitions(d_, tm_, clk, kGlobals, env);
    return taken ? env.result : Result::None;
}

}  // namespace msm2host
