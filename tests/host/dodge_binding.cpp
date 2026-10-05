// Borrowed TraversalDodge adapter lifecycle with an actual captured c4 request and installed Peter/Miles graphs.
// Terminal actor services are controlled fixtures; this does not create a Game Actor or replay missing manager PRE.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "air.h"
#include "aim.h"
#include "aimmanager.h"
#include "camera.h"
#include "msm2/webline.h"
#include "recording.h"
#include "oracle.h"
#include "swing_anim_graph.h"
#include "zip.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {
uint64_t checks = 0;
void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
template<class F> void rejects(F&& f, const char* message) {
    bool caught = false;
    try { f(); } catch (const std::logic_error&) { caught = true; } catch (const std::runtime_error&) { caught = true; }
    check(caught, message);
}
[[noreturn]] void unused() { throw std::logic_error("unexpected controlled Dodge service"); }
template<class T> T get(const uint8_t* b, size_t offset) { T v; std::memcpy(&v, b + offset, sizeof v); return v; }
template<class T> void put(uint8_t* b, size_t offset, T v) { std::memcpy(b + offset, &v, sizeof v); }

struct Trace {
    std::vector<std::string> calls;
    void add(const char* name) { calls.emplace_back(name); }
    size_t count(const char* name) const { return std::count(calls.begin(), calls.end(), name); }
    size_t at(const char* name) const {
        const auto i = std::find(calls.begin(), calls.end(), name);
        check(i != calls.end(), name);
        return size_t(i - calls.begin());
    }
};

struct Manager final : st::DodgeStartEnv {
    st::DodgeManager& manager;
    const st::DodgeConfig& config;
    Trace& trace;
    Manager(st::DodgeManager& m, const st::DodgeConfig& c, Trace& t) : manager(m), config(c), trace(t) {}
    void ClearDebugValue() override { trace.add("continue"); }
    float RecoveryCap() override { return config.manager.recoveryCap; }
    bool HasFx() override { return false; }
    void StopFx(uint32_t) override { unused(); }
    uint32_t ActorId() override { return 17; }  // controlled fixture identity, never a runtime provider
    void SendEvent(uint32_t h, uint32_t actor) override {
        check(actor == 17 && (h == 0xeedb2021 || h == 0x23727292), "manager event/actor");
        trace.add(h == 0xeedb2021 ? "startEvent" : "continueEvent");
    }
    Vec3 TargetDirection(std::span<const uint8_t>, const Vec3&, float) override { unused(); }
    const st::DodgeStartConfig& StartConfig() override { return config.manager.start; }
    void ClearWamFlags(uint32_t f) override { check(f == 0x10, "start WAM flags"); trace.add("start"); }
    void SetWamFlags(uint32_t) override { unused(); }
    st::DodgeStartDecision Decision(uint32_t target) override {
        check(target == 0 && get<uint32_t>(manager.b, 0x1d30) == 9, "start type before decision");
        trace.add("decision"); return {};
    }
    Vec3 ActorForward() override { return {0, 0, 1}; }
    void NotifyDirection(uint32_t target, const Vec3&, uint32_t type, uint32_t mode) override {
        check(target == 0 && type == 9 && mode == 0, "direction notification"); trace.add("notify");
    }
    void DamageImmunity(uint32_t, uint32_t, float) override { unused(); }
    float ActorRecoveryTime() override { unused(); }
    void SetRecoveryMode(uint8_t) override { unused(); }
    const void* ResolveTarget(uint32_t) override { unused(); }
    void NotifyTarget(uint32_t, const void*) override { unused(); }
    bool HasSelector() override { return false; }
    int32_t SelectorMode() override { unused(); }
    bool FindCooldown() override { unused(); }
    bool HasCooldown(uint32_t) override { unused(); }
    void RemoveCooldown(uint32_t) override { unused(); }
    void SetCooldown(const char*, uint32_t, float) override { unused(); }
};

struct Base final : st::FallProcEnv {
    st::DodgeManager& manager;
    Manager& managerServices;
    Trace& trace;
    uint32_t graphFlags = 0x101;
    uint8_t event[0x180]{};
    st::FallMover* oracleMover = nullptr;
    msm2::webline::StateLineCalls* oracleLines = nullptr;
    uint64_t oracleImage = 0;
    Base(st::DodgeManager& m, Manager& s, Trace& t) : manager(m), managerServices(s), trace(t) {}
    void FarEnd(Vec3*, uint32_t*) override { unused(); }
    const Mat4& Transform() override { unused(); }
    float TransformScale() override { return 1; }
    float TransformScaleZ() override { return 1; }
    st::FallMover& Mover() override { if (oracleMover) return *oracleMover; unused(); }
    float TimeInState() override { unused(); }
    float TimeInPhase() override { unused(); }
    double FrameDt() override { unused(); }
    double FrameNow() override { unused(); }
    uint32_t ActorHandle() override { return 17; }
    uint32_t LayerHandle() override { unused(); }
    const st::FallAnimInstance* Instance(uint32_t) override { unused(); }
    uint32_t AnimRequest(uint32_t, float) override { unused(); }
    float AnimLocalTime() override { unused(); }
    float AnimLocalDuration() override { unused(); }
    bool AnimNearEnd(float) override { unused(); }
    void AnimSetVar(uint32_t, float) override { unused(); }
    float AnimGetVar(uint32_t) override { unused(); }
    void AnimSetRate(float) override { unused(); }
    void AnimRestart(uint8_t) override { unused(); }
    void AnimIflag2(const st::FallAnimInstance*, uint32_t) override { unused(); }
    void Anim28ce660(float) override { unused(); }
    uint32_t Anim28ce180(uint32_t, bool) override { unused(); }
    void Anim28cc150(uint32_t) override { unused(); }
    float Anim3257000(const st::FallAnimInstance*, uint32_t) override { unused(); }
    uint32_t Anim3256bd0(const st::FallAnimInstance*, uint32_t, uint32_t[3]) override { unused(); }
    void AnimSetState(const st::FallAnimInstance*, bool, uint32_t, uint32_t) override { unused(); }
    uint64_t Lookup(uint32_t) override { unused(); }
    uint64_t CacheTracker() override { unused(); }
    uint32_t TrackerState(uint64_t) override { unused(); }
    uint8_t TrackerFlag(uint64_t) override { unused(); }
    uint8_t TrackerByte76c(uint64_t) override { unused(); }
    bool TrackerFcc0(uint64_t) override { unused(); }
    bool TrackerF70(uint64_t) override { unused(); }
    bool TrackerB80(uint64_t) override { unused(); }
    uint32_t TrackerFda0(uint64_t, uint32_t) override { unused(); }
    void TrackerSetState(uint64_t, int32_t, int32_t, bool) override { unused(); }
    bool Landing() override { unused(); }
    bool TmLandCheck() override { unused(); }
    float Faa920(uint64_t) override { unused(); }
    bool AbilityLocked(uint32_t) override { unused(); }
    uint8_t* Event(const st::FallEvent&, uint32_t h) override { check(h == 17, "base actual Actor handle"); trace.add("baseEvent"); std::memset(event, 0, sizeof event); return event; }
    void PredictLanding(st::FallProc&, const Vec3&, const Vec3&, float, float) override { unused(); }
    uint64_t SoundSource() override { return 0; }
    void SoundParam(uint64_t, uint32_t, float) override { unused(); }
    const float* Cfg478() override { unused(); }
    uint64_t Cache320() override { return 0; }
    void LandType(uint64_t, uint32_t, uint32_t) override { unused(); }
    uint64_t Platform() override { unused(); }
    void PlatformRelease(uint64_t) override { unused(); }
    Vec3 PlatformDir(uint64_t, const Vec3&, const Vec3&) override { unused(); }
    msm2::webline::StateLineCalls& Lines() override { if (oracleLines) return *oracleLines; unused(); }
    uint64_t ClassInfo(uint32_t rva) override { if (oracleImage) return oracleImage + rva; unused(); }
    uint32_t TrackerHandle(uint64_t) override { unused(); }
    uint64_t FindComponent(uint32_t rva) override {
        if (oracleImage) trace.calls.emplace_back("component" + std::to_string(rva));
        return 0;
    }
    uint32_t ComponentHandle(uint64_t) override { unused(); }
    float ComponentF60(uint64_t) override { unused(); }
    void CreateStatsComponent(uint8_t t) override { check(t == 0x2c || t == 0x11, "base stats type"); trace.add("stats"); }
    bool TypeF3c960(uint32_t) override { unused(); }
    bool TypeF3c920(uint32_t) override { unused(); }
    uint64_t Cache1d8() override { return 0; }
    bool Obj10b5220(uint64_t) override { unused(); }
    void Obj10b46e0(uint64_t) override { unused(); }
    void Obj10b4640(uint64_t) override { unused(); }
    void Subscribe(st::FallProc&, uint32_t key, uint32_t flags) override {
        check((key == 0xc2750c8 || key == 0xba45e08) && flags == 0x10101, "base subscription");
        trace.add(key == 0xba45e08 ? "activateSubscribe" : "subscribe");
    }
    void TmF828() override { unused(); }
    bool TmF810() override { return false; }
    void WeaponC8() override { unused(); }
    void WeaponD8() override { unused(); }
    void AnimIflag(const st::FallAnimInstance*, uint32_t) override { unused(); }
    void AnimSetVarI(uint32_t, uint32_t) override { unused(); }
    void AnimSetBool(uint32_t, bool) override { unused(); }
    uint32_t AnimVarTable(int8_t) override { unused(); }
    uint32_t* GraphFlags() override { return &graphFlags; }
    uint32_t* Cache2d8() override { return nullptr; }
    void CfgBegin(const st::FallAnimInstance*) override { unused(); }
    float CfgFloat(uint32_t) override { unused(); }
    const float* CfgEvent(uint32_t) override { unused(); }
    float CfgActor(uint32_t hash) override { check(hash == 0x85074850, "base actor config hash"); return 0; }
    uint64_t StartWebLineCfg() override { unused(); }
    bool JumpPeakFlag() override { unused(); }
    float StartLeansTime() override { unused(); }
    void JumpVf37() override { unused(); }
    void JumpVf42(st::FallProc&) override { trace.add("baseCamera"); }
    void ResetPredictor(st::FallProc&) override { unused(); }
    uint64_t TraversalConfig() override { return 0; }
    uint64_t ConfigHandle(uint64_t) override { return 0; }
    uint64_t ConfigLookup(uint64_t) override { unused(); }
    uint64_t CacheA8() override { return 1; }
    void MacroClear() override { trace.add("baseMacroClear"); }
    bool IsA(uint64_t cls, uint32_t base) override {
        if (!oracleImage) unused();
        check(base == kStateJump || base == 0xb2464b0 || base == kStateFall || base == 0xb24b330, "oracle class base");
        trace.calls.emplace_back("isA" + std::to_string(base));
        return cls == oracleImage + kStateJump && base == kStateJump;
    }
    const st::FallAnimInstance* AnimFindLayer(uint32_t hash) override {
        if (!oracleImage) unused();
        trace.calls.emplace_back("animFind" + std::to_string(hash));
        return nullptr;
    }
    void AnimRemove(uint32_t) override { unused(); }
    void SoundDeinit(uint64_t, uint32_t) override {}
    void Component29ba570(uint64_t) override { unused(); }
    uint64_t Cache2e8() override { return 1; }
    uint64_t Cache108() override { return 0; }
    void Camera105c6b0(uint64_t, uint32_t) override { unused(); }
    uint64_t Cache168() override { return 1; }
    void DodgeEnd() override { if (oracleImage) trace.add("baseContinue"); else st::DodgeManagerContinue(manager, 100, managerServices); }
    uint64_t HeroPointerCache() override { trace.add("baseCache"); return 0x12345678; }  // controlled fixture only
    void MacroSet(uint32_t bits) override { check(bits == 0x20, "base activation macro"); trace.add("baseMacroSet"); }
};

