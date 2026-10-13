// The host of SyncedAnimManagerGame (port/syncanim, docs/log/claude-syncanim.md "Host interface"): a manager image per running
// synced move whose engine calls (msm2::syncanim::SyncedEnv) are answered from the project's own anim graphs. The caller gives the
// participants through SyncedActor (the hero's msm2::animgraph::Graph, a guest's BotGraph graph); the layer keeps the byte images
// of the engine objects the ported code reads in place (an entity record, its actor object, an anim component, an instance record)
// and fills them from the actors before every manager call. What a graph cannot answer is a named gap: a method that throws
// std::logic_error("HostSyncedAnim: <what> is not hosted"), never a silent default. No GTA natives: the standalone engine links
// this file too. MSM2 space; call inside GameMxcsr.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/pose.h"
#include "msm2/synced_anim.h"

namespace msm2host {

class SwingAnim;

// One participant of a synced move as the manager sees it (an engine entity with an anim graph).
struct SyncedActor {
    virtual ~SyncedActor() = default;
    // The entity id the manager's participant record names (generation << 20 | slot); Entity(&id) finds the actor by it.
    virtual uint32_t id() const = 0;
    // False once the engine entity is gone (Entity(&id) answers null).
    virtual bool present() const { return true; }
    // The anim component's flags (component +0x48; the participant update returns early for a settled participant when bit 2 or 12 is set,
    // which the takes show while the clip is held, e.g. in a hit pause). A Graph does not carry them: the caller supplies them.
    virtual uint32_t componentFlags() const { return 0; }
    // The graph's synced flag (graph flags bit 9, component +0x74): the first ClipRanges of a participant whose flag is clear calls
    // ReleaseGraph(comp, 1), which sets it (and clears the 0x20000000 flag of every instance on the graph's layers: the Graph has no such flag, the
    // actor mirrors it as it needs); FinishParticipant's ReleaseGraph(comp, 0) clears it. A guest that has never been in a move has it clear (every
    // guest start of host-2 whose guest had not been in a move: flags2 bit 3 of its record), the hero's is set. setGraphSynced receives the change.
    virtual bool graphSynced() const { return true; }
    virtual void setGraphSynced(bool) {}
    virtual msm2::animgraph::Graph& graph() = 0;
    // 0x3967b0: the actor's world matrix with the basis rows divided by the scale.
    virtual msm2::Mat4 actorMatrix() const = 0;
    // The actor object's own transform (object +0x00 .. 0x40, basis rows scaled) and its scale (object +0x70).
    virtual msm2::Mat4 objectTransform() const = 0;
    virtual msm2::Vec3 objectScale() const = 0;
    // The anim component's root blocks (+0x538 the frame's root motion in the starting root frame, +0x5b0 the marked subtree's 0..current
    // record): the latest advance's, for the participant update that copies them.
    virtual msm2::animgraph::Graph::RootPose frameRoot() const = 0;
    virtual msm2::animgraph::Graph::RootPose rootFromStart() const = 0;
    // A graph instance alone at instance time t (Graph::InstancePose), whose joints 0x28da300 reads; and 0x28cbdd0's root motion of it.
    // The sample reads a clip's bulk frames only when the actor has played the clip (MSM2 streams the bulk part in when the clip plays, so a
    // move's first sample, before its clips play, reads the resident frames: every start of host-2 / host-1 whose clip has a bulk part).
    virtual msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const = 0;
    virtual msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0, float t1) const = 0;
    // The whole root motion record of 0x28d79e0 / 0x28cbdd0 (rootMotion is its first pair); the manager reads the first two pairs of 0x28d79e0's output.
    virtual msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const = 0;
};

