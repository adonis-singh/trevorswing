// BotStateWallStuck on a GTA ped: MSM2's own state code (port/botstate/wall_stuck.cpp, exe oracle tests/botstate/wall_oracle.cpp) over the bot host's graph, body and
// World. The request comes from BehaviorBotReactGraph's builder (port/botstate/wall_request.cpp, hosted in webshooter.cpp). MSM2's, from the port: the request's copy,
// the plane, the clips by kind, the direction tag of kinds 7 / 8, the pivot (root + 1.0 or 1.25 along its up) and its target (0.165 off the wall point), the body's
// forward and up by tag and kind, the warp's hold time (the intro clip's AnimMotionStoppedEvent, at least 0.033 s) and speed (17 m/s, or the body's own along the
// way), the intro's rate, the frame the held class starts (the intro within 0.05 s of its end), the arm probes and the request of React_Webbed_Partial, the frame the
// web patch is created (the body within the request's probe length of its place), the kill event.
// The host's answers, each a STAND-IN for what the state asks of the engine:
//  - the graph's warp query 0x28c7f70 (not ported): a straight move to the target at the state's speed until the hold time, when the port itself places the body
//    exactly (the takes' hunter eases in: 0.145, 0.157, 0.299, 0.282 m over the four frames of dev/webshot-5 4120 .. 4123, the straight move covers 0.28 a frame);
//  - the mover's move (BotStateBase slot 20, 0x3514690): the body is put there, with BasisFromDirection of the state's forward and up; no collision on the way;
//  - the clip request of slot 26 (0x32e8b20) is the graph's request alone: the two graph variables it carries over from the playing instance are not read;
//  - React_Webbed_Partial is requested by the state and not shown (a partial layer the bake does not make);
//  - the arm probes are World::sweep on map geometry from the ped's igLoc_chest bone (kChestHeight over its feet without one); the push-off cast finds no actor (the
//    state never ends by something coming between the body and the wall);
//  - the bot has no hit react component, entity config or wall entity: the stuck pose's notice, AnimWallStuckOffsetEvent (the offset stays the class's 0.165 / 0.1)
//    and every target lookup answer "none"; the bus events and the mover's notifications have no listener; the kill event is handed to the bot host as "killed".
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

#include "enemy.h"
#include "msm2/wall_stuck.h"

namespace msm2host {

class HostWallStuck final : msm2::botstate::WallEnterEnv {
public:
    // body: the bot's world matrix, read as its object's and moved by the state.
    HostWallStuck(BotGraph& graph, World& world, int ped, Mat4& body) : graph_(graph), world_(world), ped_(ped), body_(body) {
        const uint8_t* p = object_;
        std::memcpy(actor_, &p, 8);
        const uint16_t hi = uint16_t((uint32_t(ped) >> 20) & 0x7ff);
        const uint32_t lo = uint32_t(ped) & 0xfffff;
        std::memcpy(actor_ + 8, &hi, 2), std::memcpy(actor_ + 0xc, &lo, 4);
        p = mover_;
        std::memcpy(owner_ + 0xf8, &p, 8);
        p = actor_;
        std::memcpy(s_.b + msm2::botstate::WallStuck::kActor, &p, 8);
        p = owner_;
        std::memcpy(s_.b + msm2::botstate::WallStuck::kOwner, &p, 8);
    }
    // OnEnter 0x896610 with the builder's request (0x7c bytes); velocity: the bot's own (the mover's vf16, the warp speed's floor is 17 m/s).
    void enter(const uint8_t* request, const Vec3& velocity) {
        velocity_ = velocity;
        entered_ = true;
        syncObject();
        msm2::botstate::OnEnter(s_, *this, request);
    }
    // One frame: the update (vf10) and the late update (vf12). The bot host's frame that follows the enter is the enter's own (the request is made in the traversal's
    // step before it): the updates start with the next (dev/webshot-5: the enter 4119, the first update 4120).
    void frame(float dt) {
        if (std::exchange(entered_, false)) return;
        dt_ = dt;
        syncObject();
        msm2::botstate::Update(s_, *this, dt);
        syncObject();
        msm2::botstate::LateUpdate(s_, *this);
    }
    // The state's kill event was queued (OnEnter) / its web patch was created (the late update), since the last call.
    bool takeKill() { return std::exchange(kill_, false); }
    bool takePatch() { return std::exchange(patch_, false); }
    bool partialRequested() const { return partial_; }
    const msm2::botstate::WallStuck& state() const { return s_; }

private:
    using Vec3m = msm2::Vec3;
    static constexpr uint32_t kChestLocator = 0x33e832a0;      // igLoc_chest: the joint IssueArmChecks reads
    static constexpr uint32_t kMotionStopped = 0x0faac5e2;     // AnimMotionStoppedEvent
    static constexpr float kChestHeight = 1.2f;                // STAND-IN where the World has no igLoc_chest bone for the ped
    struct Cast {
        alignas(8) uint8_t head[0x10]{};  // +0xa u16 the hit count (the push-off cast's: none)
        Vec3m pos{};
        bool hit = false;
    };