struct Actor final : st::DodgeProcCalls, st::DodgeProcExitCalls, st::DodgeLeaveCalls, st::TraversalDodgeCalls {
    st::DodgeManager& manager;
    const st::DodgeConfig& config;
    Trace& trace;
    uint32_t entity = 0;
    Vec3 hint{};
    Actor(st::DodgeManager& m, const st::DodgeConfig& c, Trace& t) : manager(m), config(c), trace(t) {}
    msm2::Mat3 ActorRows() override { unused(); }
    void SetTag(uint32_t, uint32_t) override { unused(); }
    void JumpOnEnter() override { unused(); }
    uint64_t DodgeDataOf(uint8_t) override { unused(); }
    void MacroSet(uint32_t flags) override { check(flags == 0x400, "Dodge macro"); trace.add("macro"); }
    void ProcFlags(uint32_t) override { unused(); }
    uint32_t DamageModifier(float a, float b, float duration) override {
        check(get<uint32_t>(manager.b, 0x1d30) == 9, "DodgeStart precedes damage");
        const auto& d = config.entry(0x2c);
        check(a == d.invulnerableTime && b == d.knockbackImmuneTime && duration == -1, "authored damage values");
        trace.add("damage"); return 73;
    }
    uint32_t HandleId(const uint8_t* h) override { entity = get<uint32_t>(h, 0); trace.add("handle"); return entity; }
    bool EntityExists(uint32_t h) override { check(h == entity, "collision entity"); return true; }
    bool CollisionObject() override { return true; }
    void Ignore(uint32_t h) override { check(h == entity, "ignore actual request entity"); trace.add("ignore"); }
    bool HasGraph() override { return true; }
    void PinTag(uint32_t) override { unused(); }
    void Sound(uint32_t h) override {
        check(h == 0xb92f03ed || h == 0xfefa7741, "Dodge sound");
        trace.add(h == 0xb92f03ed ? "enterSound" : "exitSound");
    }
    void JumpOnExit() override { unused(); }
    void Release(uint32_t h) override { check(h == 73, "release actual modifier"); trace.add("release"); }
    bool HasDodgeManager() override { unused(); }
    void DodgeContinue() override { unused(); }
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t f) override { check(f == 0x400, "clear Dodge macro"); trace.add("macroClear"); }
    void Unignore(uint32_t h) override { check(h == entity, "unignore actual entity"); trace.add("unignore"); }
    bool HasRope() override { return true; }
    void ExitChannel(uint32_t channel, uint32_t slot) override {
        check(channel == 7 && slot < 2, "Dodge rope exit"); trace.add(slot ? "channel1" : "channel0");
    }
    void CameraHintClear() override { hint = {}; trace.add("hintClear"); }
    void HunterVelocityOverride() override { trace.add("hunterOverride"); }
    void CameraVelHint(const Vec3& v) override { hint = v; trace.add("hint"); }
    void Push(const Vec3&) override { trace.add("push"); }
    Vec3 FloorClamp(const Vec3& r) override { trace.add("clamp"); return r; }
};

// All surrounding transition answers are required providers; the native adapter owns selection/direction/request.
struct Jump final : st::TransitionJumpEnv, st::DodgeTransitionCalls {
    const st::DodgeConfig& config;
    const st::DodgeTuning& tuning;
    Trace& trace;
    bool pressed = true;
    st::DodgeRequest accepted{};
    Jump(const st::DodgeConfig& c, const st::DodgeTuning& t, Trace& tr) : config(c), tuning(t), trace(tr) {}
    st::JumpMotionConfig MotionConfig(uint32_t t) override {
        const auto& e = config.entry(t); return {e.jumpHeight, e.timeToPeak, e.timeToFall};
    }
    float StickInput() override { return 0; }
    uint32_t TraversalAnim(uint32_t) override { return 0xbf687ec9; }
    bool OverrideAnim(uint32_t*) override { return false; }
    float HeroGravity() override { return 24; }
    int32_t DodgeType(uint8_t k, const st::SwingJumpData* d, float, bool bit) override {
        check(k == 0 && d && d->f0c == 0x11 && !bit, "native Jump argument convention"); return 0x24;
    }
    bool TrackerTarget() override { return false; }
    int32_t TrackerMode() override { return 0; }
    bool RequestTrackerJump(const st::TrackerJumpRequest&) override { unused(); }
    bool PressedAlt(uint32_t b, float w) override { check(b == 0x5f911068 && w == .2f, "native press window"); return pressed; }
    bool Held(uint32_t) override { return false; }
    bool ActionDown(uint32_t) override { return false; }
    bool Pressed(uint32_t, float) override { unused(); }
    bool InputQueued() override { return false; }
    const st::DodgeEntry& Entry(int32_t) override { unused(); }
    Vec3 DirectionHint() override { unused(); }
    uint64_t VolumeHandle() override { return 0; }
    const void* Resolve(uint64_t) override { unused(); }
    Vec3 EntityPos(const void*) override { unused(); }
    int32_t TargetKind(const void*, const Vec3&) override { unused(); }
    Vec3 DodgeDirection(const Vec3&) override { unused(); }
    uint32_t EntryClass(const st::DodgeEntry&) override { unused(); }
    bool LedgeTangent(Vec3&) override { unused(); }
    bool AssistMode() override { return false; }
    bool JumpOffTarget(uint32_t&) override { unused(); }
    Vec3 MoverVelocity() override { return {0, 1, 12}; }
    bool AirDodgeBlocked() override { return false; }
    bool TraversalDodge(const void*) override { unused(); }
    uint64_t EntityHandle(const void*) override { unused(); }
    bool Request(uint32_t, const st::JumpDodgeRequest&) override { unused(); }
    bool InputHeld() override { return false; }
    void Consume() override { pressed = false; trace.add("consume"); }
    float JumpGravity() override { return 24; }
    void TrackerSpeedLimit() override { unused(); }
    uint64_t HeroHandle() override { return 0x12345; }
    const st::DodgeTuning& Tuning() override { unused(); }
    bool Request(const st::DodgeRequest& r) override { accepted = r; trace.add("request"); return true; }
};