// A SyncedActor over a graph with its clips and rig (a hunter's BotGraph graph, the tests' graphs). The matrices are the caller's
// to set each frame; the roots default to the identity.
class GraphActor final : public SyncedActor {
public:
    GraphActor(uint32_t id, msm2::animgraph::Graph& g, const msm2::animgraph::Clips& clips, const msm2::pose::Rig& rig)
        : id_(id), g_(g), clips_(clips), rig_(rig) {}
    uint32_t id() const override { return id_; }
    bool present() const override { return present_; }
    uint32_t componentFlags() const override { return componentFlags_; }
    bool graphSynced() const override { return synced_; }
    void setGraphSynced(bool v) override { synced_ = v; }
    msm2::animgraph::Graph& graph() override { return g_; }
    msm2::Mat4 actorMatrix() const override { return actor_; }
    msm2::Mat4 objectTransform() const override { return object_; }
    msm2::Vec3 objectScale() const override { return scale_; }
    msm2::animgraph::Graph::RootPose frameRoot() const override { return frame_; }
    msm2::animgraph::Graph::RootPose rootFromStart() const override { return fromStart_; }
    msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const override {
        return g_.InstancePose(in, t, clips_, rig_, &played_);
    }
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0, float t1) const override {
        return g_.RootMotion(in, t0, t1, clips_);
    }
    // The clips this actor has played (see SyncedActor::instancePose): a clip key, or every clip an instance resolved. The caller marks the
    // clips its graph emits; a start's participants have none played unless the caller's graph played the class before.
    void markPlayed(uint32_t clipId) { played_.insert(clipId); }
    void clearPlayed() { played_.clear(); }
    void markPlayed(const msm2::animgraph::Instance& in) {
        for (const msm2::animgraph::ClipDef* c : in.clipOf)
            if (c != nullptr) played_.insert(c->id);
    }
    msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const override {
        return g_.RootMotionBlock(in, t0, t1, clips_);
    }
    void setId(uint32_t id) { id_ = id; }
    void setComponentFlags(uint32_t f) { componentFlags_ = f; }
    void setPresent(bool v) { present_ = v; }
    void setActorMatrix(const msm2::Mat4& m) { actor_ = m; }
    void setObject(const msm2::Mat4& transform, const msm2::Vec3& scale) { object_ = transform, scale_ = scale; }
    void setRoots(const msm2::animgraph::Graph::RootPose& frame, const msm2::animgraph::Graph::RootPose& fromStart) {
        frame_ = frame, fromStart_ = fromStart;
    }

private:
    uint32_t id_;
    msm2::animgraph::Graph& g_;
    const msm2::animgraph::Clips& clips_;
    const msm2::pose::Rig& rig_;
    bool present_ = true;
    uint32_t componentFlags_ = 0;
    msm2::Mat4 actor_ = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    msm2::Mat4 object_ = actor_;
    msm2::Vec3 scale_ = {1, 1, 1};
    msm2::animgraph::Graph::RootPose frame_{{0, 0, 0, 1}, {0, 0, 0}}, fromStart_{{0, 0, 0, 1}, {0, 0, 0}};
    std::unordered_set<uint32_t> played_;
    bool synced_ = true;
};

// The hero's graph through the host's SwingAnim (ported.h): its instance poses, root motion and frame roots.
class HeroActor final : public SyncedActor {
public:
    // blocks: the whole root motion record of an instance (SwingAnim has only the first pair: rootMotion); without it rootBlock is not hosted
    // (a SwingAnim::rootBlock would replace it).
    using BlockFn = std::function<msm2::pose::RootBlock(const msm2::animgraph::Instance&, float, float)>;
    // joints: the 0x28da300 sample of an instance at a time (SyncedActor::instancePose: the caller's graph knows which clips it has played, as
    // GraphSwingAnim::playedClips); without it the SwingAnim's playedPose answers.
    using PoseFn = std::function<msm2::pose::Pose(const msm2::animgraph::Instance&, float)>;
    HeroActor(uint32_t id, SwingAnim& anim, BlockFn blocks = {}, PoseFn joints = {})
        : id_(id), anim_(anim), blocks_(std::move(blocks)), joints_(std::move(joints)) {}
    uint32_t id() const override { return id_; }
    bool present() const override { return present_; }
    uint32_t componentFlags() const override { return componentFlags_; }
    bool graphSynced() const override { return synced_; }
    void setGraphSynced(bool v) override { synced_ = v; }
    msm2::animgraph::Graph& graph() override;
    msm2::Mat4 actorMatrix() const override { return actor_; }
    msm2::Mat4 objectTransform() const override { return object_; }
    msm2::Vec3 objectScale() const override { return scale_; }
    msm2::animgraph::Graph::RootPose frameRoot() const override;
    msm2::animgraph::Graph::RootPose rootFromStart() const override;
    msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const override;
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0, float t1) const override;
    msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const override;
    void setPresent(bool v) { present_ = v; }
    void setComponentFlags(uint32_t f) { componentFlags_ = f; }
    // The component's root blocks when the caller knows them (the engine's advance); else frameRoot / rootFromStart ask the SwingAnim.
    void setRoots(const msm2::animgraph::Graph::RootPose& frame, const msm2::animgraph::Graph::RootPose& fromStart) {
        frame_ = frame, fromStart_ = fromStart;
    }
    void setActorMatrix(const msm2::Mat4& m) { actor_ = m; }
    void setObject(const msm2::Mat4& transform, const msm2::Vec3& scale) { object_ = transform, scale_ = scale; }

