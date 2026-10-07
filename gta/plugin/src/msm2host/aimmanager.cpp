#include "actor_events.h"
#include "coll_answer.h"
#include "aimmanager.h"

#include <stdexcept>
#include <string>

#include "msm2/math.h"
#include "tminput.h"
#include "traversal.h"

namespace msm2host {
namespace {

namespace aim = msm2::aim;

[[noreturn]] void unhosted(const char* what) { throw std::logic_error(std::string("HostAimManager: ") + what); }

// hero_aimmode.config (Peter; Miles' sets MaxDuration 4, which only lands in +0xc9a0, read by nothing hosted):
// MinAimModeDuration 0; TimeScaleData TimeScale 0.2, StartDelay 0.25, MaxDuration 8, TimeOut 0. AimingRequiresRepress
// is not set there and the constructor 0x1eefc70 does not write it: 0 (the next test set's aimm_upd cfg dump is the
// check).
aim::AimModeConfig makeConfig() {
    aim::AimModeConfig c{};
    c.minDuration = 0.0f;
    c.repress = 0;
    c.slowScale = msm2::FloatFromBits(0x3e4ccccd);
    c.slowDelay = 0.25f;
    c.slowMax = 8.0f;
    c.slowTimeOut = 0.0f;
    return c;
}
const aim::AimModeConfig kConfig = makeConfig();

// .data 0x99e7514, the aim control: 3 in the image; its only writers 0x117dc80 / 0x117dd20 (a debug component's
// resets) set 0. Byte 0xbb50cf8 from the input snapshot (0).
constexpr int32_t kControl = 3;

struct Env final : aim::AimManagerEnv {
    const AimManagerFrame& f;
    AimManagerHost& h;
    const aim::AimManager& m;
    Env(const AimManagerFrame& fr, AimManagerHost& ho, const aim::AimManager& mm) : f(fr), h(ho), m(mm) {}