struct Tracker final : msm2::tracker::TrackerHost {
    void FallModeTag(uint32_t) override {}
    void ReleaseEvent() override {}
    float BonusSum(uint32_t) override { return 0; }
};
struct Camera final : CameraTargetCalls {
    msm2::camera::HeroCameraTarget target{};
    msm2::camera::HeroCameraTarget& state() override { return target; }
    void stateChange() override {}
    void at(const Vec3&, uint32_t) override {}
    Mat4 matrix() override { return msm2::BasisFromDirPos({0, 30, 0}, {0, 0, 1}, {0, 1, 0}); }
    float height() override { return 1; }
    Vec3 last() override { return {}; }
    msm2::camera::FollowController& controller() override { return ctrl; }
    msm2::camera::FollowController ctrl{};
};
struct Input final : TmInputHost {
    msm2::Mat3 camera() override { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }
    Vec3 up() override { return {0, 1, 0}; }
    uint32_t macroFlags() override { return 0x420; }
    bool macroF82() override { return false; }
    void lockMask(uint32_t out[4]) override { std::memset(out, 0, 16); }
    void addLock(uint32_t, uint32_t, float) override {}
    bool localF134Clear() override { return true; }
    bool cacheF1c0() override { return false; }
    bool gate() override { return true; }
    bool wingsuitInputTest() override { return false; }
    bool abilityBusy(uint32_t) override { return false; }
    int32_t moverMode() override { return 2; }
    bool inAirTrick() override { return false; }
};
struct Lines final : msm2::webline::StateLineCalls {
    Trace& trace;
    explicit Lines(Trace& t) : trace(t) {}
    bool Entity(uint32_t) override { return false; }
    uint64_t RopeAsset(uint64_t) override { unused(); }
    bool Acquire(uint32_t*, int32_t, int32_t, uint64_t, uint32_t, uint32_t) override { unused(); }
    void FarJoint(uint32_t, uint32_t, uint32_t) override { unused(); }
    void FarEntity(uint32_t, uint32_t, const Vec3&, bool) override { unused(); }
    void FarPoint(uint32_t, const Vec3&) override { unused(); }
    void Release(uint32_t* h) override { *h = 0; }
    void DropTogether(uint32_t, uint32_t, float) override {}
    void TakeDelayed(uint32_t*, uint32_t*) override {}
    void ReleaseDelayed() override { trace.add("baseExit"); }
};
// Independent original12dc930 caller check. Component/platform resources are absent;
// manager completion and event allocation are explicit controlled terminal services.
// Its base deactivation, land classification, camera-release and DodgeEnd virtual bodies stay original.
struct NativeBase {
    Base& services;
    std::array<uint8_t, 0x330> cache{};
    std::array<uint8_t, 0x90> actor{};
    std::array<uint8_t, 0x80> graph{};
    std::array<uint64_t, 12> macroVtable{};
    uint64_t macro = 0;
    std::array<uint64_t, 44> procVtable{};
    explicit NativeBase(Base& s) : services(s) {}
};
NativeBase* nativeBase = nullptr;
#define MSABI __attribute__((ms_abi))
MSABI void baseEmpty(void*) {}
MSABI void baseMacro(void* macro, uint32_t flags) {
    check(macro == &nativeBase->macro && flags == 0x20, "original base macro arguments");
    nativeBase->services.MacroClear();
}
MSABI void* baseComponent(void*, const void* info) {
    const auto rva = uintptr_t(info) - nativeBase->services.oracleImage;
    return reinterpret_cast<void*>(nativeBase->services.FindComponent(uint32_t(rva)));
}
MSABI bool baseIsA(const void* info, const void* base) {
    return nativeBase->services.IsA(uintptr_t(info), uint32_t(uintptr_t(base) - nativeBase->services.oracleImage));
}
MSABI void* baseAnimFind(void*, uint32_t hash) {
    return const_cast<st::FallAnimInstance*>(nativeBase->services.AnimFindLayer(hash));
}
MSABI uint32_t* baseHandle(void*, uint32_t* out) { *out = nativeBase->services.ActorHandle(); return out; }
MSABI void* baseEvent(void*, uint32_t hash, uint32_t actor, const uint32_t* sameActor) {
    check(hash == 0x37356b17 && actor == 17 && *sameActor == 17, "original base event arguments");
    return nativeBase->services.Event({hash, 1, 0, 0, 0}, actor);
}
MSABI void baseLines(void*) { nativeBase->services.Lines().ReleaseDelayed(); }
MSABI void baseContinue(void*) { nativeBase->services.DodgeEnd(); }

void originalBaseExit(const char* assets) {
    auto& original = ts::Oracle::get();
    msm2::assets::Archives archives(assets);
    const auto config = st::LoadDodgeConfig(archives);
    st::DodgeManager manager{};
    Trace trace;
    Manager managerServices(manager, config, trace);
    Base base(manager, managerServices, trace);
    Lines lines(trace);
    st::FallMover mover{};
    st::FallProc proc{};
    st::FallGlobals globals{0, 0, 0, .01f, {}};
    base.oracleImage = uintptr_t(original.exe.base);
    base.oracleMover = &mover;
    base.oracleLines = &lines;
    NativeBase native(base);
    nativeBase = &native;
    native.macroVtable[0x58 / 8] = uintptr_t(&baseMacro);
    native.macro = uintptr_t(native.macroVtable.data());
    native.procVtable[0x90 / 8] = uintptr_t(&baseEmpty);
    native.procVtable[0xa8 / 8] = base.oracleImage + 0x12dfbc0;
    native.procVtable[0x130 / 8] = base.oracleImage + 0x12de0f0;
    native.procVtable[0x158 / 8] = base.oracleImage + 0x12de710;
    put(native.cache.data(), 0xa8, uintptr_t(&native.macro));
    put(native.cache.data(), 0xf8, uintptr_t(&mover));
    put(native.cache.data(), 0x50, uintptr_t(native.graph.data()));
    put(native.cache.data(), 0x168, uintptr_t(&manager));
    put(native.cache.data(), 0x2e8, uintptr_t(&lines));
    const std::pair<uint32_t, const void*> terminals[] = {
        {0x29bd860, reinterpret_cast<const void*>(&baseComponent)},
        {0x29bea20, reinterpret_cast<const void*>(&baseComponent)},
        {0x29ba530, reinterpret_cast<const void*>(&baseIsA)},
        {0x28cc1a0, reinterpret_cast<const void*>(&baseAnimFind)},
        {0x29ba730, reinterpret_cast<const void*>(&baseHandle)},
        {0x2a3eea0, reinterpret_cast<const void*>(&baseEvent)},
        {0x10ebec0, reinterpret_cast<const void*>(&baseLines)},
        {0x1089220, reinterpret_cast<const void*>(&baseContinue)},
    };
    for (const auto& [rva, fn] : terminals) original.exe.patch_jump(rva, fn);
    auto callOriginal = original.fn<MSABI void (*)(void*, const void*, const void*)>(0x12dc930);
    uint64_t rng = 0x569e120000ull;
    auto random = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return uint32_t(rng); };
    const auto beforeChecks = checks;
    for (size_t i = 0; i < 100000; ++i) {
        auto* bytes = reinterpret_cast<uint8_t*>(&proc);
        for (size_t off = 0; off < sizeof proc; off += 4) put(bytes, off, random());
        put(bytes, 0, uintptr_t(native.procVtable.data()));
        put(bytes, 0x10, uintptr_t(native.actor.data()));
        put(bytes, 0xf0, uintptr_t(native.cache.data()));
        proc.flags475 &= 0xb0;  // no platform/weapon resource input; those branches remain unsupported here
        proc.landSent = random() & 1;
        proc.vy = float(int(random() % 40) - 20);
        proc.f3d4 = float(int(random() % 4) - 1);
        proc.f3d8 = float(int(random() % 4) - 1);
        mover.flags77c = random();
        mover.f460 = random() & 1;
        mover.f440 = float(int(random() % 100) - 50) * .03f;
        mover.f444 = float(int(random() % 100) - 10) * .001f;
        globals.groundEps = random() & 1 ? .01f : .05f;
        original.exe.ref<float>(0x993a5ec) = globals.groundEps;
        put(native.actor.data(), 0x88, uint16_t(random() & 1));
        base.graphFlags = random();
        const auto initialGraphFlags = base.graphFlags;
        const auto initialProc = proc;
        const auto initialMover = mover;
        const uint64_t next = i % 3 == 0 ? 0 : base.oracleImage + (i % 3 == 1 ? kStateJump : 0xb244c70);
        std::memset(base.event, 0xa7, sizeof base.event);
        trace.calls.clear();
        st::JumpOnExit(proc, next, nullptr, globals, base);
        const auto portProc = proc;
        const auto portMover = mover;
        const auto portGraphFlags = base.graphFlags;
        const auto portCalls = trace.calls;
        std::array<uint8_t, sizeof base.event> portEvent;
        std::memcpy(portEvent.data(), base.event, portEvent.size());
        proc = initialProc;
        mover = initialMover;
        put(native.graph.data(), 0x74, initialGraphFlags);
        std::memset(base.event, 0xa7, sizeof base.event);
        trace.calls.clear();
        callOriginal(&proc, reinterpret_cast<const void*>(next), nullptr);
        check(std::memcmp(&proc, &portProc, sizeof proc) == 0, "original base exit whole processor");
        check(std::memcmp(&mover, &portMover, sizeof mover) == 0, "original base exit whole mover");
        check(get<uint32_t>(native.graph.data(), 0x74) == portGraphFlags, "original base exit graph flags");
        check(std::memcmp(base.event, portEvent.data(), portEvent.size()) == 0, "original base exit event buffer");
        check(trace.calls == portCalls, "original base exit ordered terminal calls");
    }
    nativeBase = nullptr;
    std::printf("base Jump exit: 100000 original calls/%llu checks, 0 differences; absent resource edges remain open\n",
                static_cast<unsigned long long>(checks - beforeChecks));
}
#undef MSABI

void originalManagerConstructor() {
    auto& original = ts::Oracle::get();
    const auto image = uintptr_t(original.exe.base);
    // Actual LEA108414c/1084167 operands; the library receives live metadata, not baked game VAs.
    const uint64_t componentVtable = image + 0x1084153 + get<int32_t>(reinterpret_cast<const uint8_t*>(original.exe.base), 0x108414f);
    const uint64_t managerVtable = image + 0x108416e + get<int32_t>(reinterpret_cast<const uint8_t*>(original.exe.base), 0x108416a);
    auto originalTarget = original.fn<__attribute__((ms_abi)) void* (*)(void*)>(0x108e460);
    auto originalManager = original.fn<__attribute__((ms_abi)) void* (*)(void*)>(0x1084130);
    uint64_t rng = 0x4130841300ull;
    auto random = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return uint32_t(rng); };
    std::array<uint8_t, 0xa0> originalRecord, portRecord;
    for (size_t i = 0; i < 100000; ++i) {
        for (size_t off = 0; off < originalRecord.size(); off += 4) put(originalRecord.data(), off, random());
        portRecord = originalRecord;
        const size_t offset = 16 + i % 8;
        st::DodgeTargetConstruct(std::span<uint8_t, 0x80>(portRecord.data() + offset, 0x80));
        check(originalTarget(originalRecord.data() + offset) == originalRecord.data() + offset,
              "original target constructor return");
        check(portRecord == originalRecord, "target constructor whole record/unaligned guards");
    }
    struct Packet {
        std::array<uint8_t, 16> prefix;
        st::DodgeManager manager;
        std::array<uint8_t, 16> suffix;
    };
    static_assert(offsetof(Packet, manager) == 16 && sizeof(Packet) == sizeof(st::DodgeManager) + 32);
    Packet nativePacket, portPacket;
    std::memset(&nativePacket, 0x7b, sizeof nativePacket);
    portPacket = nativePacket;
    rejects([&] { st::DodgeManagerConstruct(portPacket.manager, 0, managerVtable); }, "missing base metadata accepted");
    rejects([&] { st::DodgeManagerConstruct(portPacket.manager, componentVtable, 0); }, "missing manager metadata accepted");
    check(std::memcmp(&nativePacket, &portPacket, sizeof nativePacket) == 0, "missing metadata mutated constructor storage");
    for (size_t i = 0; i < 100000; ++i) {
        for (size_t off = 0; off < sizeof nativePacket; off += 4)
            put(reinterpret_cast<uint8_t*>(&nativePacket), off, random());
        portPacket = nativePacket;
        st::DodgeManagerConstruct(portPacket.manager, componentVtable, managerVtable);
        check(originalManager(&nativePacket.manager) == &nativePacket.manager, "original manager constructor return");
        check(std::memcmp(&nativePacket, &portPacket, sizeof nativePacket) == 0,
              "manager constructor whole state/guards/unwritten bytes");
    }
    std::printf("Dodge constructor: 100000 packed targets +100000 complete managers, 400003 checks/0; initialize remains required\n");
}

