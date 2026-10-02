#include "sprintmount.h"

#include <cstring>
#include <deque>
#include <optional>
#include <stdexcept>

#include "freerun.h"
#include "msm2/abilities_web_wings.h"
#include "msm2/freerun.h"
#include "msm2/input.h"
#include "msm2/state_air.h"
#include "msm2/stick.h"
#include "scaledledge_base.h"
#include "tminput.h"

namespace msm2host {

namespace {

constexpr uint32_t kJump = 0xd69724b0, kButtonB = 0x8eed688b, kSprint = 0x83646ce7;
constexpr uint32_t kVaultTag = 0x6db5aa73;
constexpr uint32_t kAnimVarsFirst = 0x22;  // animVars[0] is the table's index 0x22
constexpr uint32_t kTransitionEvent = 0x91a6e23c;  // HeroParkourTransitionEvent
// Its members (crc32_name): MoveOutroAnim +0x144, IdleOutroAnim +0x154, PerchOutroAnim +0x164, IsJumpLand +0x169,
// WaitForGround +0x16a.
constexpr uint32_t kMoveOutro = 0x44a445ff, kIdleOutro = 0xb9d61728, kPerchOutro = 0xffce0688,
                   kIsJumpLand = 0xbea39efd, kWaitForGround = 0x5e635d96;
constexpr msm2::stick::Args kStickArgs{true, 0.0f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY,
                                       false, true, 0};

st::ScaledLedgeDriver& Base(st::SprintMountDriver& d) { return *reinterpret_cast<st::ScaledLedgeDriver*>(&d); }

}  // namespace

struct HostSprintMount::Impl {
    alignas(16) st::SprintMountProc p{};
    alignas(16) st::SprintMountDriver d{};
    ScaledLedgeBase b;
    const uint32_t (&animVars)[64];
    HostFreeRun& freeRun;
    bool vault = false, active = false;
    double enterNow = 0.0;
    SprintMountHost* h = nullptr;
    SprintMountCamera* cam = nullptr;
    const SprintMountFrame* f = nullptr;
    ScaledLedgeFrame lf{};
    // The jump and B histories 0x29deee0 reads. Its window (TimeInState - 0.03, at most 0.1) never reaches back
    // before the entry, so they start with the state. STAND-IN: every entry's state word is 0; what sets bit 0
    // on a button source is not located.
    std::optional<msm2::input::Track> jumpHist, bHist;

    // The clip instances the port reads, copies of the graph's, until the end of the port call.
    struct Clip {
        st::AnimClip c;
        const ag::Instance* in;
    };
    std::deque<Clip> clips;

    Impl(const LedgeGrabTuning& t, const uint32_t (&vars)[64], tslp::LedgeWorld& lw, float moverHeight,
         SwingAnim& a, HostFreeRun& fr)
        // The ScaledAnimToLedge exits that read heroGravity and the over-ledge type are not on this state's path.
        : b(t, 0, 0.0f, lw, moverHeight, a, p.s, Base(d)), animVars(vars), freeRun(fr), proc(*this), drv(*this) {}

    // STAND-IN: the instance's phase window (+0x3d0 < 0, from = to = 1: phase 0, not forward), which the graph does
    // not keep. 31 of 60 recorded entries had +0x3d0 < 0 with from = to = +-1.
    st::AnimClip* clip(const ag::Instance* in) {
        if (!in) return nullptr;
        Clip& k = clips.emplace_back();
        std::memset(&k.c, 0, sizeof k.c);
        k.c.hash = in->cls->hash();
        k.c.f3d0 = -1.0f;
        k.c.from = k.c.to = 1.0f;
        k.c.phase = in->phase;
        k.c.duration = in->duration;
        k.c.rate = in->rate;
        k.in = in;
        return &k.c;
    }
    static const ag::Instance& instance(const st::AnimClip* c) { return *reinterpret_cast<const Clip*>(c)->in; }
    // The rates the port set (flags bit 0) on layer 0's current instance go to the graph.
    void flush() {
        const ag::Instance* cur = b.graph.Current(0);
        for (const Clip& k : clips)
            if ((k.c.flags & 1) && k.in == cur) b.graph.SetRate(k.c.rate, 0);
        clips.clear();
    }