    bool HasLock() override { return true; }
    bool LockHas(uint32_t bit) override { return msm2::abilitylock::Locked(*f.lock, bit, f.now); }
    void LockAdd(uint32_t bit, uint32_t set) override { msm2::abilitylock::Add(*f.lock, bit, int32_t(set), 0.0f, f.now); }
    void LockRelease(uint32_t bit, uint32_t set) override { msm2::abilitylock::Release(*f.lock, bit, int32_t(set)); }
    uint32_t GameSetting(uint32_t id) override {
        if (id == 0x54) return m.setting54;  // not in the input snapshot; see aimmanager.h
        return f.input->setting(id);
    }
    bool HasSelector() override { return true; }
    int32_t SelectorMode() override { return 1; }  // 0 or 1 on every recorded call; the update tests 4 and 6
    uint32_t ActorHandle() override { return 0; }  // only handed back to the actor queries and events below
    bool ActorHeld(uint32_t) override { return false; }  // actor +0x10 & 0x600000: the hero is never hidden here
    bool ActorFree(uint32_t) override { return true; }   // 0x3471e50 / Health: no death on the host
    bool HasMacro() override { return true; }
    bool MacroHas(uint32_t bits) override { return (f.macro & bits) != 0; }
    bool HasCombat() override { return true; }   // HeroWeaponManager exists on the hero
    bool CombatAction() override { return false; }  // no weapon or combat action on the host
    uint32_t ActionFlags() override { unhosted("combat action flags"); }
    void ActionPoll() override { unhosted("combat action poll"); }
    uint8_t ActionF624() override { unhosted("combat action +0x624"); }
    bool HasCamera() override { return true; }
    bool CameraActive() override { return f.cameraActive; }
    bool CameraIdle() override { return false; }  // HeroCameraManager +0x1ac: no second hero camera on the host
    const aim::AimModeConfig* Config() override { return &kConfig; }
    bool HasInputMap() override { return true; }
    int32_t InputAbove(uint32_t action, const float* threshold) override {
        return f.input->analogAbove(action, threshold ? *threshold : 0.0f) ? 1 : 0;
    }
    int32_t InputPressed(uint32_t) override { unhosted("0x29df5b0 (AimingRequiresRepress)"); }
    int32_t InputHeld(uint32_t) override { unhosted("0x29de910 (game setting 0x53)"); }
    bool Setting53() override { return false; }  // 0xbbc910: 0 on every recorded call
    float TriggerB8() override { unhosted("[cache+0xb8] +0x7f0 (game setting 0x53)"); }
    void TargetTick() override {}  // 0xfc6450: nothing without the lock-on's [cache+0x208] +0x320
    bool HasInputObject() override { return false; }  // no RemoteHackManager on the host hero
    void InputObjectUpdate() override { unhosted("0xfebb40"); }
    int32_t QuietF48() override { return -1; }  // no InvestigationScannerControl on the host hero
    bool ButtonPressed(uint32_t action) override { return f.input->pressed(action, 0.0f); }
    void ButtonConsume(uint32_t action) override {
        // HeroButtonCache_Consume 0x1056b90(cache, action, 0.0, action, 0)
        f.input->consume(action, 0.0f, action, false);
    }
    const float* AnalogThresholds() override { unhosted("[cache+0x328] analog thresholds (aim control 1)"); }
    void Event(uint32_t hash, uint32_t) override { sendActorEvent(hash); }
    void SyncDirty() override {}                // network replication
    bool LookMoverGyro(uint8_t v) override {
        h.lookMoverGyro(v);
        return true;
    }
    void CameraCut(float time) override { h.cameraCut(time); }
    bool PerchTargetF9c() override { return f.perchLock != 0; }
    void TimeScale(float) override { unhosted("the aim slow motion 0x2db0190 (its countdown is not hosted)"); }
    bool HasEffects() override { unhosted("+0xc9d1 effects (no hosted writer)"); }
    void EffectsClear(uint32_t) override { unhosted("+0xc9d1 effects"); }
    int32_t EffectsCurrent() override { unhosted("+0xc9d1 effects"); }
    void EffectsStop() override { unhosted("+0xc9d1 effects"); }
    void ReleaseHandle() override {}  // +0xba74 is 0 from the constructor: 0x29bd730 only clears it
    void EndId(uint32_t) override { unhosted("+0xc9d8 id (no hosted writer)"); }
};

}  // namespace

// Record 0's queries on the GTA world (aimmanager.h). A handle is u16 slot (0 ray, 1 sweep) | u16 serial << 16, a
// live query for 0x2beead0 (slot not 0xffff, serial not 0).
struct ViewQueries final : aim::ViewQueries {
    World& world;
    uint32_t& serial;
    aim::ViewHit hits[2]{};
    bool hit[2]{};
    uint32_t handles[2]{};
    ViewQueries(World& w, uint32_t& s) : world(w), serial(s) {}
    // A GTA hit has no MSM2 entity record (0x2bf1720).
    uint32_t issue(int i, bool found, const coll::Hit& h) {
        hit[i] = found;
        if (found) hits[i] = {h.pos, h.normal, uint16_t(h.flags), h.part, false, 0, 0};
        serial = serial % 0xffff + 1;
        return handles[i] = serial << 16 | uint32_t(i);
    }
    uint32_t Ray(const msm2::Vec3& a, const msm2::Vec3& b) override {
        coll::Hit h{};
        return issue(0, coll::ray(world, a, b, coll::presetMask(13), h), h);
    }
    uint32_t Sweep(const msm2::Vec3& a, const msm2::Vec3& b, float radius) override {
        coll::Hit h{};
        return issue(1, coll::sweep(world, a, b, radius, coll::presetMask(13), h), h);
    }
};

HostAimManager::HostAimManager() : m_(std::make_unique<aim::AimManager>()) { activate(); }
HostAimManager::~HostAimManager() = default;

void HostAimManager::activate() {
    *m_ = {};  // the constructor 0x1046a60's zeros (+0xba70..+0xba7f among them)
    aim::AimManagerActivate(*m_);
    ray_ = sweep_ = {};
}

void HostAimManager::frame(const AimManagerFrame& f, AimManagerHost& h) {
    Env env(f, h, *m_);
    aim::AimManagerUpdate(*m_, f.dt, {f.frameDt, kControl, 0}, env);
    // Record 0 (aimmanager.h): the last request's queries are done at the next frame's result.
    aim::ViewColl& r = m_->view[0];
    const float range = aim::ViewRange(false, false, 0.0f);
    const bool done = ray_.handle != 0 && r.ray == ray_.handle;
    aim::ViewCollResult(r, f.camera, range, done, ray_.hit ? &ray_.result : nullptr,
                        sweep_.hit ? &sweep_.result : nullptr);
    msm2::Vec3 start, end;
    aim::ViewRay(f.camera, f.hero, r.pitch, range, &start, &end);
    ViewQueries q(*f.world, serial_);
    aim::ViewCollRequest(r, f.camera, start, end, q);
    ray_ = {q.handles[0], q.hit[0], q.hits[0]};
    sweep_ = {q.handles[1], q.hit[1], q.hits[1]};
}

msm2::Vec3 HostAimManager::viewPoint(int32_t mode) const {
    if (mode >= 1 && mode <= 4) unhosted("view collision records 1..4 (aimmanager.h)");
    return aim::ViewPoint(m_->view, mode);
}

int32_t HostAimManager::type() const { return m_->type; }

}  // namespace msm2host