//Whole10839d0 caller against original code. Prius/Actor/message services are controlled;
//unwritten local scratch is cloned from native PRE, never supplied to runtime.
struct InitializeFixture final : st::DodgeInitializeEnv {
    st::DodgeManager& manager;
    uint64_t image;
    std::array<uint8_t, 0x330> cache{};
    std::array<std::array<uint8_t, 0xc0>, 2> actors{};
    std::array<std::array<uint8_t, 0x20>, 2> components{};
    std::array<uint8_t, 0x50> incomingDefaults{}, parryDefaults{};
    std::array<uint64_t, 4> messages{};
    st::DodgeInitializeWorkspace nativeWorkspace{};
    std::array<uint8_t, 0x50> finalIncoming;
    std::array<uint8_t, 0x58> finalParry;
    std::vector<uint8_t> calls;
    uint8_t* incoming = nullptr;
    uint8_t* parry = nullptr;
    bool native = false, hasCache = false, changeActor = false;
    size_t subscriptions = 0;
    static constexpr uint32_t globals[4] = {0xc26b818, 0xba86f28, 0xba4a780, 0xba4a7a8};
    InitializeFixture(st::DodgeManager& m, uint64_t i) : manager(m), image(i) {}
    template<class T> void record(T v) {
        const auto* p = reinterpret_cast<const uint8_t*>(&v); calls.insert(calls.end(), p, p + sizeof v);
    }
    void bytes(std::span<uint8_t> s) { calls.insert(calls.end(), s.begin(), s.end()); }
    uint32_t actorRole(uint64_t actor) {
        for (uint32_t i = 0; i < actors.size(); ++i) if (actor == uintptr_t(actors[i].data())) return i;
        throw std::logic_error("initializer used undeclared Actor");
    }
    uint8_t* HeroPointerCache(uint64_t actor) override {
        record(uint32_t(0xf230a0)); record(actorRole(actor)); return hasCache ? cache.data() : nullptr;
    }
    void PriusCall(uint32_t rva, std::span<uint8_t> object) override {
        record(rva); bytes(object);
        if (rva == 0x3b2dd70) {
            check(object.size() == 0x50, "incoming scope size"); incoming = object.data();
            if (native) std::memcpy(nativeWorkspace.incoming, object.data(), object.size());
            std::memcpy(object.data(), incomingDefaults.data(), 0x50);
        } else if (rva == 0x1b0fd50) {
            check(object.size() == 0x58, "parry scope size"); parry = object.data();
            if (native) std::memcpy(nativeWorkspace.parry, object.data(), object.size());
            std::memcpy(object.data(), parryDefaults.data(), 0x50);
        } else if (rva == 0x3b39b80 || rva == 0x1b1d950) {
            if (rva == 0x1b1d950)
                check(get<uint64_t>(object.data(), 0) == image + 0x542a630 && object[0x50] == 1,
                      "native parry scope vtable/flag before initialize");
            object[0x28] ^= 0xb3;
        } else if (rva == 0x3b37030) {
            //Native reads the handle only after this callback, and rereads Actor for parry creation.
            put(components[0].data(), 0x1c, get<uint32_t>(components[0].data(), 0x1c) ^ 0x78115e77);
            if (changeActor) put(manager.b, 0x10, uintptr_t(actors[1].data()));
            object[0x20] ^= 0x91;
        } else if (rva == 0x1b1a250) {
            check(get<uint64_t>(object.data(), 0) == image + 0x542a630, "parry vtable restored before scope cleanup");
            put(object.data(), 0, image + 0x5616228);
            object[0x30] ^= 0x5b;
        } else if (rva == 0x1b10370 || rva == 0x3b2e740) {
            object[0x40] ^= 0x79;
        } else throw std::logic_error("undeclared initializer scoped call");
        bytes(object);
        if (rva == 0x3b2e740) {
            //Capture while the original local objects are alive, before the native frame returns.
            std::memcpy(finalIncoming.data(), incoming, finalIncoming.size());
            std::memcpy(finalParry.data(), parry, finalParry.size());
        }
    }
    uint8_t* CreateComponent(uint64_t actor, uint32_t cls, std::span<uint8_t> prius) override {
        record(uint32_t(0x28a42c0)); record(actorRole(actor)); record(cls); bytes(prius);
        check(cls == 0xc218410 || cls == 0xb1f23d0, "initializer actual component class");
        if (cls == 0xb1f23d0) {
            check(actorRole(actor) == uint32_t(changeActor), "Actor reread after incoming cleanup");
            check(prius[0x50] == 1, "parry caller flag retained");
        }
        return components[cls == 0xc218410 ? 0 : 1].data();
    }
    void DamageMode(uint8_t* component, uint32_t mode) override {
        check(component == components[0].data() && mode == 0, "initializer damage mode args");
        record(uint32_t(0x341f170)); record(mode); component[0x18] ^= 0x17;
    }
    uint64_t NativeAddress(uint32_t rva) override { return image + rva; }
    uint64_t MessageType(uint32_t rva) override {
        check(std::find(std::begin(globals), std::end(globals), rva) != std::end(globals), "initializer registered message role");
        return ts::Oracle::get().exe.ref<uint64_t>(rva);
    }
    void Subscribe(st::DodgeManager& self, std::span<uint8_t, 0x30> desc) override {
        check(&self == &manager && subscriptions < 4, "initializer subscription lifetime/count");
        record(uint32_t(0x29b9ef0)); bytes(desc);
        if (native && subscriptions == 0) {
            //Only these bytes are not written by10839d0; preserve the native caller PRE padding.
            std::memcpy(nativeWorkspace.delegate + 0x14, desc.data() + 0x14, 4);
            std::memcpy(nativeWorkspace.descriptor + 0x2c, desc.data() + 0x2c, 4);
        }
        //A message callback may change the retained Prius. The caller must restore its scope vtable.
        put(parry, 0, uint64_t{0});
        ++subscriptions;
    }
    void ClearDebugValue() override { record(uint32_t(0x2db0240)); }
    void prepareGlobals() {
        for (size_t i = 0; i < 4; ++i) ts::Oracle::get().exe.ref<uint64_t>(globals[i]) = uintptr_t(&messages[i]);
    }
};
InitializeFixture* initializer = nullptr;
#define MSABI __attribute__((ms_abi))
MSABI void* initCache(void* actor) { return initializer->HeroPointerCache(uintptr_t(actor)); }
template<uint32_t Rva> MSABI void* initPrius(void* object) {
    constexpr size_t extent = Rva == 0x1b0fd50 || Rva == 0x1b1d950 || Rva == 0x1b1a250 || Rva == 0x1b10370 ? 0x58 : 0x50;
    initializer->PriusCall(Rva, {static_cast<uint8_t*>(object), extent}); return object;
}
MSABI void* initComponent(void* actor, const void* cls, void* prius) {
    const auto rva = uint32_t(uintptr_t(cls) - initializer->image);
    return initializer->CreateComponent(uintptr_t(actor), rva, {static_cast<uint8_t*>(prius), rva == 0xc218410 ? 0x50u : 0x58u});
}
MSABI void initMode(void* component, uint32_t mode) { initializer->DamageMode(static_cast<uint8_t*>(component), mode); }
MSABI void initSubscribe(void* self, void* desc) {
    initializer->Subscribe(*static_cast<st::DodgeManager*>(self), std::span<uint8_t, 0x30>(static_cast<uint8_t*>(desc), 0x30));
}
MSABI void initDebug(void* object, uint32_t key, uint64_t value) {
    check(uintptr_t(object) == initializer->image + 0x9f97420 && key == 10 && value == 0, "initializer debug arguments");
    initializer->ClearDebugValue();
}
#undef MSABI
void originalManagerInitialize() {
    auto& original = ts::Oracle::get();
    const auto image = uintptr_t(original.exe.base);
    original.exe.set_import("vcruntime140.dll!memset", original.crt<const void*>("memset"));
    const std::pair<uint32_t, const void*> services[] = {
        {0xf230a0, reinterpret_cast<const void*>(&initCache)},
        {0x3b2dd70, reinterpret_cast<const void*>(&initPrius<0x3b2dd70>)},
        {0x3b39b80, reinterpret_cast<const void*>(&initPrius<0x3b39b80>)},
        {0x3b37030, reinterpret_cast<const void*>(&initPrius<0x3b37030>)},
        {0x1b0fd50, reinterpret_cast<const void*>(&initPrius<0x1b0fd50>)},
        {0x1b1d950, reinterpret_cast<const void*>(&initPrius<0x1b1d950>)},
        {0x1b1a250, reinterpret_cast<const void*>(&initPrius<0x1b1a250>)},
        {0x1b10370, reinterpret_cast<const void*>(&initPrius<0x1b10370>)},
        {0x3b2e740, reinterpret_cast<const void*>(&initPrius<0x3b2e740>)},
        {0x28a42c0, reinterpret_cast<const void*>(&initComponent)},
        {0x341f170, reinterpret_cast<const void*>(&initMode)},
        {0x29b9ef0, reinterpret_cast<const void*>(&initSubscribe)},
        {0x2db0240, reinterpret_cast<const void*>(&initDebug)},
    };
    for (const auto& [rva, fn] : services) original.exe.patch_jump(rva, fn);
    auto initializeOriginal = original.fn<__attribute__((ms_abi)) void (*)(void*)>(0x10839d0);
    st::DodgeManager manager;
    InitializeFixture fixture(manager, image);
    initializer = &fixture;
    uint64_t rng = 0x390100001080ull;
    auto random = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return uint32_t(rng); };
    const auto beforeChecks = checks;
    std::memset(manager.b, 0x6d, sizeof manager.b);
    put(manager.b, 0x10, uint64_t{0});
    const auto withoutActor = manager;
    st::DodgeInitializeWorkspace missingWorkspace{};
    rejects([&] { st::DodgeManagerInitialize(manager, missingWorkspace, fixture); }, "initializer accepted missing Actor");
    check(std::memcmp(&manager, &withoutActor, sizeof manager) == 0 && fixture.calls.empty(),
          "missing Actor mutated initializer state or called services");
    for (size_t i = 0; i < 50000; ++i) {
        for (size_t off = 0; off < sizeof manager; off += 4) put(manager.b, off, random());
        put(manager.b, 0x10, uintptr_t(fixture.actors[0].data()));
        for (auto& comp : fixture.components) for (size_t off = 0; off < comp.size(); off += 4) put(comp.data(), off, random());
        for (auto& v : fixture.cache) v = uint8_t(random());
        for (auto& v : fixture.incomingDefaults) v = uint8_t(random());
        for (auto& v : fixture.parryDefaults) v = uint8_t(random());
        fixture.hasCache = i & 1; fixture.changeActor = i & 2;
        const auto preManager = manager;
        const auto preComponents = fixture.components;
        const auto preCache = fixture.cache;
        fixture.native = true; fixture.calls.clear(); fixture.subscriptions = 0; fixture.prepareGlobals();
        initializeOriginal(&manager);
        check(fixture.subscriptions == 4, "original initialized four subscriptions");
        const auto nativeManager = manager;
        const auto nativeComponents = fixture.components;
        const auto nativeCache = fixture.cache;
        const auto nativeCalls = fixture.calls;
        const auto nativeIncoming = fixture.finalIncoming;
        const auto nativeParry = fixture.finalParry;
        st::DodgeInitializeWorkspace workspace = fixture.nativeWorkspace;
        manager = preManager; fixture.components = preComponents; fixture.cache = preCache;
        fixture.native = false; fixture.calls.clear(); fixture.subscriptions = 0; fixture.prepareGlobals();
        st::DodgeManagerInitialize(manager, workspace, fixture);
        check(std::memcmp(&manager, &nativeManager, sizeof manager) == 0, "initializer whole manager");
        check(fixture.components == nativeComponents && fixture.cache == nativeCache, "initializer whole components/cache");
        check(fixture.calls == nativeCalls, "initializer whole scoped inputs/descriptor/ordered args");
        check(std::memcmp(workspace.incoming, nativeIncoming.data(), nativeIncoming.size()) == 0 &&
              std::memcmp(workspace.parry, nativeParry.data(), nativeParry.size()) == 0, "initializer retained scope bytes");
    }
    initializer = nullptr;
    std::printf("Dodge initialize: 50000 original callers/%llu checks0; controlled Prius/Actor/message services\n",
                static_cast<unsigned long long>(checks - beforeChecks));
}