private:
    uint32_t id_;
    SwingAnim& anim_;
    BlockFn blocks_;
    PoseFn joints_;
    bool synced_ = true;
    bool present_ = true;
    uint32_t componentFlags_ = 0;
    std::optional<msm2::animgraph::Graph::RootPose> frame_, fromStart_;
    msm2::Mat4 actor_ = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    msm2::Mat4 object_ = actor_;
    msm2::Vec3 scale_ = {1, 1, 1};
};

// A participant whose actor may leave: the real actor while it is the manager's, gone (Entity(&id) answers null, as MSM2's does once the entity left)
// after. The layer refreshes every participant's byte images before a manager call, a gone one's too, so the proxy keeps the transforms the actor last had.
// With pedId 0 and no real actor it is the absent guest of a move without a target (the creation adds an empty second participant).
struct ProxyActor final : SyncedActor {
    SyncedActor* real = nullptr;
    uint32_t pedId = 0;
    mutable msm2::Mat4 actor{}, object{};
    mutable msm2::Vec3 scale{1.0f, 1.0f, 1.0f};
    uint32_t id() const override { return pedId; }
    bool present() const override { return real != nullptr; }
    SyncedActor& r() const {
        if (!real) throw std::logic_error("ProxyActor: the manager asked a released participant's graph");
        return *real;
    }
    uint32_t componentFlags() const override { return real ? real->componentFlags() : 0; }
    bool graphSynced() const override { return real ? real->graphSynced() : true; }
    void setGraphSynced(bool v) override {
        if (real) real->setGraphSynced(v);
    }
    msm2::animgraph::Graph& graph() override { return r().graph(); }
    msm2::Mat4 actorMatrix() const override { return real ? actor = real->actorMatrix() : actor; }
    msm2::Mat4 objectTransform() const override { return real ? object = real->objectTransform() : object; }
    msm2::Vec3 objectScale() const override { return real ? scale = real->objectScale() : scale; }
    msm2::animgraph::Graph::RootPose frameRoot() const override {
        return real ? real->frameRoot() : msm2::animgraph::Graph::RootPose{{0, 0, 0, 1}, {0, 0, 0}};
    }
    msm2::animgraph::Graph::RootPose rootFromStart() const override {
        return real ? real->rootFromStart() : msm2::animgraph::Graph::RootPose{{0, 0, 0, 1}, {0, 0, 0}};
    }
    msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const override { return r().instancePose(in, t); }
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0, float t1) const override {
        return r().rootMotion(in, t0, t1);
    }
    msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const override { return r().rootBlock(in, t0, t1); }
};

// The move's anchor settings (the participant records and manager fields the move's packet sets).
struct SyncedSetup {
    int anchorKind = 0, anchorMode = 0, project = 0;  // manager +0xbb4 / +0xbb8 / +0xbbc
    int hostIndex = 1;                                // +0xc48: the participant the anchor follows
    uint32_t queryTag = 0;                            // +0xc4c: the tag QueryTag asks (answered false: see gaps)
    // AddGuest (0x369cf80) calls of the move, in order: the three values each appends to the guest list (entry +8, +0xc, +0x10).
    std::vector<std::array<uint32_t, 3>> guestEntries;
    // begin() joins and starts every guest at once. False: only the hero starts (the guests' records exist, unstarted) and the caller joins each guest
    // with join() when MSM2's state does (HeroStateMeleeSynced joins a guest when its clip is ready, frames after the hero's Start in the takes).
    bool joinGuests = true;
};