    void begin(const SprintMountFrame& fr, SprintMountHost& host, SprintMountCamera& c) {
        f = &fr;
        h = &host;
        cam = &c;
        lf = {fr.dt, fr.frame, fr.hero, fr.moverRadius, fr.tm, fr.input->analogAbove(kSprint, 0.0f), fr.world,
              fr.moverImage, fr.tracker, fr.now, &freeRun.state()};
        b.frame(lf, c);
        jumpHist->frame(fr.input->analogAbove(kJump, 0.0f) ? 1.0f : 0.0f, fr.inputDt);
        bHist->frame(fr.input->analogAbove(kButtonB, 0.0f) ? 1.0f : 0.0f, fr.inputDt);
    }

    Vec3 heroPos() const { return b.heroPos(); }
    msm2::Mat4 sample(const st::AnimClip* c, float t, uint32_t bone) const {
        ag::Instance in = instance(c);
        in.phase = in.prevPhase = t / in.duration;
        const Vec3 j = b.anim.jointPosition(in, bone);
        return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {j.x, j.y, j.z, 1}}};
    }
    const st::AnimClip* clipFor(uint32_t anim, uint32_t* handle) {
        *handle = 0;
        if (!b.graph.data().classes.count(anim)) return nullptr;
        return clip(&b.graph.Probe(anim));
    }

    struct ProcW final : st::SprintMountWorld {
        Impl& m;
        explicit ProcW(Impl& i) : m(i) {}
        ScaledLedgeBase& b() { return m.b; }

        void BaseOnEnter(const st::ScaledLedgeData& d) override {
            st::ScaledLedgeOnEnter(m.p.s, st::kSprintMountClass, d, b().proc);
        }
        void ClipSetup() override { st::ScaledLedgeClipSetup(m.p.s, st::kSprintMountClass, b().proc); }
        Mat4 TargetBasis() override { return st::ScaledLedgeTargetBasis(m.p.s, b().proc); }
        Mat4 TargetWorld() override { return st::ScaledLedgeTargetWorld(m.p.s, b().proc); }
        void BaseUpdate(float dt) override { st::ScaledLedgeStep(m.p.s, dt, b().proc); }
        void BaseOnExit() override { st::ScaledLedgeOnExit(m.p.s, b().proc); }

        Mat4 ActorMatrix() override { return m.f->hero; }
        Mat4 ActorWorld() override { return m.f->hero; }
        Vec3 ActorPosition() override { return m.heroPos(); }
        float MoverF6dc() override { return m.f->moverF6dc; }
        bool Low() override { return true; }  // as HostMount's LowMode: 0x1069280 gave 1 or 0 on every recorded call
        bool CameraOption(uint32_t bit) override { return (m.f->inputHost->macroFlags() & bit) != 0; }
        double FrameTime() override { return m.f->frameDt; }

        st::AnimClip* CurrentClip() override { return m.clip(b().graph.Current(0)); }
        st::AnimClip* Request(uint32_t anim) override {
            return m.clip(b().graph.ByHandle(b().graph.Request(anim, -1.0f)));
        }
        void GraphReset() override { b().graph.Restart(0); }
        void GraphVar(uint32_t hash, float v) override { b().graph.SetVar(hash, v); }
        // 0x32d1340 as ScaledAnimToLedge's StartClip.
        void Warp(const st::AnimClip* c) override {
            const ag::Instance& in = instance(c);
            L::WarpInitArgs a{};
            a.Hero = 1;
            a.Comp = 1;
            a.Clip = c->hash;
            for (int i = 0; i < 4; i++) a.Config[i] = b().event(in, ScaledLedgeBase::kWarpWindow[i]);
            a.Duration = in.duration;
            a.HasComp = true;
            a.Complete = false;
            L::WarpInit(m.p.s.warp, a, b().proc.warp);
        }
        void Rate(float rate) override { b().graph.SetRate(rate, 0); }
        float LayerTime() override { return b().graph.LayerTime(0); }
        float LayerDuration() override { return b().graph.LayerDuration(0); }
        uint32_t EventTimes(uint32_t hash, float* t, uint32_t max) override {
            const auto ev = b().graph.EventsOf(b().layer0(), hash);
            uint32_t n = 0;
            for (; n < ev.size() && n < max; n++) t[n] = ev[n].time;
            return n;
        }
        float TimeInPhase() override { return b().graph.LayerTime(0); }  // State_TimeInPhase is 0x28cc750(graph, 0)
        void ProcFlags(int flags) override {
            uint32_t v;
            std::memcpy(&v, m.p.s.base + 0xf8, 4);
            v |= uint32_t(flags);
            std::memcpy(m.p.s.base + 0xf8, &v, 4);
        }
        void ProcFlags2(bool a, bool b, bool c) override { MoverProcFlags(m.f->moverImage, a, b, c); }
        // STAND-IN: MoverStandard_Move's fourth argument is not modelled by the host mover.
        void Move(const Vec3& step, const Vec3& dir, bool) override { b().out = {step, dir}; }
        L::RootDelta GraphRoot() override {
            const ag::Graph::RootPose r = b().frameRoot();
            return {r.q, r.t};
        }
        L::RootDelta ClipRoot(const st::AnimClip* c, float t0, float t1) override {
            return b().rootDelta(instance(c), t0, t1);
        }

        bool GroundRay(const Vec3& from, const Vec3& to, Vec3* hit) override {
            RayHit r{};
            if (!m.f->world->ray(from, to, r)) return false;
            *hit = r.pos;
            return true;
        }
        // The camera target entity (cm +0x1a8) is not set on the host: the camera sweep and its ignore list are off.
        bool CameraTarget() override { return false; }
        void CameraTargetBlend(float) override { ScaledLedgeBase::unreachable("camera target blend"); }
        Vec3 CameraTargetOffset() override { ScaledLedgeBase::unreachable("camera target offset"); }
        void CameraCollision(bool on) override { m.cam->collision(on); }
        const st::AnimClip* ClipFor(uint32_t anim, uint32_t* handle) override { return m.clipFor(anim, handle); }
        void ClipDone(uint32_t) override {}
        Mat4 SampleBone(const st::AnimClip* c, float t, uint32_t bone) override { return m.sample(c, t, bone); }
        bool CameraSweep(const Vec3&, const Vec3&, float) override { ScaledLedgeBase::unreachable("camera sweep"); }
        int32_t SweepCount() override { ScaledLedgeBase::unreachable("camera sweep count"); }
        bool SweepHit(uint32_t, uint32_t*) override { ScaledLedgeBase::unreachable("camera sweep hit"); }
        // STAND-IN: the hero's collision object and its ignore list are not hosted.
        bool CollisionObject() override { return false; }
        bool Ignored(uint32_t) override { ScaledLedgeBase::unreachable("collision ignore test"); }
        void Ignore(uint32_t) override { ScaledLedgeBase::unreachable("collision ignore"); }
        void Unignore(uint32_t) override { ScaledLedgeBase::unreachable("collision unignore"); }
        uint32_t LedgeEntity() override { return b().contour.entity_id(b().ledgeHandle()); }
        bool EntityExists(uint32_t id) override { return id != 0; }
        // STAND-IN: GTA's world gives LS ledge entities no collision id.
        bool LedgeCollisionId(uint32_t, uint32_t*) override { return false; }
        void TraversalEnter() override {}  // STAND-IN: the HeroTraversal component [cache+0x1f0] is not hosted
        void TraversalExit() override {}
        uint32_t SelfId() override { return 0; }
        void Event(uint32_t, uint32_t, bool, bool) override {}  // STAND-IN: game events 0x2a3eea0 have no listeners
        void VaultVariant(int32_t i) override {
            const uint32_t k = uint32_t(i) - kAnimVarsFirst;
            if (k >= 64) throw std::logic_error("HostSprintMount: vault variant outside TSTUNE animVars");
            if (b().graph.LayerInstance(0)) b().graph.PinTag(kVaultTag, true);
            b().graph.SetTag(kVaultTag, m.animVars[k]);
        }
        bool NextTarget() override { return m.freeRun.firstTarget(true, true) != nullptr; }
        // STAND-IN: the host runs a transition as soon as CheckTransitions takes it, so the processor never sees one
        // pending on the state machine.
        st::SprintMountPending Pending() override { return {st::SprintMountPending::kNone, false, nullptr, 0, 0, 0}; }
        void EndPeek() override { ScaledLedgeBase::unreachable("end peek without a peek"); }
        Vec3 LedgePoint(const st::ScaledLedgeData&) override { ScaledLedgeBase::unreachable("pending mount point"); }
    } proc;

    struct DrvW final : st::SprintMountDriverWorld {
        Impl& m;
        explicit DrvW(Impl& i) : m(i) {}
        ScaledLedgeBase& b() { return m.b; }
        st::ScaledLedgeDriver& base() { return Base(m.d); }

        void BaseOnEnter(const st::ScaledLedgeData& r) override { st::ScaledLedgeDriverOnEnter(base(), r, b().drv); }
        void BaseUpdateA(float dt) override { b().drv.BaseUpdateA(dt); }
        void LandRead() override { st::ScaledLedgeLandRead(base(), b().drv); }
        void LandProbe() override { st::ScaledLedgeLandProbe(base(), b().drv); }
        void CameraBlend() override { st::ScaledLedgeCameraBlend(base(), b().drv); }
        void BaseOnExit() override { st::ScaledLedgeDriverOnExit(base(), b().drv); }
        const st::SprintMountProc& Processor() override { return m.p; }
        Mat4 TargetBasis() override { return st::ScaledLedgeTargetBasis(m.p.s, b().proc); }

        Mat4 ActorMatrix() override { return m.f->hero; }
        Vec3 ActorRoot() override { return m.heroPos(); }
        float ActorEvent(uint32_t hash) override { return b().event(b().layer0(), hash); }
        float ActorDt() override { return m.f->dt; }
        float TimeInPhase() override { return b().graph.LayerTime(0); }
        float TimeInState() override { return float(m.f->now - m.enterNow); }
        bool ClipEvent(st::SprintMountEvent* e) override {
            const auto ev = b().graph.FirstEvent(b().layer0(), kTransitionEvent);
            if (!ev) return false;
            const auto field = [&](uint32_t name) {
                const uint32_t* v = ev->ev->Field(name);
                return v ? *v : 0u;
            };
            e->clipExit = field(kMoveOutro);
            e->clipIdle = field(kIdleOutro);
            e->clipPath = field(kPerchOutro);
            e->land = field(kIsJumpLand) != 0;
            e->noFall = field(kWaitForGround) != 0;
            return true;
        }

        bool Graph() override { return true; }
        const st::AnimClip* CurrentClip() override { return m.clip(b().graph.Current(0)); }
        const st::AnimClip* ClipFor(uint32_t anim, uint32_t* handle) override { return m.clipFor(anim, handle); }
        void ClipDone(uint32_t) override {}
        Mat4 SampleBone(const st::AnimClip* c, float t, uint32_t bone) override { return m.sample(c, t, bone); }
        float LayerTime() override { return b().graph.LayerTime(0); }
        float LayerDuration() override { return b().graph.LayerDuration(0); }
        bool LayerDone() override { return b().graph.NearEnd(0.0f, 0); }
        float GraphVarGet(uint32_t hash) override { return b().graph.Var(hash); }
        void GraphVar(uint32_t hash, float v) override { b().graph.SetVar(hash, v); }

        bool Button(uint32_t hash, float window) override {
            const float p[3] = {0.0f, window, 0.0f};
            if (hash == kJump) return m.jumpHist->pressedIn(p);
            if (hash == kButtonB) return m.bHist->pressedIn(p);
            throw std::logic_error("HostSprintMount: button without a history");
        }
        bool SprintAnalog() override { return m.f->input->analogAbove(kSprint, 0.0f); }
        Vec3 Stick(float* mag) override {
            float ang;
            return m.f->input->stickWorld(kStickArgs, mag, &ang, *m.f->inputHost);
        }

        uint32_t DismountSweep(float radius, const Vec3& from, const Vec3& to) override {
            return b().sweep(radius, from, to);
        }
        uint64_t SweepResult(uint32_t* handle) override { return b().result(handle); }
        Vec3 HitPosition(uint64_t r) override { return b().hits.at(r); }

        bool LedgeEntity() override { return b().contour.resolve(b().ledgeHandle()) != 0; }
        uint8_t PathKind() override { return b().contour.ledgePath(b().ledgeHandle())[0x87]; }
        bool PathComponent() override { return b().contour.resolve(b().ledgeHandle()) != 0; }
        bool PathBit16() override { return b().pathFlag(16); }
        bool MarkupTarget() override { return false; }  // LS ledge paths carry no markup component (HostMount)

        bool Tracker() override { return true; }
        void TrackerReset() override { msm2::tracker::ResetTarget(*m.f->tracker); }
        // Only with a markup component (0xb1f0c00), which no LS entity has: the tracker never gets a target, so
        // its markup is -1.
        void TrackerTarget() override { ScaledLedgeBase::unreachable("traversal tracker target"); }
        int TrackerMarkup() override { return -1; }

        void HunterReset() override {
            msm2::freerun::FreeRunTargeting& s = m.freeRun.state();
            s.countKeep = 1;
            s.perched = 1;
        }
        void Cache60(bool) override {}  // STAND-IN: the HeroAbilityLock entry 0x3b is not hosted
        bool Look() override { return false; }  // STAND-IN: the head look component [cache+0xe8] is not hosted
        void LookAt(const Vec3&) override { ScaledLedgeBase::unreachable("look at"); }
        void LookOff() override { ScaledLedgeBase::unreachable("look off"); }
        bool Mover() override { return true; }
        Vec3 MoverUp() override { return m.f->moverUp; }
        st::SprintMountMover MoverState() override { return m.f->mover; }

        Vec3 CameraDirection() override { return m.f->camera.r[2]; }
        uint32_t CameraHandle() override { return m.cam->handle(); }
        void CameraRelease() override { m.cam->release(); }
        void CameraTargetAt(const Vec3& p) override { m.cam->targetAt(p); }
        bool FacingUpdate(uint32_t h, const Vec3& dir) override { return m.cam->facingUpdate(h, dir); }
        uint32_t FacingCreate(const Vec3& dir) override { return m.cam->facingCreate(dir); }

        // 0xf0bf60(actor, &h, .., 2, 0.5) on the hero's DropoffHunter.
        bool GroundBelow(float* h) override {
            float height;
            return msm2::dropoff::drop_edge(*m.f->dropoff, m.heroPos(), 2.0f, 0.5f, h, &height);
        }
        bool F0c150() override { return msm2::abilities::WingsDropoffNear(*m.f->dropoff, m.heroPos(), 7.0f, 5.0f); }

        void Tm1139b70() override {  // [tm+0x50] +0xe38 is clear: the host has no synced state machine
            st::TmSet<uint32_t>(*m.f->tm, 0xa38, m.f->frame);
        }
        bool TmA98() override { return 0.0001f < m.f->tm->fa98; }
        void Tm113a470(float t) override { st::TmSet<float>(*m.f->tm, 0x9c, 0.2f > t ? 0.2f : t); }
        void Tm11396a0(float t) override { m.f->tm->fad8 = double(t) + m.f->now; }
        bool TmE38() override { return false; }  // SyncStateMachine +0xe38: the host has no synced state machine
        bool Tm7c4() override { return (m.f->tm->f7c4 & 1) != 0; }
        bool Tm178() override { return false; }  // HTM vf47 0x11097d0 returns 0
        bool Tm2a8(uint8_t a, uint32_t b, const Vec3& dir, const st::SwingJumpData* jd) override {
            return m.h->jump(a, b, dir, jd);
        }
        bool Tm3e0(uint32_t flags) override { return m.h->webZip(flags); }
        // STAND-IN: HeroStateBeamIdle (+0x6d8) is not hosted with this state.
        bool Tm6d8(float, uint32_t) override { return false; }
        // STAND-IN: HeroStateStrafeStand (+0x6f0) and HeroStateStrafe (+0x6e8) are not hosted.
        bool Tm6f0() override { return false; }
        bool Tm68(uint32_t anim) override { return m.h->idle(anim); }
        // STAND-IN: TransitionFreeRunChainToWall (+0x358), HeroStateCustomParkourExit (+0x350) and +0x310
        // (0x1113b30) are not hosted.
        bool Tm358(uint32_t) override { return false; }
        bool Tm348(uint8_t a, bool b) override { return m.h->freeRunLaunch(a, b); }
        bool Tm350() override { return false; }
        bool Tm310(const Vec3&) override { return false; }
        bool Tm6e8() override { return false; }
        bool Tm70(uint32_t type, uint32_t anim) override { return m.h->move(type, anim); }
        bool TmB0(const Vec3& v, bool a) override { return m.h->fall(v, a); }
        bool Tm320(const Vec3& dir, float dist, bool b19, bool b1a) override {
            return m.h->jumpDown({0, dir, 0, dist, 0, b19, b1a, 0});
        }
        bool RequestJumpLand(uint32_t anim, float var, float speed) override { return m.h->jumpLand(anim, var, speed); }
        bool RequestVault(uint32_t anim, float f, uint8_t bits, const Vec3* dir) override {
            return m.h->ledgeVault(anim, f, bits, dir);
        }
    } drv;

    // The request's transition data (SprintMount 0x131a140, ToVault 0x131dbb0, filled by the mount 0x1113130 or the
    // free-run launch 0x1114e70): the
    // ScaledAnimToLedge data 0x121c460 with dir and offset in the ledge frame (0x121d180 / 0x121d260), +0x66 and
    // +0x67 set. An LS path's entity handle is the entity: low dword path index + 1, high dword 0.
    st::SprintMountData data(const st::SprintMountRequest& r, bool toVault) {
        st::SprintMountData q;
        std::memset(&q, 0, sizeof q);
        st::ScaledLedgeData& d = q.d;
        d.base04[0] = toVault ? 0xa0 : 0x8c;
        std::memcpy(d.handle, &r.entity, 4);
        d.t = r.t;
        d.flag = r.flag;
        const Mat4 frame = b.ledgeFrame(ScaledLedgeBase::Handle(d.handle), r.t, r.flag);
        d.localDir = ScaledLedgeBase::inFrame(frame, r.dir);
        d.localPos = ScaledLedgeBase::inFrame(frame, r.offset);
        d.anim = r.anim;
        d.rate = r.cfg28;
        d.scaleRate = r.scaleRate;
        d.f66 = 1;
        d.f67 = 1;
        q.next = r.next;
        q.leadAnim = r.lead;
        q.exitAnim = r.exit;
        q.turnAnim = r.turn;
        q.markup = r.markup;
        q.animSet = r.animSet;
        q.timed = r.a;
        q.f87 = r.f49;
        q.f88 = r.f4a;
        q.f89 = r.b;
        q.f8a = r.markup139;
        q.variant = -1;
        return q;
    }

    void reset(bool toVault, const SprintMountFrame& fr) {
        std::memset(&p, 0, sizeof p);
        std::memset(&d, 0, sizeof d);
        b.reset();
        vault = toVault;
        active = true;
        enterNow = fr.now;
        jumpHist.emplace();
        bHist.emplace();
    }

    void batches(float dt) {
        b.hits.clear();
        b.out = {{0.0f, 0.0f, 0.0f}, {f->hero.r[2].x, f->hero.r[2].y, f->hero.r[2].z}};
        st::SprintMountDriverUpdate(d, dt, drv);
        flush();
        const uint8_t flags = p.s.base[0x25];
        if (!(flags & 2) && (flags & 1)) {
            float scale;
            std::memcpy(&scale, p.s.base + 0x18, 4);
            st::SprintMountUpdate(p, vault, dt * scale, proc);
            flush();
        }
        st::ScaledLedgeDriverUpdateB(Base(d), dt, b.drv);
        if (Base(d).camMotion) {
            st::SprintMountCameraMotion(d, dt, drv);
            flush();
        }
    }

    HostScaledLedge::Motion enter(const st::SprintMountData& q) {
        if (!b.graph.Current(0)) throw std::logic_error("HostSprintMount: no clip playing on layer 0 at entry");
        st::SprintMountDriverOnEnter(d, vault, q, drv);
        flush();
        st::SprintMountOnEnter(p, vault, q, proc);
        flush();
        batches(f->dt);
        return b.out;
    }
};