//1083d30/1083dc0 are original; target clear, hit reaction, WAM and registry services are controlled.
struct LifecycleFixture final : st::DodgeLifecycleEnv {
    st::DodgeManager& manager;
    uint64_t image;
    std::array<std::array<uint8_t, 0xc0>, 2> actors{};
    std::array<std::array<uint8_t, 0x330>, 2> caches{};
    std::array<uint8_t, 0x400> hit{};
    std::vector<uint8_t> calls;
    uint32_t countMode = 0, clears = 0;
    bool changeActor = false, changeFlag = false, toggleLookup = false, cacheFound = false;
    LifecycleFixture(st::DodgeManager& m, uint64_t i) : manager(m), image(i) {}
    template<class T> void record(T v) {
        const auto* b = reinterpret_cast<const uint8_t*>(&v); calls.insert(calls.end(), b, b + sizeof v);
    }
    uint32_t actorRole(uint64_t actor) {
        for (uint32_t i = 0; i < actors.size(); ++i) if (actor == uintptr_t(actors[i].data())) return i;
        throw std::logic_error("lifecycle used undeclared Actor");
    }
    void ClearTarget(st::DodgeManager& self, std::span<uint8_t, 0xa0> target) override {
        check(&self == &manager, "deactivate actual manager");
        const auto offset = target.data() - (manager.b + 0x58);
        check(offset >= 0 && offset % 0xa0 == 0 && offset / 0xa0 < 16, "deactivate native target slot");
        record(uint32_t(0x10859b0)); record(uint32_t(offset / 0xa0));
        calls.insert(calls.end(), target.begin(), target.end());
        target[0x8c] ^= 0x93;
        if (clears++ == 0) {
            const auto count = get<uint32_t>(manager.b, 0xa58);
            if (countMode == 1) put(manager.b, 0xa58, uint32_t{0});
            if (countMode == 2 && count < 16) put(manager.b, 0xa58, count + 1);
            put(manager.b, 0x48, uintptr_t(caches[1].data()));
            if (changeActor) put(manager.b, 0x10, uintptr_t(actors[1].data()));
            if (changeFlag) manager.b[0x1d96] ^= 4;
        }
        calls.insert(calls.end(), target.begin(), target.end());
    }
    void ReleaseHitReaction(uint8_t* component) override {
        check(component == hit.data() && !(manager.b[0x1d96] & 4), "hit reaction after native flag clear");
        record(uint32_t(0x10f4b90));
        const auto value = get<uint32_t>(hit.data(), 0x38c) - 1u;
        put(hit.data(), 0x38c, value & 0x80000000u ? 0u : value);
        if (changeActor) put(manager.b, 0x10, uintptr_t(actors[0].data()));
    }
    void ClearWamFlags(uint64_t actor, uint32_t flags) override {
        check(flags == 0x10 && get<uint32_t>(manager.b, 0x1cf0) == 0, "WAM after native timer clear");
        const auto role = actorRole(actor);
        record(uint32_t(0xfbb030)); record(role); record(flags);
        actors[role][0x70] ^= uint8_t(flags);
    }
    void ClearDebugValue(uint32_t key) override {
        check(key == 3, "detach actual debug key"); record(uint32_t(0x2db0240)); record(key);
        auto role = actorRole(get<uint64_t>(manager.b, 0x10));
        if (changeActor) role ^= 1;
        put(manager.b, 0x10, uintptr_t(actors[role].data()));
        if (toggleLookup) put(actors[role].data(), 0x88, uint16_t(get<uint16_t>(actors[role].data(), 0x88) ? 0 : 1));
    }
    uint8_t* FindComponent(uint8_t* list, uint32_t cls, bool indexed) override {
        const auto role = actorRole(get<uint64_t>(manager.b, 0x10));
        check(cls == 0xb1f26d0 && list == actors[role].data() + (indexed ? 0x80 : 0x58) &&
              indexed == bool(get<uint16_t>(actors[role].data(), 0x88)), "detach fresh Actor/list/indexed lookup");
        record(uint32_t(indexed ? 0x29bd860 : 0x29bea20)); record(role); record(cls);
        list[0] ^= 0x78;
        return cacheFound ? caches[role].data() : nullptr;
    }
};
LifecycleFixture* lifetime = nullptr;
#define MSABI __attribute__((ms_abi))
MSABI void lifeTarget(void* self, void* target) {
    lifetime->ClearTarget(*static_cast<st::DodgeManager*>(self),
                          std::span<uint8_t, 0xa0>(static_cast<uint8_t*>(target), 0xa0));
}
MSABI void lifeHit(void* component, uint32_t entity) {
    check(entity == 0, "deactivate hit reaction entity"); lifetime->ReleaseHitReaction(static_cast<uint8_t*>(component));
}
MSABI void lifeWam(void* actor, uint32_t flags) { lifetime->ClearWamFlags(uintptr_t(actor), flags); }
MSABI void lifeDebug(void* object, uint32_t key, uint64_t value) {
    check(uintptr_t(object) == lifetime->image + 0x9f97420 && value == 0, "detach native debug arguments");
    lifetime->ClearDebugValue(key);
}
template<bool Indexed> MSABI void* lifeFind(void* list, void* cls) {
    return lifetime->FindComponent(static_cast<uint8_t*>(list), uint32_t(uintptr_t(cls) - lifetime->image), Indexed);
}
#undef MSABI
void originalManagerLifetime() {
    auto& original = ts::Oracle::get();
    const auto image = uintptr_t(original.exe.base);
    for (const auto& [rva, fn] : std::initializer_list<std::pair<uint32_t, const void*>>{
             {0x10859b0, reinterpret_cast<const void*>(&lifeTarget)}, {0x10f4b90, reinterpret_cast<const void*>(&lifeHit)},
             {0xfbb030, reinterpret_cast<const void*>(&lifeWam)}, {0x2db0240, reinterpret_cast<const void*>(&lifeDebug)},
             {0x29bd860, reinterpret_cast<const void*>(&lifeFind<true>)}, {0x29bea20, reinterpret_cast<const void*>(&lifeFind<false>)}})
        original.exe.patch_jump(rva, fn);
    const auto deactivate = original.fn<__attribute__((ms_abi)) void (*)(void*)>(0x1083d30);
    const auto detach = original.fn<__attribute__((ms_abi)) void (*)(void*)>(0x1083dc0);
    st::DodgeManager manager;
    LifecycleFixture fixture(manager, image);
    lifetime = &fixture;
    uint64_t rng = 0x3dc03d30ull;
    auto random = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return uint32_t(rng); };
    const auto beforeChecks = checks;
    for (size_t i = 0; i < 50000; ++i) {
        for (size_t off = 0; off < sizeof manager; off += 4) put(manager.b, off, random());
        for (auto& actor : fixture.actors) for (auto& v : actor) v = uint8_t(random());
        for (auto& cache : fixture.caches) for (auto& v : cache) v = uint8_t(random());
        for (auto& v : fixture.hit) v = uint8_t(random());
        for (size_t role = 0; role < 2; ++role) {
            put(fixture.actors[role].data(), 0x88, uint16_t((i + role) & 1 ? random() % 65535 + 1 : 0));
            put(fixture.caches[role].data(), 0x198, uint64_t(i & 4 ? uintptr_t(fixture.hit.data()) : 0));
        }
        put(manager.b, 0x10, uintptr_t(fixture.actors[0].data()));
        put(manager.b, 0x48, uintptr_t(fixture.caches[0].data()));
        put(manager.b, 0xa58, random() % 16);
        fixture.countMode = i % 3; fixture.changeActor = i & 8; fixture.changeFlag = i & 16;
        fixture.toggleLookup = i & 32; fixture.cacheFound = i & 64;
        for (size_t step = 0; step < 4; ++step) {
            const auto before = manager;
            const auto actors = fixture.actors;
            const auto caches = fixture.caches;
            const auto hit = fixture.hit;
            fixture.calls.clear(); fixture.clears = 0;
            (step < 2 ? deactivate : detach)(&manager);
            const auto nativeManager = manager;
            const auto nativeActors = fixture.actors;
            const auto nativeCaches = fixture.caches;
            const auto nativeHit = fixture.hit;
            const auto nativeCalls = fixture.calls;
            manager = before; fixture.actors = actors; fixture.caches = caches; fixture.hit = hit;
            fixture.calls.clear(); fixture.clears = 0;
            if (step < 2) st::DodgeManagerDeactivate(manager, fixture);
            else st::DodgeManagerDetach(manager, fixture);
            check(std::memcmp(&manager, &nativeManager, sizeof manager) == 0, "lifecycle whole manager/retained bytes");
            check(fixture.actors == nativeActors && fixture.caches == nativeCaches && fixture.hit == nativeHit,
                  "lifecycle whole Actor/cache/hit state");
            check(fixture.calls == nativeCalls, "lifecycle exact target/registry/WAM order/arguments");
        }
    }
    lifetime = nullptr;
    std::printf("Dodge lifetime: 50000 retained cases/200000 original callers/%llu checks0; controlled terminal services\n",
                static_cast<unsigned long long>(checks - beforeChecks));
}