    void syncObject() { std::memcpy(object_, &body_, 64); }
    const msm2::animgraph::Instance* playing() const { return graph_.current(); }
    uint32_t cast(uint8_t* out, bool hit, const Vec3m& pos) {
        const uint32_t handle = ++lastCast_;
        casts_[handle] = Cast{{}, pos, hit};
        while (!casts_.empty() && casts_.begin()->first + 8 < handle) casts_.erase(casts_.begin());
        std::memcpy(out, &handle, 4);
        return handle;
    }
    const Cast* castOf(const uint8_t* handle) const {
        uint32_t h;
        std::memcpy(&h, handle, 4);
        const auto it = casts_.find(h);
        return it == casts_.end() ? nullptr : &it->second;
    }

    // ---- the target the request names: the static world
    const uint8_t* ResolveEntity(const uint64_t*) override { return nullptr; }
    const uint8_t* ResolveActor32(const uint32_t*) override { return nullptr; }
    // ---- the animation graph
    void* AnimGraph() override { return graphBlock_; }
    void AnimGraphRequest(void*, uint32_t, uint32_t, float, uint64_t) override { partial_ = true; }  // React_Webbed_Partial: not shown
    void AnimGraphBlend(void*, float rate, uint32_t) override { graph_.graph().SetRate(rate, 0); }  // 0x28ce590: the playing instance's rate
    void WarpQuery(void*, Vec3m* outPosition, Vec3m* outDirection, uint64_t, const msm2::botstate::WarpArgs& a) override {
        const Vec3m to{a.target.x - a.pivot.x, a.target.y - a.pivot.y, a.target.z - a.pivot.z};
        const float l = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z), step = a.rate[0] * dt_;
        const float k = l > step ? step / l : 1.0f;
        *outPosition = {to.x * k, to.y * k, to.z * k};
        *outDirection = a.direction;
    }
    // 0x28cc750: the playing instance's time.
    float WarpTime(void*, uint32_t) override {
        const auto* in = playing();
        return in ? in->duration * in->phase : 0.0f;
    }
    // 0x28cb900: the playing instance ends within the threshold at its rate (never while its flag 4 is set).
    bool WarpDone(void*, float threshold, uint32_t) override {
        const auto* in = playing();
        if (in && (in->flags & 4)) return false;
        const float left = in ? in->duration - in->duration * in->phase : 0.0f;
        return (in ? in->rate : 1.0f) * threshold >= left;
    }
    void MoveBody(const Vec3m* delta, const Vec3m* direction, const Vec3m* up, float) override {
        const msm2::Mat3 basis = msm2::BasisFromDir(*direction, *up);
        for (int i = 0; i < 3; ++i) body_.r[i] = {basis.r[i].x, basis.r[i].y, basis.r[i].z, 0.0f};
        body_.r[3].x += delta->x, body_.r[3].y += delta->y, body_.r[3].z += delta->z;
        syncObject();
    }
    bool ReleaseClip(uint32_t cls, uint32_t, float blend) override {
        graph_.request(cls, blend);
        graph_.advance(0.0f);  // the new instance's duration and events are there for the state's questions of this frame
        return true;
    }
    float ConfigFloat(const uint8_t*, uint32_t hash, uint32_t) override {  // 0x3256ed0: the time of an event of the playing instance, -1 without one
        const auto* in = playing();
        return in ? graph_.eventTime(*in, hash) : -1.0f;
    }
    void GraphSetTag(void*, uint32_t tag, uint32_t value) override { graph_.graph().SetTag(tag, value); }
    uint32_t GraphTag(const uint8_t*, uint32_t tag) override { return graph_.graph().Tag(tag); }
    const uint32_t* GraphClipKey(void*, void*, uint32_t, uint8_t) override { return &zero_; }
    void HandleGet(void*, uint32_t* out) override { *out = 0; }
    // ---- the body
    void* Mover() override { return mover_; }
    const uint32_t* HandleOf(const void*, void*) override { return &zero_; }
    const Vec3m* MoverPosition(uint8_t*, Vec3m* buffer, uint8_t) override { return *buffer = {velocity_.x, velocity_.y, velocity_.z}, buffer; }
    const Vec3m* BodyAnchor() override { return anchor_ = {body_.r[3].x, body_.r[3].y, body_.r[3].z}, &anchor_; }
    const void* PositionSource(const uint8_t*) override { return nullptr; }
    const Vec3m* PositionOf(const void*, Vec3m* buffer, const Vec3m*, Vec3m*) override { return *buffer = {}, buffer; }
    const msm2::Mat4* AnimJointMatrix(const uint8_t*, uint8_t* buffer, uint32_t joint) override {
        // the joint in the body's space: what times the object's matrix gives its world position
        Vec3 chest;
        const Vec3 root{body_.r[3].x, body_.r[3].y, body_.r[3].z};
        if (!world_.pedBone(ped_, joint, &chest)) chest = root + Vec3{body_.r[1].x, body_.r[1].y, body_.r[1].z} * kChestHeight;
        const Vec3 d = chest - root;
        msm2::Mat4 m{};
        m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1.0f;
        for (int i = 0; i < 3; ++i) (&m.r[3].x)[i] = d.x * body_.r[i].x + d.y * body_.r[i].y + d.z * body_.r[i].z;
        std::memcpy(buffer, &m, sizeof m);
        return reinterpret_cast<const msm2::Mat4*>(buffer);
    }
    // ---- events: no listener on the host; the kill is the bot host's
    uint8_t* PostBus(const msm2::botstate::BusPost&) override { return std::memset(event_, 0, sizeof event_), event_; }
    void* EventBuilder() override { return nullptr; }
    void FillContactEvent(void*, uint8_t*, const Vec3m*, const Vec3m*, const Vec3m*, uint32_t) override {}
    uint8_t* AllocEvent(uint64_t, const uint32_t*) override {
        kill_ = true;  // Type 22, RequestFlags 0x160 (kKill), IsWebBlanket: the state's own kill of the pinned bot
        return std::memset(killEvent_, 0, sizeof killEvent_), killEvent_;
    }
    void EventSetField(uint8_t*, uint32_t, const uint8_t*, uint32_t) override {}
    void EventCustomCause(uint8_t*) override {}
    void EventAddOriginalCause(uint8_t*, uint32_t) override {}
    void SetTracked(uint8_t* variable, uint8_t value) override { variable[0] = value; }
    // ---- components and configs: none
    const uint8_t* Component(const uint32_t*) override { return nullptr; }
    const uint8_t* ComponentByTable(const uint8_t*, uint64_t) override { return nullptr; }
    const uint8_t* ComponentByList(const uint8_t*, uint64_t) override { return nullptr; }
    const uint8_t* JointRecord(const uint8_t*, int32_t) override { return nullptr; }
    const void* ComponentVf48(const uint8_t*) override { return nullptr; }
    bool IsA(const void*, uint64_t) override { return false; }
    uint32_t HitReactQuery(const uint8_t*) override { return 0; }
    void HitReactSet(const uint8_t*, uint32_t, uint8_t) override {}
    void HitReactDirection(const uint8_t*, const Vec3m*, uint32_t) override {}
    const uint8_t* RegistryLookup(uint64_t, uint32_t) override { return nullptr; }
    const uint8_t* ConfigFind(const uint8_t*, const uint8_t*, uint32_t) override { return nullptr; }
    float OffsetEvent(const uint8_t*) override { return 0.165f; }
    void NotifyOwnerSlot(const uint8_t*, uint32_t) override {}
    const uint8_t* OwnerSlotQuery(const uint8_t*, uint32_t) override { return nullptr; }
    uint64_t ReadGlobal(uint64_t) override { return 0; }
    void NotifyMoverA(void*, uint64_t, const msm2::botstate::NotifyBlock&, uint32_t) override {}
    void NotifyMoverB(void*, uint64_t, const msm2::botstate::NotifyBlock&, uint32_t) override {}
    void NotifyMoverC(void*, uint64_t, const msm2::botstate::NotifyBlock&, const uint32_t*, uint32_t) override {}
    void Vf3387bd0(uint64_t, uint32_t) override {}
    void BaseOnEnter(const uint8_t*) override {}
    void BaseOnLeave(uint64_t, uint64_t) override {}
    // ---- collision
    const uint8_t* CollResult(const uint8_t* handle) override {
        const Cast* c = castOf(handle);
        return c && c->hit ? c->head : nullptr;
    }
    bool CollValid(const uint8_t* handle) override { return castOf(handle) != nullptr; }
    const Vec3m* CollHitPosition(const uint8_t* result, uint32_t) override { return &reinterpret_cast<const Cast*>(result)->pos; }
    const uint32_t* CollHitId(const uint8_t*, uint32_t) override { return &zero_; }
    int32_t CollHitCount(const uint8_t*) override { return 0; }
    const uint8_t* CollHitActor(const uint8_t*, uint32_t) override { return nullptr; }
    void FilterInit(uint8_t* filter, uint32_t) override { std::memset(filter, 0, 0x20); }
    uint64_t FilterGroupOf(const uint8_t*) override { return 0; }
    void FilterAddGroup(uint8_t*, uint64_t) override {}
    void FilterIgnoreActor(uint8_t*, const uint8_t*) override {}
    void FilterSetMode(uint8_t* filter, uint32_t mode) override { filter[0x1f] = uint8_t(mode); }  // kept where the host's casts read it
    void FilterIgnoreHandle(uint8_t*, uint32_t) override {}
    void FilterRelease(uint8_t*) override {}
    const uint8_t* CastRay(uint8_t* out, const uint8_t*, const Vec3m*, float, uint8_t, const char*) override { return cast(out, false, {}), out; }
    const uint8_t* CastSweep(uint8_t* out, const uint8_t* filter, const Vec3m* from, const Vec3m* to, float radius, uint8_t, const char*) override {
        // the push-off cast (filter mode 9) asks for actors: none; the arm probes for the wall
        if (filter[0x1f] == kPushOffMode) return cast(out, false, {}), out;
        RayHit hit{};
        const bool met = world_.sweep({from->x, from->y, from->z}, {to->x, to->y, to->z}, radius, hit) && hit.entity == 0;
        return cast(out, met, {hit.pos.x, hit.pos.y, hit.pos.z}), out;
    }
    // ---- the web patch: the bot host's hook for the blanket
    uint8_t* CreateWebPatch(uint32_t, uint32_t, const float*, const Vec3m*, uint32_t, uint32_t, uint32_t, uint8_t) override { return patch_ = true, nullptr; }
    void AttachObject(const uint8_t*, bool, uint32_t) override {}
    void Vf29bd730(uint32_t*) override {}
    void LeaveState(msm2::botstate::WallStuck*) override {}  // the takes' state runs on after this mark

    static constexpr uint8_t kPushOffMode = 9;
    BotGraph& graph_;
    World& world_;
    int ped_;
    Mat4& body_;
    msm2::botstate::WallStuck s_{};
    alignas(16) uint8_t actor_[0x100]{}, object_[0x100]{}, owner_[0x200]{}, mover_[0x800]{}, graphBlock_[0x200]{}, event_[0x400]{}, killEvent_[0x400]{};
    std::map<uint32_t, Cast> casts_;
    uint32_t lastCast_ = 0;
    uint32_t zero_ = 0;
    Vec3 velocity_{};
    Vec3m anchor_{};
    bool entered_ = false;
    float dt_ = 0.0f;
    bool kill_ = false, patch_ = false, partial_ = false;
};

}  // namespace msm2host