HostSprintMount::HostSprintMount(const LedgeGrabTuning& tuning, const uint32_t (&animVars)[64],
                                 tslp::LedgeWorld& ledges, float moverHeight, SwingAnim& anim, HostFreeRun& freeRun)
    : m_(std::make_unique<Impl>(tuning, animVars, ledges, moverHeight, anim, freeRun)) {}

HostSprintMount::~HostSprintMount() = default;

HostScaledLedge::Motion HostSprintMount::enter(const st::SprintMountRequest& r, const SprintMountFrame& f,
                                               SprintMountHost& h, SprintMountCamera& cam) {
    Impl& m = *m_;
    m.reset(false, f);
    m.begin(f, h, cam);
    return m.enter(m.data(r, false));
}

HostScaledLedge::Motion HostSprintMount::enter(const st::VaultRequest& r, const SprintMountFrame& f,
                                               SprintMountHost& h, SprintMountCamera& cam) {
    Impl& m = *m_;
    m.reset(true, f);
    m.begin(f, h, cam);
    st::SprintMountData q = m.data(r.base, true);
    q.f8b = r.b8b;
    q.vaultA = r.animA;
    q.vaultB = r.animB;
    q.variant = r.variant;
    q.f98 = r.f98;
    q.f9c = r.markup;
    return m.enter(q);
}

bool HostSprintMount::frame(const SprintMountFrame& f, SprintMountHost& h, SprintMountCamera& cam,
                            HostScaledLedge::Motion* motion) {
    Impl& m = *m_;
    if (!m.active) throw std::logic_error("HostSprintMount: frame without an active state");
    m.begin(f, h, cam);
    const bool left = m.vault ? st::SprintMountToVaultCheckTransitions(m.d, m.drv)
                              : st::SprintMountCheckTransitions(m.d, m.drv);
    m.flush();
    if (left) {
        st::SprintMountDriverOnExit(m.d, m.drv);
        st::SprintMountOnExit(m.p, m.proc);
        m.flush();
        m.active = false;
        return false;
    }
    m.batches(f.dt);
    *motion = m.b.out;
    return true;
}

bool HostSprintMount::active() const { return m_->active; }

}  // namespace msm2host