struct MessageFixture final : st::DodgeMessageEnv {
    st::DodgeManager& manager;
    uint64_t image;
    std::array<uint8_t, 0x300> message{};
    std::array<std::array<uint8_t, 0xc0>, 2> actors{};
    std::array<uint8_t, 0x80> component{};
    std::vector<uint8_t> calls;
    uint32_t parameter = 0, resolved = 0, recipient = 0, resetCount = 0, linkActor = 0, linkPartner = 0;
    uint64_t reaction = 0;
    bool parameterFound = false, acceptFirst = false, actorFound = false, componentFound = false;
    bool native = false;
    std::array<uint64_t, 4> paths{};  //Actual native indexed/list/create/recovery calls, not case labels.
    uint32_t additions = 0;
    MessageFixture(st::DodgeManager& m, uint64_t i) : manager(m), image(i) {}
    template<class T> void record(T value) {
        const auto* b = reinterpret_cast<const uint8_t*>(&value); calls.insert(calls.end(), b, b + sizeof value);
    }
    uint32_t actorRole(const uint8_t* actor) {
        for (uint32_t i = 0; i < actors.size(); ++i) if (actor == actors[i].data()) return i;
        throw std::logic_error("message used undeclared Actor");
    }
    void actual(std::span<uint8_t> msg) { check(msg.data() == message.data() && msg.size() == message.size(), "actual message lifetime"); }
    bool Parameter(std::span<uint8_t> msg, uint32_t kind, uint32_t name, uint32_t& out) override {
        actual(msg); check(kind == 4 && name == 0xd91c3262, "native parameter arguments");
        record(uint32_t(0x3426610)); record(kind); record(name);
        message[0x138] ^= 0x51;
        if (parameterFound) out = parameter;
        return parameterFound;
    }
    uint32_t ResolveParameter(uint32_t value) override {
        check(value == parameter, "native parameter result"); record(uint32_t(0x3742d10)); record(value);
        message[0x138] ^= 0x87; return resolved;
    }
    bool AddAttacker(st::DodgeManager& self, uint32_t actor, std::span<uint8_t> msg) override {
        actual(msg); check(&self == &manager, "attacker actual manager");
        record(uint32_t(0x1085e30)); record(actor); record(get<uint32_t>(message.data(), 0x138));
        message[0x138] ^= 0x63; manager.b[0x1d90] ^= uint8_t(actor);
        return additions++ == 0 && acceptFirst;
    }
    uint8_t* FindActor(uint32_t id) override {
        record(uint32_t(0x28a8970)); record(id);
        auto& actor = actors[recipient];
        put(actor.data(), 0x88, uint16_t(get<uint16_t>(actor.data(), 0x88) ? 0 : 1));
        return actorFound ? actor.data() : nullptr;
    }
    uint8_t* FindComponent(uint8_t* list, uint32_t cls, bool indexed) override {
        check(cls == 0xad6ec60 && list == actors[recipient].data() + (indexed ? 0x80 : 0x58) &&
              indexed == bool(get<uint16_t>(actors[recipient].data(), 0x88)), "message live indexed/list lookup");
        record(uint32_t(indexed ? 0x29bd860 : 0x29bea20)); record(cls);
        if (native) ++paths[indexed ? 0 : 1];
        return componentFound ? component.data() : nullptr;
    }
    uint64_t ReactionHandle(uint8_t* object) override {
        check(object == component.data(), "message reaction component");
        record(uint32_t(0x3ef650)); record(reaction); component[0x38] ^= 0x25;
        put(manager.b, 0x10, uintptr_t(actors[recipient ^ 1].data()));
        return reaction;
    }
    uint32_t ActorId(st::DodgeManager& self) override {
        check(&self == &manager, "message owner component");
        const auto role = actorRole(reinterpret_cast<uint8_t*>(get<uint64_t>(manager.b, 0x10)));
        const auto id = get<uint32_t>(actors[role].data(), 0x68);
        record(uint32_t(0x29ba730)); record(role); record(id); return id;
    }
    void CreateComponent(uint8_t* actor, uint32_t cls, std::span<const uint8_t, 0x10> prius) override {
        check(actorRole(actor) == recipient && cls == 0xad8d420, "message retained recipient/component metadata");
        record(uint32_t(0x28a42c0)); record(recipient); record(cls);
        if (native) ++paths[2];
        calls.insert(calls.end(), prius.begin(), prius.end()); actor[0x3c] ^= 0x92;
    }
    void ResetTargets(st::DodgeManager& self) override {
        check(&self == &manager, "message target reset manager"); record(uint32_t(0x1089ba0));
        put(manager.b, 0xa58, resetCount); put(message.data(), 0x2c, linkActor); put(message.data(), 0x138, linkPartner);
    }
    void SetRecoveryMode(st::DodgeManager& self, uint8_t mode) override {
        check(&self == &manager && mode == 0, "message recovery mode");
        record(uint32_t(0x108a940)); record(mode); manager.b[0x1d97] ^= 0x2c;
        if (native) ++paths[3];
    }
};
MessageFixture* messages = nullptr;
#define MSABI __attribute__((ms_abi))
MSABI bool msgParameter(uint32_t* out, uint32_t kind, uint8_t* msg, uint32_t name) {
    return messages->Parameter({msg, messages->message.size()}, kind, name, *out);
}
MSABI uint32_t* msgResolve(void* registry, uint32_t* out, uint32_t value) {
    check(uintptr_t(registry) == messages->image + 0xa34eca0, "message native parameter registry");
    *out = messages->ResolveParameter(value); return out;
}
MSABI bool msgAttacker(void* self, uint32_t actor, uint8_t* msg) {
    return messages->AddAttacker(*static_cast<st::DodgeManager*>(self), actor, {msg, messages->message.size()});
}
MSABI void* msgActor(uint32_t* id) { return messages->FindActor(*id); }
template<bool Indexed> MSABI void* msgComponent(void* list, void* cls) {
    return messages->FindComponent(static_cast<uint8_t*>(list), uint32_t(uintptr_t(cls) - messages->image), Indexed);
}
MSABI uint64_t* msgReaction(void* component, uint64_t* out) {
    *out = messages->ReactionHandle(static_cast<uint8_t*>(component)); return out;
}
MSABI uint32_t* msgActorId(void* self, uint32_t* out) {
    *out = messages->ActorId(*static_cast<st::DodgeManager*>(self)); return out;
}
MSABI void* msgCreate(uint8_t* actor, void* cls, uint8_t* prius) {
    messages->CreateComponent(actor, uint32_t(uintptr_t(cls) - messages->image), std::span<const uint8_t, 0x10>(prius, 0x10));
    return nullptr;
}
MSABI void msgReset(void* self) { messages->ResetTargets(*static_cast<st::DodgeManager*>(self)); }
MSABI void msgRecovery(void* self, uint32_t mode) {
    check(mode == 0, "message native full recovery argument"); messages->SetRecoveryMode(*static_cast<st::DodgeManager*>(self), uint8_t(mode));
}
#undef MSABI
void originalManagerMessages() {
    auto& original = ts::Oracle::get();
    const auto image = uintptr_t(original.exe.base);
    for (const auto& [rva, fn] : std::initializer_list<std::pair<uint32_t, const void*>>{
             {0x3426610, reinterpret_cast<const void*>(&msgParameter)}, {0x3742d10, reinterpret_cast<const void*>(&msgResolve)},
             {0x1085e30, reinterpret_cast<const void*>(&msgAttacker)}, {0x28a8970, reinterpret_cast<const void*>(&msgActor)},
             {0x29bd860, reinterpret_cast<const void*>(&msgComponent<true>)}, {0x29bea20, reinterpret_cast<const void*>(&msgComponent<false>)},
             {0x3ef650, reinterpret_cast<const void*>(&msgReaction)}, {0x29ba730, reinterpret_cast<const void*>(&msgActorId)},
             {0x28a42c0, reinterpret_cast<const void*>(&msgCreate)}, {0x1089ba0, reinterpret_cast<const void*>(&msgReset)},
             {0x108a940, reinterpret_cast<const void*>(&msgRecovery)}}) original.exe.patch_jump(rva, fn);
    st::DodgeManager manager;
    MessageFixture fixture(manager, image);
    messages = &fixture;
    uint64_t rng = 0x7ee07cc07e207da0ull;
    auto random = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return uint32_t(rng); };
    const auto beforeChecks = checks;
    for (size_t i = 0; i < 50000; ++i) {
        for (size_t off = 0; off < sizeof manager; off += 4) put(manager.b, off, random());
        for (auto& actor : fixture.actors) for (auto& v : actor) v = uint8_t(random());
        for (auto& actor : fixture.actors) put(actor.data(), 0x88, uint16_t(i & 32 ? 0 : 13));
        for (auto& v : fixture.message) v = uint8_t(random());
        for (auto& v : fixture.component) v = uint8_t(random());
        put(manager.b, 0x10, uintptr_t(fixture.actors[0].data()));
        put(manager.b, 0xa58, random() % 17);
        for (size_t slot = 0; slot < 16; ++slot) {
            put(manager.b, 0x60 + slot * 0xa0, uint32_t(slot % 9 + 1));
            manager.b[0x90 + slot * 0xa0] = uint8_t(slot % 4);
            manager.b[0xe0 + slot * 0xa0] = uint8_t(slot & 1);
        }
        fixture.parameter = random(); fixture.resolved = i & 1 ? random() : 0;
        fixture.parameterFound = i & 2; fixture.acceptFirst = i & 4;
        fixture.actorFound = i & 8; fixture.componentFound = i & 16; fixture.recipient = i & 1;
        fixture.reaction = (uint64_t(random()) << 32) | random();
        fixture.linkActor = random() % 12; fixture.linkPartner = i % 3 ? random() % 12 : fixture.linkActor;
        fixture.resetCount = random() % 17;
        for (uint32_t rva : {0x1087ee0u, 0x1087cc0u, 0x1087e20u, 0x1087da0u}) {
            if (rva == 0x1087ee0) fixture.message[0x288] = uint8_t(i % 3 ? i & 0xf : 0x10);
            if (rva == 0x1087cc0) {
                put(fixture.message.data(), 0x144, uint32_t(i % 4 ? 26 : 27));
                put(fixture.message.data(), 0x138, uint32_t(i % 3 == 0 ? 0 : i % 3 == 1 ? 5 : 6));
            }
            if (rva == 0x1087da0) {
                manager.b[0x1d97] = uint8_t(i & 1 ? 0xe4 : 0x44);
                put(fixture.message.data(), 0x2c, uint32_t(i % 12));
                if ((i % 5 == 0) && get<uint32_t>(manager.b, 0xa58)) {
                    put(manager.b, 0x60, uint32_t(i % 12)); manager.b[0x90] = 2; manager.b[0xe0] |= 1;
                }
            }
            const auto pre = manager;
            const auto preMessage = fixture.message;
            const auto preActors = fixture.actors;
            const auto preComponent = fixture.component;
            fixture.calls.clear(); fixture.additions = 0;
            fixture.native = true;
            original.fn<__attribute__((ms_abi)) void (*)(void*, void*)>(rva)(&manager, fixture.message.data());
            const auto nativeManager = manager;
            const auto nativeMessage = fixture.message;
            const auto nativeActors = fixture.actors;
            const auto nativeComponent = fixture.component;
            const auto nativeCalls = fixture.calls;
            manager = pre; fixture.message = preMessage; fixture.actors = preActors; fixture.component = preComponent;
            fixture.calls.clear(); fixture.additions = 0;
            fixture.native = false;
            st::DodgeManagerMessage(manager, rva, fixture.message, fixture);
            check(std::memcmp(&manager, &nativeManager, sizeof manager) == 0, "message whole manager/target links");
            check(fixture.message == nativeMessage && fixture.actors == nativeActors && fixture.component == nativeComponent,
                  "message whole event/Actor/component state");
            check(fixture.calls == nativeCalls, "message conditional/fallback/registry/scoped argument order");
        }
    }
    fixture.calls.clear(); manager.b[0x1d97] = 0;
    const auto before = manager;
    st::DodgeManagerMessage(manager, 0x1087da0, {}, fixture);
    check(std::memcmp(&manager, &before, sizeof manager) == 0 && fixture.calls.empty(), "native no-read inactive message edge");
    rejects([&] { st::DodgeManagerMessage(manager, 0, {}, fixture); }, "unknown delegate accepted");
    rejects([&] { st::DodgeManagerMessage(manager, 0x1087ee0, {}, fixture); }, "missing native event input accepted");
    for (auto count : fixture.paths) check(count > 1000, "native message branch coverage");
    messages = nullptr;
    std::printf("Dodge delegates: 50000 retained cases/200000 original callers/%llu checks0; controlled required services\n",
                static_cast<unsigned long long>(checks - beforeChecks));
    std::printf("Dodge native delegate paths: indexed%llu/list%llu/create%llu/recovery%llu\n",
                static_cast<unsigned long long>(fixture.paths[0]), static_cast<unsigned long long>(fixture.paths[1]),
                static_cast<unsigned long long>(fixture.paths[2]), static_cast<unsigned long long>(fixture.paths[3]));
}

