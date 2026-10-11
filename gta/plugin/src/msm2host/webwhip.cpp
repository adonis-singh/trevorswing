// HeroStateWebYankAndThrow (kind 0x13) on the host (webwhip.h).
#include "webwhip.h"

#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

#include "coords.h"
#include "msm2/animgraph.h"
#include "msm2/state_web_yank.h"
#include "msm2/state_web_yank_and_throw.h"
#include "msm2/state_web_yank_and_throw_local.h"
#include "msm2/state_web_yank_and_throw_phase.h"
#include "msm2/state_web_yank_and_throw_proc.h"
#include "msm2/state_web_yank_base_enter.h"
#include "msm2/state_web_yank_local_base.h"
#include "msm2/state_web_yank_null_envs.h"
#include "msm2/state_web_yank_virtuals.h"
#include "webwhip_globals.h"

namespace msm2::state {
// The message under construction (0x3133b60 buffer + class pointer): the Local's batches fill it, nothing sends it on the host.
struct AtMsg {
    uint8_t b[0x440];
};
}  // namespace msm2::state

namespace msm2host {

namespace st = msm2::state;

namespace {

template <class T> T ld(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
void put64(uint8_t* b, size_t off, const void* p) {
    const uint64_t v = reinterpret_cast<uint64_t>(p);
    std::memcpy(b + off, &v, 8);
}

constexpr uint32_t kHeroId = 1;  // the hero's entity id in the state's words (a GTA ped's is its handle)
// Component classes of the ped (the ClassInfo RVAs the ports ask FindComp for).
constexpr uint32_t kHitReactClass = 0xadf08f0, kMeleeClass = 0xae90a30, kWamClass = 0xb21e790, kProcClass = 0xb240010, kBaseClass = 0xb2404b0;
// STAND-IN (webwhip.h): the clips' lengths (s). MSM2's come from the clip data, which is not baked: the throw clip's is the takes' phase 4 (116 .. 119 frames
// of 1/30 s in dev/whip-4); the yank clip runs until the state's own yank duration (+0x344) ends the phase.
constexpr float kThrowClipLength = 3.9f, kYankClipLength = 0.5f, kIntroClipLength = 0.4f;
constexpr uint32_t kYankClasses[] = {0x58ca5330, 0x39908058}, kThrowClasses[] = {0x1987511d, 0x5f20b9f2, 0x49b364aa};
constexpr uint32_t kStanceDefault = 0x28320e0e;  // the ground stance's hash (HeroStateWebYankAndThrow's data +0x64 default)

// An actor record the ports read: +0 the object (the matrix), +8 / +0xc the id's parts (the hero's and the ped's).
struct ActorRec {
    alignas(8) uint8_t rec[0x90]{};
    alignas(8) uint8_t object[0x90]{};
    void set(uint32_t id, const Mat4& m) {
        std::memcpy(object, &m, sizeof m);
        const float one = 1.0f;
        put(object, 0x70, one), put(object, 0x74, one), put(object, 0x78, one);
        const uint8_t* o = object;
        std::memcpy(rec, &o, 8);
        put<uint16_t>(rec, 8, uint16_t(id >> 20 & 0x7ff));
        put<uint32_t>(rec, 0xc, id & 0xfffff);
    }
};

}  // namespace

struct HostWebWhip::Impl {
    st::AndThrowProc p{};
    st::AndThrowLocal l{};
    uint8_t data[0xb4]{};
    const WebWhipFrame* f = nullptr;
    bool active = false, requested = false, armed = false, taken = false;
    int ped = 0;
    double entered = 0;
    Trace tr;
    std::vector<uint32_t> pending;
    // STAND-IN graph: the clock of the clip last requested.
    uint32_t clipClass = 0;
    float clipT = 0, clipRate = 1.0f, clipLen = 1.0f;
    std::map<uint32_t, std::vector<uint8_t>> clips;
    Vec3 pedPos{}, heroPos{};
    // The objects the state reaches through its cache, the ped and the lines: blocks the ports read and write (zero unless named).
    alignas(16) uint8_t cache[0x330]{}, graphRec[0x100]{}, swingObj[0x100]{}, mgrRec[0x100]{}, mi[0x300]{}, wamT[0x200]{}, hitReact[0x100]{}, heroConfig[0x1000]{};
    alignas(16) uint8_t lineObj[4][0x100]{}, posted[0x200]{}, scratch[0x200]{}, zero16[0x10]{}, wamUser[4][0x200]{};
    ActorRec hero, target;
    st::AtMsg msg{};
    std::map<uint32_t, uint8_t*> handles;
    uint32_t nextHandle = 1;

