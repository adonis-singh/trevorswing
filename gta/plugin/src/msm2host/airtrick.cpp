#include "actor_events.h"
#include "airtrick.h"

#include <cstdio>
#include <stdexcept>
#include <string>
#include <cstdlib>
#include <cstring>
#include <fstream>

using namespace msm2;
using namespace msm2::abilities;

namespace msm2host {

namespace {

template <class T>
T tmGet(const state::TransitionManager& tm, uint32_t off) {
    T v;
    std::memcpy(&v, reinterpret_cast<const uint8_t*>(&tm) + off, sizeof v);
    return v;
}

AirTrickProcessor& proc(uint8_t* p) { return *reinterpret_cast<AirTrickProcessor*>(p); }

// 0x3676910's time source by the StateValue flags: bit 2 the global 0xc10e6f8, else g_now. Bits 1 and 3 (fn
// 0x34588b0, actor clock) are not set on this StateValue in any recording.
float stateClock(const AirTrickProcessor& p, const TrickFrame& f) {
    const uint8_t fl = p.phase.flags;
    if (fl & 0xa) throw std::logic_error("airtrick: StateValue time source " + std::to_string(fl) + " not hosted");
    return static_cast<float>(fl & 4 ? f.now6f8 : f.now);
}

struct SlotEnv final : TrickSlotEnv, AirTrickEnv {
    const state::TransitionManager& tm;
    float heroGravity;
    uint32_t typeId;
    AirTrickData& req;
    SlotEnv(const state::TransitionManager& tm, float heroGravity, uint32_t typeId, AirTrickData& req)
        : tm(tm), heroGravity(heroGravity), typeId(typeId), req(req) {}
    bool AirTrick(const state::SwingJumpData& desc, float f9c, bool force, uint8_t fa0) override {
        return TransitionAirTrick(tm, desc, f9c, force, fa0, typeId, *this);
    }
    float HeroGravity() override { return heroGravity; }
    // [tm+0x50] RequestState: AirDriver enters the state from request().
    bool Request(const AirTrickData& d) override {
        req = d;
        return true;
    }
};

// 0x1136cb0 / 0x1136c70 / 0x1136c40 read the TM fields TmUpdateInput writes.
struct DirEnv final : TrickDirEnv {
    const state::TransitionManager& tm;
    const TrickFrame& f;
    DirEnv(const state::TransitionManager& tm, const TrickFrame& f) : tm(tm), f(f) {}
    // 0x1138620: trick hold time +0xaf8 above 0.0001 (true when unordered), or trick mode +0xb00.
    bool TrickOn() override { return !(0.0001f >= tmGet<float>(tm, 0xaf8)) || tmGet<uint8_t>(tm, 0xb00) != 0; }
    float StickMag() override { return tm.f7d4; }
    Vec3 Stick() override { return tmGet<Vec3>(tm, 0x760); }
    Vec3 CameraForward() override { return tmGet<Vec3>(tm, 0x740); }
    uint32_t JumpState() override { return f.jumpState; }
};

struct ClipEnv final : TrickClipEnv {
    const AirTrickProcessor& p;
    const TrickFrame& f;
    TrickAnim& anim;
    ClipEnv(const AirTrickProcessor& p, const TrickFrame& f, TrickAnim& anim) : p(p), f(f), anim(anim) {}
    bool HasGraph() override { return anim.hasGraph(); }
    // STAND-IN: the reward component (0x29bd7b0 on +0x498) is not hosted; any non-zero value, Reward ignores it.
    uint64_t Component() override { return 1; }
    uint32_t RequestClip(uint32_t clip) override { return anim.request(clip); }
    uint64_t Entity(uint32_t handle) override { return anim.entity(handle); }
    float Range(uint64_t entity, uint32_t key) override { return anim.range(entity, key); }
    bool ClipDone() override { return anim.clipDone(); }
    bool ClipValid(uint32_t clip) override { return anim.clipValid(clip); }
    uint32_t OverrideClip(int32_t trick) override { return anim.overrideClip(trick); }
    void SetClipVar(uint32_t value) override { anim.setClipVar(value); }
    void Reward(uint64_t, int32_t, int32_t) override {}  // trick rewards 0x1163d30 not hosted
    void Event(uint32_t hash) override { sendActorEvent(hash); }
    float StateClockNow() override { return stateClock(p, f); }
};

}  // namespace

std::unique_ptr<TrickTuning> loadTrickTuning(const std::string& path, const HeroTrickConfig* hero) {
    std::ifstream in(path, std::ios::binary);
    char magic[8];
    auto t = std::make_unique<TrickTuning>();
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&t->cfg), sizeof t->cfg);
    in.read(reinterpret_cast<char*>(&t->typeId), sizeof t->typeId);
    if (!in || std::memcmp(magic, "TSTRICK1", 8) != 0 || in.peek() != EOF) {
        std::fprintf(stderr, "airtrick: bad tuning file %s\n", path.c_str());
        std::abort();
    }
    if (hero) t->cfg = *hero;
    return t;
}

bool HostAirTrick::slot(const state::TransitionManager& tm, uint32_t jumpType, float gravity, float procVf28,
                        float timeInState, float moverHeight, uint8_t fa0, float heroGravity) {
    SlotEnv env(tm, heroGravity, t_.typeId, req_);
    return JumpTrickSlot(jumpType, gravity, procVf28, timeInState, moverHeight, fa0, env);
}

void HostAirTrick::enterProcessor(uint8_t* image, const AirTrickData& t, const state::TransitionManager& tm,
                                  const TrickFrame& f, TrickAnim& anim) {
    AirTrickProcessor& p = proc(image);
    p.phase = {0, 0xff, 1, 0, static_cast<float>(f.now), 0};
    p.dir = p.lastTrick = p.trick = p.want = p.chainIdx = 10;
    p.chain = 0;
    p.next = p.fallAnim = 0;
    std::memset(p.pad4d4, 0, sizeof p.pad4d4);
    p.dirTime = 0.0f;
    p.chainable = 0;
    p.f4e2 = t.fa0;
    p.cfg = reinterpret_cast<uint64_t>(&t_.cfg);
    DirEnv dir(tm, f);
    TrickDirection(p, 0.0f, dir);
    ClipEnv clips(p, f, anim);
    TrickClips(p, t_.cfg, clips);
}

void HostAirTrick::frame(uint8_t* image, const state::TransitionManager& tm, const TrickFrame& f, TrickAnim& anim) {
    AirTrickProcessor& p = proc(image);
    float dtScale;
    std::memcpy(&dtScale, image + 0x18, 4);
    DirEnv dir(tm, f);
    TrickDirection(p, static_cast<float>(f.frameDt) * dtScale, dir);
    ClipEnv clips(p, f, anim);
    TrickClips(p, t_.cfg, clips);
    float rate;
    if (anim.hasGraph() && TrickPoseRate(p, &rate)) anim.setRate(rate);
}

void HostAirTrick::event(uint8_t* image, TrickEventKind k, const TrickEvent& e, const TrickFrame& f) {
    AirTrickProcessor& p = proc(image);
    switch (k) {
        case TrickEventKind::TransitionOn: TrickTransitionOn(p, e, TrickPhaseAge(p, stateClock(p, f))); break;
        case TrickEventKind::TransitionOff: TrickTransitionOff(p, e, TrickPhaseAge(p, stateClock(p, f))); break;
        case TrickEventKind::SetToFall: TrickSetToFall(p, e); break;
        case TrickEventKind::Revolution: break;
    }
}

}  // namespace msm2host