struct World final : msm2host::World {
    void gather(Vec3, float, std::vector<Volume>&) override {}
    bool ray(Vec3, Vec3, RayHit&) override { return false; }
    bool sweep(Vec3, Vec3, float, RayHit&) override { return false; }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { unused(); }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};
struct Hooks final : AirHooks {
    bool hunterPoint() override { return false; }
    void startSwing(const st::SwingStartData&) override { unused(); }
    bool grounded() override { return false; }
    float groundHeight() override { return 30; }
    WebZipResult webZip(uint32_t, uint32_t) override { return WebZipResult::None; }
    bool wingsuitGlide(uint32_t, const float*, uint32_t) override { return false; }
    bool pointLaunch(uint32_t) override { return false; }
    Crest ledgeCrest() override { return Crest::None; }
    bool wallRun(uint32_t) override { return false; }
    bool wallCrawl(const Vec3&) override { return false; }
    GraspResult wallGrasp(float) override { return GraspResult::None; }
    bool freeRun(const Vec3&, bool) override { return false; }
    bool perch(bool) override { return false; }
    void cameraSettle(const msm2::camera::CameraSettleDesc&) override { unused(); }
    bool ledgeGrab(uint32_t) override { return false; }
    bool meleeWindup() override { return false; }
    bool meleeHeld() override { return false; }
};