    st::AtGlobals gAt = whipg::MakeAtGlobals();
    st::AtProcGlobals gProc = whipg::MakeAtProcGlobals();
    st::AtRunGlobals gRun = whipg::MakeAtRunGlobals();
    st::AtPhaseGlobals gPhase = whipg::MakeAtPhaseGlobals();
    st::WybGlobals gWyb = whipg::MakeWybGlobals();
    st::WyvGlobals gWyv = whipg::MakeWyvGlobals();

    uint32_t pedId() const { return uint32_t(ped); }
    float now() const { return float(f->now); }
    st::TransitionWindow& window() { return *reinterpret_cast<st::TransitionWindow*>(l.b + 0x344); }
    const uint8_t* entityRec(uint32_t id) const {
        if (id == kHeroId) return hero.rec;
        if (ped != 0 && id == pedId()) return target.rec;
        return nullptr;
    }
    const uint8_t* findComp(const uint8_t* actor, uint32_t cls) {
        if (actor == hero.rec) return (cls == kProcClass || cls == kBaseClass) ? p.b : nullptr;  // no perk components: the default clips (AtPerkClips)
        if (actor != target.rec) return nullptr;
        if (cls == kMeleeClass) return armed ? mi : nullptr;
        if (cls == kHitReactClass) return armed ? hitReact : nullptr;
        if (cls == kWamClass) return wamT;
        return nullptr;
    }
    void frameIn(const WebWhipFrame& fr) {
        f = &fr;
        heroPos = row(fr.hero, 3);
        hero.set(kHeroId, fr.hero);
        if (ped) {
            const Mat4 pm = fr.world->pedMatrix(ped);
            pedPos = row(pm, 3);
            target.set(pedId(), pm);
            std::memcpy(wamT + 0xd0, &pedPos, 12);
        }
    }
    uint8_t* clipFor(uint32_t cls) {
        auto& c = clips[cls];
        if (c.empty()) {
            c.assign(0x420, 0);
            float len = kIntroClipLength;
            for (uint32_t k : kYankClasses) len = k == cls ? kYankClipLength : len;
            for (uint32_t k : kThrowClasses) len = k == cls ? kThrowClipLength : len;
            put<float>(c.data(), 0x400, len), put<float>(c.data(), 0x3f0, 1.0f), put<float>(c.data(), 0x3f4, 1.0f), put<float>(c.data(), 0x404, len);
        }
        return c.data();
    }
    uint32_t request(uint32_t cls, float rate) {
        clipClass = cls, clipT = 0, clipLen = ld<float>(clipFor(cls), 0x400), clipRate = rate < 0.0f ? 1.0f : rate;
        if (f->graph) {
            const uint32_t h = f->graph->Request(cls, -1.0f);
            if (h != msm2::animgraph::kMissingClassHandle)  // the clip is baked: its duration is the length
                if (const auto* in = f->graph->ByHandle(h)) clipLen = in->duration;
        }
        tr.classes.push_back(cls);
        pending.push_back(cls);
        return cls;
    }
    // The weapon leaves the ped's hand: it flies to the hero in the yank's time, spinning (STAND-IN for MSM2's WeaponDropHelper / BotStateWebYankAndThrow).
    void takeWeapon(float duration) {
        if (taken) return;
        taken = true;
        tr.weaponFrame = tr.frames;
        const Vec3 to{heroPos.x, heroPos.y + 1.2f, heroPos.z}, from{pedPos.x, pedPos.y + 1.0f, pedPos.z};
        const float t = duration > 0.1f ? duration : 0.1f;
        const Vec3 v{(to.x - from.x) / t, (to.y - from.y) / t + 4.9f * t, (to.z - from.z) / t};
        f->world->disarmPed(ped, v, {0.0f, 25.0f, 0.0f});
    }
    uint8_t* newLine() {
        uint8_t* b = lineObj[nextHandle % 4];
        std::memset(b, 0, 0x100);
        put<uint32_t>(b, 0x1c, nextHandle);
        put<uint32_t>(b, 0xb8, 1);
        handles[nextHandle++] = b;
        return b;
    }
};

namespace {

using Impl = HostWebWhip::Impl;

// Stand-in numbers of the clips' configs (the clip config 0xa166aa82: the throw's release time, 0x654cd1bc, the range 0x96121a0b, the event times): fitted, not read.
float configValue(uint32_t hash) {
    switch (hash) {
        case 0xa166aa82: return 0.9f;   // when the hero lets go of the weapon
        case 0x654cd1bc: return 0.25f;
        default: return -1.0f;
    }
}

struct PhaseEnv;
struct VirtEnv;

// ---- the engine calls of the yank base's OnEnter (st::WybEnv)
struct BaseEnterEnv final : st::NullBaseEnterEnv {
    Impl& o;
    explicit BaseEnterEnv(Impl& i) : o(i) {}
    void StateOnEnter(st::AndThrowProc& p, const uint8_t*) override { p.b[0x25] = 1; }
    void LocCopy(uint8_t* dst, const uint8_t* src) override { std::memcpy(dst, src, 0x40); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* Transform(const uint8_t* e) override { return e == o.hero.rec ? o.hero.object : e == o.target.rec ? o.target.object : nullptr; }
    Vec3 ActorPosition(st::AndThrowProc&) override { return o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowProc&) override { return o.hero.object; }
    void LineList(st::WybLineList& out) override { out = {}; }
    uint32_t HeroId(st::AndThrowProc&) override { return kHeroId; }
};

// ---- the Local base (st::WylEnv)
struct LocalBaseEnv final : st::NullLocalBaseEnv {
    Impl& o;
    explicit LocalBaseEnv(Impl& i) : o(i) {}
    void InitDriver(st::AndThrowLocal& l) override { put<float>(l.b, 0x18, 1.0f); }
    uint64_t MessageClass(const char*) override { return 1; }
    void DriverEnter(st::AndThrowLocal& l, const uint8_t*) override { l.b[0x25] = 1; }
    void LocCopy(uint8_t* dst, const uint8_t* src) override { std::memcpy(dst, src, 0x40); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* Transform(const uint8_t* e) override { return e == o.hero.rec ? o.hero.object : e == o.target.rec ? o.target.object : nullptr; }
    Vec3 ActorPosition(st::AndThrowLocal&) override { return o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowLocal&) override { return o.hero.object; }
    // STAND-IN: the hero's WAM user (HeroWAMUser) objects the Local sets bits on: plain blocks.
    uint8_t* WamObj208() override { return o.wamUser[0]; }
    uint8_t* Obj188() override { return o.wamUser[1]; }
    uint8_t* Obj160() override { return o.wamUser[2]; }
    uint8_t* Obj1b8() override { return o.wamUser[3]; }
    void DriverExit(st::AndThrowLocal& l) override { l.b[0x25] = 0; }
    uint32_t HeroId(st::AndThrowLocal&) override { return kHeroId; }
};

// ---- the line event hit test and the yank duration (st::WyvEnv)
struct VirtEnv final : st::NullVirtualsEnv {
    Impl& o;
    explicit VirtEnv(Impl& i) : o(i) {}
    uint32_t HeroId(st::AndThrowProc&) override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    Vec3 ActorPosition(st::AndThrowProc&) override { return o.heroPos; }
    Vec3 EntityPosition(const uint8_t* e) override { return e == o.target.rec ? o.pedPos : o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowProc&) override { return o.hero.object; }
    const uint8_t* HeroConfig(st::AndThrowProc&) override { return o.heroConfig; }
    uint8_t LocQuery(size_t, uint8_t) override { return 1; }
    uint32_t LocHandle(size_t, uint8_t) override { return o.pedId(); }
    Vec3 LocPosition(st::AndThrowProc&, size_t, const Vec3&) override { return o.pedPos; }
    void ClipTimes(st::AndThrowProc&, const uint8_t*, float* a, float* b) override { *a = -1.0f, *b = -1.0f; }
    void Call11609d0(st::AndThrowProc&, const uint8_t*, float* a, float* b) override { *a = -1.0f, *b = -1.0f; }
    float ConfigRange(st::AndThrowProc&, const uint8_t*, uint32_t hash) override { return configValue(hash); }
    float ConfigValue(st::AndThrowProc&, uint32_t hash) override { return configValue(hash); }
    float Angle(const Vec3& a, const Vec3& b) override {
        const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
        if (!(la > 0.0f && lb > 0.0f)) return 0.0f;
        const float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb);
        return std::acos(c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c);
    }
    bool MiReady(const uint8_t*) override { return o.armed; }
    void MiStart(const uint8_t*, uint32_t, float dur, uint32_t) override { o.takeWeapon(dur); }
    uint8_t* AddComponent(const uint8_t*, uint32_t, const uint32_t*, int) override { return o.scratch; }
    uint8_t* EventBegin() override { return o.scratch; }
    uint8_t* PostMsg(const st::AtPost&) override {
        std::memset(o.posted, 0, sizeof o.posted);
        return o.posted;
    }
    void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
};

// ---- the processor's and the Local's environments
template <class Base> struct Common : Base {
    Impl& o;
    explicit Common(Impl& i) : o(i) {}
    uint32_t HeroId() override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* HeroConfig() override { return o.heroConfig; }
    uint8_t* Graph() override { return o.graphRec; }
    uint8_t* PostMessage(uint32_t, uint32_t) override {
        std::memset(o.posted, 0, sizeof o.posted);
        return o.posted;
    }
    bool HasMover() override { return true; }
    void MoverClearBits(uint32_t keep) override { o.f->hooks->moverAnd(keep); }
    uint64_t MessageClass(const char*) override { return 1; }
    void ReleaseHandle(size_t off) override { put<uint32_t>(o.p.b, off, 0); }
    void LocalBaseInit() override;
    void BaseExit(uint64_t) override;
    void Init420(uint8_t* obj) override { std::memset(obj, 0, 0x18); }
    // STAND-IN: the hero leaves the state when the throw clip is over (MSM2: the clip's AllowHeroTransition events).
    bool Transitions() override {
        if (o.clipT < o.clipLen) return false;
        st::TransitionWindowClip clip{0.0f, -1.0f, -1.0f, 0.0f, o.clipLen, {}};
        st::TransitionWindowFill(o.window(), &clip, false);
        return o.f->hooks->groundWindow(o.window(), 0xffffffff);
    }
};

struct PhaseEnv final : st::NullPhaseEnv {
    Impl& o;
    explicit PhaseEnv(Impl& i) : o(i) {}
    uint32_t HeroId() override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* HeroConfig() override { return o.heroConfig; }
    uint8_t* Graph() override { return o.graphRec; }
    float StateClock(const uint8_t*) override { return o.now(); }
    Vec3 SelfPosition() override { return o.heroPos; }
    Vec3 EntityPosition(const uint8_t* e) override { return e == o.target.rec ? o.pedPos : o.heroPos; }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    float GraphTime(uint32_t) override { return o.clipT; }
    float GraphRate(uint32_t) override { return o.clipRate; }
    float GraphLength(uint32_t) override { return o.clipLen; }
    const uint8_t* GraphClip(uint32_t cls) override { return o.clipFor(cls); }
    void GraphSetRate(float rate, uint8_t) override { o.clipRate = rate; }
    void GraphSetTime(float t, uint32_t) override { o.clipT = t; }
    bool GraphReady() override { return true; }
    uint32_t GraphRequest(uint32_t cls, float rate) override { return o.request(cls, rate); }
    uint32_t GraphHandle() override { return o.clipClass; }
    uint8_t* ClipLookup(uint32_t handle) override { return o.clipFor(handle); }
    float ConfigRange(const uint8_t*, uint32_t hash) override { return configValue(hash); }
    float ConfigValue(uint32_t hash) override { return configValue(hash); }
    void Call11609d0(const uint8_t*, float* a, float* b) override { *a = -1.0f, *b = -1.0f; }
    float TimeInPhase(uint32_t) override { return o.clipT; }
    float TimeInState() override { return float(o.f->now - o.entered); }
    bool Pressed(uint32_t, float, uint8_t) override { return o.f->hooks->whipButtonDown(); }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    uint8_t* PostMsg(const st::AtPost&) override {
        std::memset(o.posted, 0, sizeof o.posted);
        return o.posted;
    }
    bool HasPose() override { return false; }
    void Lines12a7180() override;
    uint8_t* Cache228() override { return nullptr; }
    const uint8_t* Call37030(const uint8_t*) override { return o.zero16; }
    uint8_t* AddLineMgr(size_t, uint8_t) override { return o.newLine(); }
    uint8_t* AddIntroMgr() override { return o.newLine(); }
    void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
    float LineProgress(const void*) override { return 1.0f; }
    // The instance's virtuals (the object's vtable): bound to the ports.
    bool SelfVf30(st::AndThrowProc&) override { return false; }
    uint32_t SelfVfB8(st::AndThrowProc& p, uint8_t v) override;
    void SelfVfC0(st::AndThrowProc& p, const uint8_t* clip) override;
    void SelfVfC8(st::AndThrowProc& p, uint32_t v) override;
    bool SelfVfE0(st::AndThrowProc&, const uint8_t* x) override { return st::WebYankBaseVfE0(x); }
    void SelfVfE8(st::AndThrowProc& p) override { st::WebYankBaseVfE8(p, *this); }
    bool SelfVfF8(st::AndThrowProc& p, uint32_t i) override;
    void SelfVf100(st::AndThrowProc& p, uint8_t a, uint8_t) override { st::WebYankBaseVf100(p, a, *this); }
    void SelfVf120(st::AndThrowProc& p) override { st::AtEnd(p, o.gPhase, *this); }
    void SelfVf138(st::AndThrowProc& p) override { st::WebYankBaseVf138(p, *this); }
    void SelfVf140(st::AndThrowProc& p, uint32_t i, uint8_t v) override;
    void SelfVf148(st::AndThrowProc& p, uint32_t i, uint8_t v) override;
    void SelfVf150(st::AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b) override;
    void SelfVf158(st::AndThrowProc& p, const uint8_t* line) override;
};

struct ProcEnv final : Common<st::NullProcEnv> {
    explicit ProcEnv(Impl& i) : Common<st::NullProcEnv>(i) {}
    void BaseInit() override { st::WebYankBaseInit(o.p, *this); }
    void BaseVf21() override { st::WebYankBaseLook(o.p, o.gProc, *this); }
    void BaseEnter(const uint8_t* data) override;
    void LocSetAttached(uint8_t) override {}
    uint32_t LocId1160180() override { return o.pedId(); }
    uint32_t LocEntity() override { return o.pedId(); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    void MoverSetBits(uint32_t bits) override { o.f->hooks->moverOr(bits); }
    void SelfVfA8() override { st::AtPerkClips(o.p, *this); }
    void SelfVfB0() override { st::AtEntryTail(o.p, *this); }
    uint8_t* LineEvent(size_t off) override {
        auto it = o.handles.find(ld<uint32_t>(o.p.b, off));
        return it == o.handles.end() ? nullptr : it->second;
    }
    uint8_t LineEventQuery(uint8_t*, uint8_t) override { return 1; }
    void Call12a76f0() override { st::WebYankEntryMessage(o.p, *this); }
    void Call12a6fe0() override { st::WebYankEntryLines(o.p, *this); }
    void TailVf110() override;
    void TailVf118() override;
    void Tail129aa50() override;
    uint32_t HandleId(const uint8_t* h) override { return ld<uint32_t>(h, 0); }
    float GraphTime() override { return o.clipT; }
    float GraphRate() override { return o.clipRate; }
    bool ButtonDown(uint32_t) override { return o.f->hooks->whipButtonDown(); }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    void SelfVfD0(st::AndThrowProc& p, float dt) override;
    void SelfVfD8(st::AndThrowProc& p, float) override;
    void SelfVfF0(st::AndThrowProc& p) override;
    void SelfVf108(st::AndThrowProc& p) override;
    void InitProcessor() override { put<float>(o.p.b, 0x18, 1.0f); }
    void ExitBase() override { o.p.b[0x25] = 0; }
    void SelfVf138() override;
    bool HasObj1f8() override { return false; }
    void SelfVf148(uint32_t i, uint8_t v) override;
    void SelfVf158(const void* line) override;
    uint8_t* PostBaseMessage(uint32_t, uint32_t) override {
        std::memset(o.posted, 0, sizeof o.posted);
        return o.posted;
    }
    bool HandleResolves(uint32_t h) override { return o.handles.count(h) != 0; }
    const void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
};

struct RunEnv final : Common<st::NullRunEnv> {
    explicit RunEnv(Impl& i) : Common<st::NullRunEnv>(i) {}
    float StateClock(const uint8_t*) override { return o.now(); }
    const float* ActorMatrix() override { return reinterpret_cast<const float*>(o.hero.object); }
    Vec3 ActorPosition(st::AndThrowLocal&) override { return o.heroPos; }
    st::AtMsg* MsgNew(uint64_t) override {
        std::memset(&o.msg, 0, sizeof o.msg);
        return &o.msg;
    }
    float TimeInState(st::AndThrowLocal&) override { return float(o.f->now - o.entered); }
    void SelfVfB0(st::AndThrowLocal& l, float dt, st::AtMsg* m) override { st::AtlUpdate(l, dt, m, o.gRun, *this); }
    void LocalBaseEnter(st::AndThrowLocal& l, const uint8_t* data) override;
    uint32_t LocId1160180(st::AndThrowLocal&) override { return o.pedId(); }
    uint32_t LocEntity(st::AndThrowLocal&) override { return o.pedId(); }
    void LocalBaseExit(st::AndThrowLocal& l) override;
    const uint8_t* Processor(st::AndThrowLocal&) override { return o.p.b; }
    void ReleaseLocalHandle(size_t off) override { put<uint32_t>(o.l.b, off, 0); }
    Vec3 ComponentPosition(const uint8_t*) override { return o.pedPos; }
    float GraphTime() override { return o.clipT; }
    float GraphRate() override { return o.clipRate; }
    // STAND-IN: the clip has no root motion here (the graph is a clock).
    st::AtGraphMotion GraphMotion() override {
        st::AtGraphMotion m{};
        m.rot = {0.0f, 0.0f, 0.0f, 1.0f};
        return m;
    }
    void MoveActor(const Vec3& v) override { o.f->hooks->move(v); }
    Vec3 Cushion(const uint8_t*, const Vec3& in, float, const Vec3&) override { return in; }
    Vec3 PlatformPos(const uint8_t*, const Vec3& pos, const Vec3&) override { return pos; }
};

// ---- bodies that need the other environments
void PhaseEnv::Lines12a7180() {
    ProcEnv pe(o);
    st::WebYankBaseLines(o.p, pe);
}
uint32_t PhaseEnv::SelfVfB8(st::AndThrowProc& p, uint8_t v) {
    VirtEnv ve(o);
    return st::WebYankBaseVfB8(p, v, o.gWyv, ve);
}
void PhaseEnv::SelfVfC0(st::AndThrowProc& p, const uint8_t* clip) {
    VirtEnv ve(o);
    st::WebYankBaseVfC0(p, clip, o.gWyv, ve);
}
void PhaseEnv::SelfVfC8(st::AndThrowProc& p, uint32_t) {
    VirtEnv ve(o);
    st::AtVfC8(p, nullptr, o.gWyv, ve);
}
bool PhaseEnv::SelfVfF8(st::AndThrowProc& p, uint32_t i) {
    VirtEnv ve(o);
    return st::AtVfF8(p, i, o.gWyv, ve);
}
void PhaseEnv::SelfVf140(st::AndThrowProc& p, uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::WebYankBaseVf140(p, i, v, ve);
}
void PhaseEnv::SelfVf148(st::AndThrowProc& p, uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::AtVf148(p, i, v, ve);
}
void PhaseEnv::SelfVf150(st::AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b) {
    VirtEnv ve(o);
    st::WebYankBaseVf150(p, i, a, b, ve);
}
void PhaseEnv::SelfVf158(st::AndThrowProc& p, const uint8_t* line) {
    VirtEnv ve(o);
    st::AtVf158(p, line, ve);
}
void ProcEnv::BaseEnter(const uint8_t* data) {
    BaseEnterEnv be(o);
    st::WebYankBaseOnEnter(o.p, data, o.gWyb, be);
}
void ProcEnv::TailVf110() {
    PhaseEnv pe(o);
    st::AtResetPhase(o.p, o.gPhase, pe);
}
void ProcEnv::TailVf118() {
    PhaseEnv pe(o);
    st::AtBeginYank(o.p, o.gPhase, pe);
}
void ProcEnv::Tail129aa50() {
    PhaseEnv pe(o);
    st::AtStartIntro(o.p, o.gPhase, pe);
}
void ProcEnv::SelfVfD0(st::AndThrowProc& p, float dt) {
    PhaseEnv pe(o);
    st::AtPhaseStep(p, dt, o.gPhase, pe);
}
void ProcEnv::SelfVfD8(st::AndThrowProc& p, float) {
    PhaseEnv pe(o);
    st::WebYankBaseVfD8(p, pe);
}
void ProcEnv::SelfVfF0(st::AndThrowProc& p) {
    PhaseEnv pe(o);
    st::WebYankBaseVfF0(p, o.gPhase, pe);
}
void ProcEnv::SelfVf108(st::AndThrowProc& p) {
    PhaseEnv pe(o);
    st::WebYankBaseVf108(p, o.gPhase, pe);
}
void ProcEnv::SelfVf138() {
    PhaseEnv pe(o);
    st::WebYankBaseVf138(o.p, pe);
}
void ProcEnv::SelfVf148(uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::AtVf148(o.p, i, v, ve);
}
void ProcEnv::SelfVf158(const void* line) {
    VirtEnv ve(o);
    st::AtVf158(o.p, static_cast<const uint8_t*>(line), ve);
}
template <class Base> void Common<Base>::LocalBaseInit() {
    LocalBaseEnv le(o);
    st::WylInit(o.l, le);
}
template <class Base> void Common<Base>::BaseExit(uint64_t) {
    ProcEnv pe(o);
    st::WebYankBaseExit(o.p, pe);
}
void RunEnv::LocalBaseEnter(st::AndThrowLocal& l, const uint8_t* data) {
    LocalBaseEnv le(o);
    st::WylOnEnter(l, data, le);
}
void RunEnv::LocalBaseExit(st::AndThrowLocal& l) {
    LocalBaseEnv le(o);
    st::WylOnExit(l, le);
}

// ---- HTM +0x268 on an armed ped (STAND-IN for the reaction record: an armed ped answers kind 0x13)
struct TmEnv final : st::WebYankEnv {
    Impl& o;
    explicit TmEnv(Impl& i) : o(i) {}
    uint32_t Stance() override { return kStanceDefault; }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    uint64_t FindComponent(const uint8_t*, uint32_t cls) override { return cls == kHitReactClass && o.armed ? 1 : 0; }
    uint32_t ResolveKind(uint64_t, bool, uint32_t* slot) override { return *slot = 0x13; }
    bool PacketAccepts(uint64_t, uint32_t, uint32_t) override { return true; }
    bool KindOk(uint64_t, uint32_t, uint32_t) override { return true; }
    bool HealthDown(uint64_t) override { return false; }
    uint8_t HealthFlags(uint64_t) override { return 0; }
    void LocNew(uint32_t) override {}
    void LocSetAttached(uint32_t) override {}
    void LocCopy(uint8_t dst[0x40], bool) override {
        std::memset(dst, 0, 0x40);
        put<uint32_t>(dst, 0, o.pedId());
        put<uint16_t>(dst, 0x3c, 0xffff);
    }
    void InfoNew() override {}
    bool InfoFill(uint64_t, uint32_t, uint32_t, st::WebYankInfo* info) override {
        *info = {};
        return true;
    }
    void InfoDone() override {}
    bool DescHas(const uint8_t*, uint32_t) override { return false; }
    bool HasHeld() override { return false; }
    Vec3 MoverVec() override { return {}; }
    uint64_t EntityHandle(const uint8_t*) override { return 0; }
    bool Request(uint32_t, const uint8_t* data) override {
        std::memcpy(o.data, data, sizeof o.data);
        return true;
    }
    bool MachineLocked() override { return false; }
    void Consume(uint32_t) override {}
};

}  // namespace

HostWebWhip::HostWebWhip() : m_(std::make_unique<Impl>()) {}
HostWebWhip::~HostWebWhip() = default;

void HostWebWhip::reset() {
    Impl& m = *m_;
    m.active = m.requested = false;
    m.ped = 0;
}

bool HostWebWhip::active() const { return m_->active; }
const HostWebWhip::Trace& HostWebWhip::trace() const { return m_->tr; }
std::vector<uint32_t> HostWebWhip::takeRequestedClasses() { return std::exchange(m_->pending, {}); }

bool HostWebWhip::request(const WebWhipFrame& fr, int ped) {
    Impl& m = *m_;
    if (m.active || ped == 0 || !fr.world) return false;
    m.ped = ped;
    m.f = &fr;
    m.armed = fr.world->pedWeapon(ped) != 0;
    if (!m.armed) {
        m.ped = 0;
        return false;
    }
    m.frameIn(fr);
    const st::WebYankTm tm{0, {0, 0, 0}};
    st::WebYankGlobals g{};
    g.f80b8 = 1;
    TmEnv env(m);
    const st::WebYankArgs args{0x13, 0x42, true, 0};
    std::memset(m.data, 0, sizeof m.data);
    if (!st::TransitionWebYank(tm, m.hero.rec, m.target.rec, args, g, env)) {
        m.ped = 0;
        return false;
    }
    m.requested = true;
    return true;
}

void HostWebWhip::enter(const WebWhipFrame& fr) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("Web Whip: entered without its request");
    m.requested = false;
    m.active = true;
    m.taken = false;
    m.tr = {};
    m.pending.clear();
    m.handles.clear();
    m.nextHandle = 1;
    m.frameIn(fr);
    m.entered = fr.now;
    m.p = {};
    m.l = {};
    m.clipClass = 0, m.clipT = 0, m.clipRate = 1.0f, m.clipLen = 1.0f;
    std::memset(m.cache, 0, sizeof m.cache);
    const uint8_t* cache = m.cache;
    const uint8_t* actor = m.hero.rec;
    put64(m.p.b, 0x10, actor), put64(m.p.b, 0xf0, cache), put64(m.l.b, 0x10, actor), put64(m.l.b, 0x128, cache);
    put64(m.cache, 0x80, m.swingObj), put64(m.cache, 0x2e8, m.mgrRec);
    put<float>(m.l.b, 0x18, 1.0f);
    put<uint32_t>(m.p.b, 0x1c, 1);
    ProcEnv pe(m);
    RunEnv re(m);
    st::AtInit(m.p, pe);
    st::AtlInit(m.l, re);
    st::AtlOnEnter(m.l, m.data, m.gRun, re);
    st::AtOnEnter(m.p, m.data, m.gProc, pe);
}

bool HostWebWhip::check(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    RunEnv re(m);
    return st::AtlCheckTransitions(m.l, m.gAt, re);
}

void HostWebWhip::step(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    m.clipT += fr.dt * m.clipRate;  // the graph advance
    ProcEnv pe(m);
    RunEnv re(m);
    st::AndThrowLocal* locals[1] = {&m.l};
    st::AndThrowProc* procs[1] = {&m.p};
    st::AtlBatchA(locals, 1, fr.dt, m.gRun, re);  // includes the Local's update 0x12a3070 (AtlPlatformStep -> vf +0xb0)
    st::AtBatch(procs, 1, fr.dt, m.gProc, pe);
    st::AtlBatchB(locals, 1, fr.dt, m.gRun, re);
    m.tr.phase.push_back(m.p.b[0x2fc]);
    m.tr.frames++;
}

void HostWebWhip::exit(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    ProcEnv pe(m);
    RunEnv re(m);
    st::AtlOnExit(m.l, m.gRun, re);
    st::AtOnExit(m.p, 0, pe);
    m.active = false;
}

void HostWebWhip::drop(const WebWhipFrame&) {
    Impl& m = *m_;
    m.active = m.requested = false;
}

}  // namespace msm2host