// The SyncedAnimManagerGamePrius a state fills (HeroStateMeleeSynced vf25, port/state/melee_synced.cpp ManagerDesc): the fields the component's creation
// reads (port/syncanim/init.cpp), the Prius constructor's defaults for the rest.
struct SyncedDescriptor {
    uint32_t animClass = 0;                      // +8 the hero's clip class
    int32_t kind = 1, mode = 2, project = 1;     // +0x20 / +0x24 / +0x28
    int32_t damageMode = 0;                      // +0x2c
    bool flag30 = true, flag38 = true;           // +0x30 / +0x38 (bytes)
    int32_t f48 = 3;                             // +0x48
    uint32_t actionF34 = 0;                      // 0x16ed1a0's argument
    std::vector<std::array<uint32_t, 3>> guests; // the guest list: entity id, clip class, sub-location (at most two are added)
    // The anchor a state writes to the new component's +0xc08 itself, after the tags and before the hero's Start (HeroStateMeleeIntoCollision vf25
    // 0x124c4c0: the place behind its target). Null: the creation's own (the owner's matrix).
    const msm2::Mat4* anchor = nullptr;
};

class HostSyncedAnim final : public msm2::syncanim::SyncedEnv {
public:
    // A graph tag the move sets on its participants' graphs (AddTag 0x369ce70): mode 0 every graph, 1 the hero's, 2 the guests'.
    struct Tag {
        uint32_t hash, value;
        uint8_t mode = 0;
    };
    // A participant of a move: the actor and the clip class it plays (the participant record's +0x3c).
    struct Member {
        SyncedActor* actor;
        uint32_t clipClass;
    };
    HostSyncedAnim();
    ~HostSyncedAnim() override;

    // MSM2's order for a move's start (HeroStateMeleeSynced's start): a zeroed 0xcb0 manager whose owner is the hero's entity, the
    // participant records (members[0] the hero, kind 0; the guests kinds 1 and 2), AddGuest for setup.guestEntries, AddTag for each tag,
    // Start(hero), then (setup.joinGuests) for each guest Join + Start. The caller's graphs hold the participants' requested classes before this
    // call (the host never requests: docs/log/claude-syncanim.md "Host interface").
    void begin(std::span<const Member> members, std::span<const Tag> tags, const SyncedSetup& setup = {});
    // The engine's creation order for a state's manager (HeroStateMeleeSynced vf25): a zeroed 0xcb0 manager, the component's creation from the Prius
    // (GameInit 0x16ec130: the settings, the participants from the guest list, the owner's matrix as the anchor), 0x16ed1a0, the tags (AddTag), then the
    // hero's Start. members: the hero, then one actor per participant the creation adds (the guest list's size, at most two, or one absent guest
    // for an empty list: a ProxyActor without a real actor). A guest joins later with join(index).
    void create(std::span<const Member> members, const SyncedDescriptor& d, std::span<const Tag> tags);
    // 0x16ed4f0 / 0x16ed1b0: the game component's guest flags and detach.
    void guestFlags(bool b0, bool b1, bool b2);
    void detach();
    // 0x36a0cf0 (the handler the creation registers for the SyncedAnimSetAnchorTypeEvent, 0xc5c71e93): the event of the hero's clip as the engine's event
    // system hands it to the manager during play; the change it carries is queued and the next update applies it.
    void anchorEvent(const msm2::animgraph::ClipEvent& ev);
    // Join + Start of guest `index` (1 or 2) on a running move: the manager's Join (0x369d2e0) then Start(guest id). begin() does this for every guest
    // unless SyncedSetup::joinGuests is false. request: called between the two, where the guest's own state requests its class (BotStateSyncedHitReact's
    // OnEnter 0x888980: Join, the class request, Start): Join's tags are on the guest's graph before the class picks its clip.
    void join(size_t index, const std::function<void()>& request = {});
    // One frame of the hero state (before the hero's own graph advance): Update(m, dt).
    void update(float dt);
    // SyncedAnimSystem 0x36a5c60's step of the manager right before the frame's graph advance (0x36a1120): the guests' rates follow the hero's, and a step that
    // reaches an impact event of the hero's clip lands the participants' clips on it (ImpactRate; the next update sets the rates back).
    void preUpdate(float dt);
    // Adopts a manager image (for the tests): the bytes are copied, the owner pointer and every participant's id and handle are set
    // to this layer's (members[i] is participant i); `count` participants. Nothing is called.
    void adopt(std::span<const uint8_t> image, std::span<const Member> members);