void lifecycle(const char* graph, const char* assets, const AirTuning& air, const char* buttons,
               const st::DodgeRequest& captured, const char* hero) {
    GraphSwingAnim anim(graph, assets, hero);
    msm2::assets::Archives archives(assets);
    const auto config = st::LoadDodgeConfig(archives);
    const st::DodgeTuning tuning{2, 3, 4, 15, 6};  // controlled actor traversal settings
    st::DodgeManager manager{};  // controlled oracle workspace, not a runtime-created component
    Trace trace;
    Manager managerServices(manager, config, trace);
    Actor actor(manager, config, trace);
    Base base(manager, managerServices, trace);
    st::FallGlobals baseGlobals{0, 0, 0, .01f, {}};
    Jump jump(config, tuning, trace);
    AirDodgeBinding binding{manager, config, tuning, managerServices, managerServices, jump, jump, actor, actor, {base, baseGlobals},
                           actor, actor, air.pointLaunchJump, get<uint32_t>(captured.jump, 0),
                           [](const AirFrame& f) { st::TransitionJumpWorld w{}; w.frameTime = uint32_t(f.now);
                             w.moverDt = f.dt; w.moverF6e0 = 30; w.stickMin = .1f; return w; }, [] { return false; }};
    const st::FallMomentumConfig momentum{};
    const TrickTuning trick{};
    uint32_t vars[64]{};
    vars[0] = 0x2236b6d6;  // captured kIndexOne, read by JumpOnEnter's +0x6db5aa73 tag
    AirDriver driver(air, 24, momentum, trick, anim, anim, vars);
    alignas(16) uint8_t mover[0x780]{};
    std::memcpy(mover, air.mover, sizeof air.mover);
    put(mover, 0x6dc, -1.0f);
    put(mover, 0x6e0, 30.0f);
    msm2::tracker::Tracker tracker{};
    tracker.fallMode = -1;
    Tracker trackerHost;
    msm2::tracker::MomentumConfig momentumConfig{};
    msm2::abilitylock::Lock lock{};
    HostTmInput input(buttons);
    input.frame({}, input.startTime() + 1, 1.0 / 30);
    Input inputHost;
    HostAimManager aimManager;  // inactive: aim type 0
    HostAim aim(anim, aimManager, [] { return 0u; });
    msm2::camera::CameraTargetBlender blender{};
    uint8_t swingConfig[0x10a0]{};
    HostSurfaces surfaces;
    HostStickLock stickLock;
    Camera camera;
    Lines lines(trace);
    World world;
    msm2::zip::WebZipManager zip{};
    zip.reset = zip.reset_b = -1;
    msm2::mover::MoverLifts lifts = msm2::mover::InitialLifts();
    AirFrame f{};
    f.lifts = &lifts;
    f.now = 100; f.dt = 1.0f / 30; f.inputDt = 1.0 / 30; f.xf = camera.matrix(); f.camera = camera.matrix();
    f.vel = {0, 1, 12}; f.camForward = f.stickDir = {0, 0, 1};
    f.mover = mover; f.tracker = &tracker; f.trackerHost = &trackerHost; f.momentum = &momentumConfig;
    f.lock = &lock; f.input = &input; f.world = &world; f.platform = &surfaces; f.camTarget = &camera;
    f.lines = &lines; f.stickLock = &stickLock; f.zipManager = &zip;
    f.aim = &aim; f.inputHost = &inputHost; f.blender = &blender; f.swingCfg = swingConfig;
    rejects([&] { driver.enterDodge(captured, f); }, "unbound Dodge entered");
    check(trace.calls.empty(), "unbound entry changed services");
    f.dodge = &binding;
    auto refresh = std::move(binding.world);
    binding.world = {};
    rejects([&] { driver.enterDodge(captured, f); }, "partial binding entered");
    check(trace.calls.empty(), "partial entry changed services");
    binding.world = std::move(refresh);
    driver.enterDodge(captured, f);
    check(driver.dodging() && driver.type() == 0x2c, "Dodge type/state");
    check(std::memcmp(driver.image() + 0x3a0, reinterpret_cast<const uint8_t*>(&captured) + 0xa4, 0x20) == 0,
          "captured request tail");
    check(get<Vec3>(driver.image(), 0x3c0).x == 0 && get<uint8_t>(driver.image(), 0x3cd) == 1,
          "Dodge native initial velocity/stage");
    check(zip.c4c == 1 && tracker.fallMode == 0, "Dodge zip/tracker entry");
    check(trace.at("start") < trace.at("damage") && trace.at("damage") < trace.at("enterSound"), "native entry order");
    check(trace.count("start") == 1 && trace.count("ignore") == 1, "native entry count");
    check(trace.at("baseEvent") < trace.at("stats") && trace.at("stats") < trace.at("start") &&
          trace.at("start") < trace.at("baseCamera") && trace.at("baseCamera") < trace.at("subscribe") &&
          trace.at("subscribe") < trace.at("damage"), "base Actor/derived start/camera/subscription order");
    check(trace.at("baseCache") < trace.at("activateSubscribe") && trace.at("activateSubscribe") < trace.at("baseMacroSet") &&
          trace.at("baseMacroSet") < trace.at("baseEvent"), "native base activation order");
    check(get<uint32_t>(base.event, 0x138) == 0x2c && get<uint32_t>(base.event, 0x13c) == captured.jump[0x92] &&
          (get<uint64_t>(base.event, 8) & 0x600) == 0x600 && get<uint64_t>(base.event, 0x18) == 0x600,
          "base native event payload");
    check(base.graphFlags == 5, "borrowed native graph flags preserved");
    check(anim.heroGraph().Current(0) && anim.heroGraph().Current(0)->cls->hash() == 0xbf687ec9, "native Dodge graph class");
    rejects([&] { driver.reset(); }, "active Dodge reset without native exit");
    anim.frameStart(f.dt);
    f.now += f.dt;
    const auto motion = driver.motion(f);
    check(std::isfinite(motion.disp.x) && std::isfinite(motion.disp.y) && std::isfinite(motion.disp.z), "Dodge displacement");
    check(trace.count("hint") && trace.count("push") && trace.count("clamp"), "native Dodge motion providers");
    check(anim.heroGraph().Current(0)->rate == 1, "Dodge rate override");
    if (std::string(hero) == "peter") {  // the GTA clip adapter (peter_clips.tsv) has Peter's bake only
        // TraversalDodge's 0x28ce990 set kDirection; Dodge_Air's group resolved by it is the baked variant played.
        constexpr uint32_t kDirection = 0x04548da6;
        const uint32_t direction = anim.hero().Tag(kDirection);
        const auto* in = anim.hero().Current(0);
        uint32_t group;
        std::memcpy(&group, in->blob.data() + 0x2c, 4);  // Dodge_Air's root clip node names Air_Dodge_Group
        const auto* clip = anim.hero().NodeClip(*in, 0);
        check(direction != 0 && clip, "Dodge kDirection tag and resolved clip");
        // The entry with that value, else the group's default (the captured request's +0xa4 bit 5 sets 0xfc9d388b,
        // which no entry names).
        const msm2::animgraph::ClipDef& g = anim.hero().data().clips.at(group);
        auto entry = g.group.begin() + std::min<size_t>(g.defaultEntry, g.group.size() - 1);
        for (auto e = g.group.begin(); e != g.group.end(); ++e)
            if (std::find(e->tags.begin(), e->tags.end(), std::pair<uint32_t, uint32_t>{kDirection, direction}) !=
                e->tags.end())
                entry = e;
        check(std::find(entry->variants.begin(), entry->variants.end(), clip->key) != entry->variants.end(),
              "Dodge clip of the kDirection entry");
        const auto& picks = anim.bakedPicks(0xbf687ec9, anim.current().variant);
        check(picks.size() == 1 && picks[0] == std::pair<uint32_t, uint32_t>{group, clip->key},
              "Dodge plays the baked variant of the graph's clip");
        std::printf("%s: Dodge_Air kDirection %08x plays clip %08x (%s)\n", hero, direction, clip->key,
                    anim.current().clips[0].c_str());
    }
    check(get<uint8_t>(driver.image(), 0x3cc) == 1, "Dodge facing updated once");
    auto normal = driver.jumpTemplate(kJumpSwing);
    normal.f80 = 0;  // controlled eligible Jump; the snapshot's request may retain a transition hold.
    driver.enterJumpData(kJumpSwing, normal, f);
    check(!driver.dodging() && get<uint32_t>(manager.b, 0x1d30) == 0, "native Dodge exit retained state");
    check(trace.count("baseEvent") == 1 && trace.count("stats") == 1 && trace.count("baseCamera") == 1,
          "ordinary Jump did not use Dodge base services");
    check(base.graphFlags == 0x105 && trace.count("baseMacroClear") == 1, "native base exit graph/macro services");
    check(trace.at("hintClear") < trace.at("baseExit") && trace.at("baseExit") < trace.at("release") &&
          trace.at("baseExit") < trace.at("continue") && trace.at("continue") < trace.at("release") &&
          trace.at("release") < trace.at("macroClear") &&
          trace.at("unignore") < trace.at("channel0") && trace.at("channel1") < trace.at("exitSound"), "native exit order");
    check(trace.count("release") == 1 && trace.count("continue") == 1, "native exit exactly once");
    // New requests must pass1105420/1106930; the original arguments and actual manager eligibility remain required.
    driver.tm().f802 |= 4;
    driver.tm().cam = f.camera;
    driver.tm().facing = driver.tm().dodgeInput = {0, 0, 1};
    // The mover velocity and the horizontal stick direction vf12 0x1102720 and 0x113d250 write before the states.
    driver.tm().heroVel = f.vel;
    driver.tm().camDir = f.stickDir;
    Hooks hooks;
    trace.calls.clear();
    check(get<float>(manager.b, 0x1cf4) > 0, "native cooldown retained after exit");
    driver.check(f, hooks);
    check(!driver.dodging() && trace.count("request") == 0 && trace.count("consume") == 0,
          "native live manager cooldown eligibility");
    put(manager.b, 0x1cf4, 0.0f);  // controlled elapsed cooldown input, no runtime state patch
    driver.check(f, hooks);
    check(driver.dodging() && trace.count("request") == 1 && trace.count("consume") == 1,
          "native Jump transition route");
    check(zip.c4c == 2 && zip.lockout >= .6f, "retained rezip counter");
    driver.enterJumpData(kJumpSwing, normal, f);
    driver.reset();
    std::printf("%s: captured request + native transition/motion/ordered lifecycle checks PASS\n", hero);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 6) return 2;
    ts::set_game_mxcsr();
    try {
        auto rec = ts::Recording::load(argv[5], {"SSM_RequestState"});
        st::DodgeRequest captured{};
        size_t found = 0;
        for (const auto& c : rec.calls("SSM_RequestState")) {
            if (c.pre_dump("ret").size() != 8 || ts::at<uint64_t>(c.pre_dump("ret"), 0) != rec.image_base + 0x1107046) continue;
            check(c.pre_dump("data").size() >= sizeof captured, "captured c4 request incomplete");
            std::memcpy(&captured, c.pre_dump("data").data(), sizeof captured);
            ++found;
        }
        check(found == 1 && captured.jump[4] == 0xc4 && captured.jump[0x91] == 0x2c, "native request source");
        const auto air = loadAirTuning(argv[3]);
        for (const char* hero : {"peter", "miles"}) lifecycle(argv[1], argv[2], *air, argv[4], captured, hero);
        originalBaseExit(argv[2]);
        originalManagerConstructor();
        originalManagerInitialize();
        originalManagerLifetime();
        originalManagerMessages();
        std::printf("dodge_binding: %llu checks, 0 failures; controlled terminal services, no live Actor claim\n",
                    static_cast<unsigned long long>(checks));
    } catch (const std::exception& e) { std::fprintf(stderr, "dodge_binding: %s\n", e.what()); return 1; }
}