    // The manager image (0xcb0 bytes). Pointers inside it are this layer's.
    msm2::syncanim::SyncedAnimManager& manager() { return *m_; }
    const msm2::syncanim::SyncedAnimManager& manager() const { return *m_; }
    // The push-apart's tunables (SyncedEnv::push).

    // The queries the hero state and the guests make (ids are the entity ids); each is the ported function.
    bool isPlaying(uint32_t id);
    float rate(uint32_t id, uint8_t which);
    msm2::Mat4 locator(uint32_t id, uint8_t which);
    msm2::Mat4 xformCopyOf(uint32_t id);  // the participant's placed transform after the update (the guest's world transform)
    bool allows(uint32_t id, uint32_t mask);
    bool windowOpen(uint32_t id);
    void release(uint32_t id);
    void queueAnchor(int kind, int mode, const uint8_t* change);
    void markGuestDone(uint32_t id);
    void markPendingJoin(uint32_t id);
    // 0x369f210: the participant's root travel this frame, facing and up (each may be null).
    void motion(uint32_t id, msm2::Vec3* travel, msm2::Vec3* facing, msm2::Vec3* up);
    // The guest list AddGuest filled (a SyncedAnimManagerGamePrius's array of 0x18-byte entries; the host keeps it).
    const std::deque<std::array<uint8_t, 0x18>>& guestList() const { return guestList_; }
    // The solved anchor (+0xc08).
    const msm2::Mat4& anchor() const { return m_->anchor; }
    // The same words for a state that rewrites them every frame (HeroStateMeleeIntoCollision's update 0x124d8e0).
    uint8_t* anchorWords() { return reinterpret_cast<uint8_t*>(&m_->anchor); }
    // 0x36a0340 (the sync anchor of participant `id`, what the finisher camera's mover asks the manager for): see msm2/synced_anim.h SyncAnchor. The participants'
    // actor matrices and object positions are the SyncedActors' (set them before the call).
    msm2::Mat4 syncAnchor(uint32_t id, bool flagA, bool flagB);
    // The anchor modifier component the engine's factory makes for a state (HeroStateMeleeSynced vf25: 0x28a42c0(entity, SAAMFixedDistance, prius {window
    // start, window end, horizontal, vertical})): SAAMFixedDistance on the owner entity (port/syncanim/modifier.cpp). The manager must have its component
    // handle (create()). The solve (SolveAnchor's last step) iterates the live modifiers through IterBegin / IterNext; update() runs the components'
    // per-frame update (FixedDistanceUpdate) before the manager's own.
    void addFixedDistance(const float (&prius)[4]);
    size_t modifierCount() const;  // live modifier components
    // The modifier's image (the 0xb0-byte component) at index i of the live ones, for the tests.
    const uint8_t* modifierImage(size_t i) const;

    // ---- msm2::syncanim::SyncedEnv (public for the manager's calls) ---------------------------------------------------------------
    void* Resolve(const uint32_t* handle) override;
    uint32_t GraphHandle(void* component, int slot) override;
    const uint8_t* LookupOwner(uint32_t handle) override;
    uint32_t InstanceHandle(void* component, uint32_t layer) override;
    void SetGraphTag(void* graph, uint32_t hash, uint32_t value) override;
    msm2::Mat4 JointMatrix(const uint8_t* owner, const void* actorObject, float t, uint32_t joint) override;
    void SetSyncFlag(void* component, uint32_t v) override;
    void IterBegin(const void* list, msm2::syncanim::ComponentIter* it, uint32_t cls) override;
    void IterNext(msm2::syncanim::ComponentIter* it) override;
    void SetComponentTag(void* component, uint32_t hash, uint32_t value) override;
    const uint8_t* CurrentInstance(void* component, uint32_t layer) override;
    void SetClipRate(void* component, float rate) override;
    void ReleaseGraph(void* component, uint8_t flag) override;
    const uint8_t* Entity(const uint32_t* id) override;
    float LayerDuration(void* component, int layer) override;
    float LayerRate(void* component, int layer) override;
    void SetLayerTime(void* component, float t) override;
    float LayerTime(void* component, int layer) override;
    msm2::syncanim::EventList ConfigBegin(const uint8_t* entity, const uint8_t* owner, float limit) override;
    uint32_t EventsOfType(const uint8_t* owner, const uint8_t** data, const uint8_t* actorObject, float limit, uint32_t hash) override;
    const uint8_t* EventBegin(msm2::syncanim::EventClass cls, const uint8_t* payload) override;
    void EventEnd(msm2::syncanim::EventClass cls, const uint8_t* object) override;
    void SamplePose(const uint8_t* owner, float t, uint8_t* out) override;
    uint8_t* AppendEntry(void* prius) override;
    void OrientationHints(msm2::syncanim::SyncedAnimManager& m) override;
    void* ComponentFromList(const void* list, uint32_t cls) override;
    void* ComponentFromTable(const void* table, uint32_t cls) override;
    bool QueryTag(void* component, uint32_t tag) override;
    msm2::Mat4 ActorMatrix(const uint8_t* entity) override;
    bool PlatformQuery(msm2::Vec3* out) override;
    msm2::Vec3 PlatformPoint(void* platform, const msm2::Vec3& p) override;
    msm2::Vec3 PlatformDir(void* platform, const msm2::Vec3& p, const msm2::Vec3& d) override;
    float ConfigRange(const uint8_t* entity, const uint8_t* owner, uint32_t hash) override;
    void RootDelta(void* component, uint8_t* block, float t0, float t1) override;
    float StateDt(const msm2::syncanim::SyncedAnimManager& m) override;
    msm2::Vec3 ActorPosition(const msm2::syncanim::SyncedAnimManager& m) override;
    void* ComponentFromListB(const void* list, uint32_t cls) override;
    bool Faa950(void* comp, float* out) override;
    float E28a5370(const uint8_t* ownerEntity) override;
    msm2::Vec3 Afa230(void* comp, float f, const msm2::Vec3& in) override;
    msm2::Vec3 E9d9a60(void* comp) override;
    void* E3f6410() override;
    void* E3675360() override;
    void* E3675a90(void* comp, void* key) override;
    const uint8_t* E3f68c0() override;
    const uint8_t* E3f5ba0() override;
    bool E3674f80(void* comp, uint32_t v) override;
    msm2::Vec3 E8a2e70(void* comp) override;
    uint64_t E354cbb0(void* comp) override;
    msm2::Vec3 E3f8490(const msm2::Vec3& a, const msm2::Vec3& b, uint64_t x, uint32_t y) override;
    const uint8_t* GuestEntry(const void* prius, uint32_t index) override;
    void LocationJoint(uint8_t* location, const uint8_t* actorObject, uint32_t sub) override;
    void AddHandler(uint32_t handlerRva, uint32_t id, uint32_t flags) override;
    bool EventIgnored(const uint8_t* event) override;
    void ModifierInit(void* mod, const msm2::syncanim::SyncedAnimManager* m, const msm2::Mat4* anchor, void* owner) override;
    const msm2::Mat4* ModifierSolve(void* mod, float dt, const msm2::syncanim::SyncedAnimManager* m, const msm2::Mat4* anchor,
                                    void* owner) override;

private:
    struct Part;
    struct InstImage;
    struct Modifier;
    Part& part(size_t i) const;
    Part* partOfEntity(const uint8_t* ent) const;      // by the entity record, its list (+0x58) or table (+0x80)
    Part* partOfComponent(const void* comp) const;
    Part* partById(uint32_t id) const;
    InstImage* instOf(const uint8_t* owner) const;
    InstImage& image(Part& p, const msm2::animgraph::Instance& in);
    void refresh();  // the byte images from the actors
    void install(std::span<const Member> members);

    std::unique_ptr<msm2::syncanim::SyncedAnimManager> m_;
    std::vector<std::unique_ptr<Part>> parts_;
    std::deque<std::vector<uint64_t>> eventStore_;                           // event lists of the current manager call
    std::unordered_map<const uint8_t*, const msm2::animgraph::ClipEvent*> payloads_;  // definition + 8 -> its event
    alignas(16) uint8_t eventObject_[0x200] = {};
    std::deque<std::array<uint8_t, 0x18>> guestList_;
    std::vector<std::unique_ptr<Modifier>> mods_;  // the owner entity's anchor modifier components, in creation order (destroyed ones stay, flagged)
    msm2::Mat4 modOut_{};                          // ModifierSolve's result
    std::deque<std::vector<uint64_t>> anchorBlocks_;  // the SetAnchorType events' blend objects
    float dt_ = 0.0f;
};

}  // namespace msm2host
