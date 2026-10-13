// The host of SyncedAnimManagerGame (syncanim_host.h). Every byte image below is only what the ported code reads in place; each
// field names the exe offset (docs/log/claude-syncanim.md "Raw-memory views").
#include "syncanim_host.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/assets.h"
#include "ported.h"

namespace msm2host {
namespace {

using msm2::Mat4;
using msm2::Vec3;
namespace sa = msm2::syncanim;
namespace ag = msm2::animgraph;

[[noreturn]] void NotHosted(const std::string& what) { throw std::logic_error("HostSyncedAnim: " + what + " is not hosted"); }

constexpr uint32_t kInvalidHandle = 0x80000007u;  // 0x28d2480's answer for a layer without an instance
// Component classes the manager looks up on an entity (ClassInfo RVAs). Only the synced component exists in the host; the others
// answered null in every recorded update (dev/syncanim-env-1: 0xc22cdf0 the platform component, the vf12 ground components
// 0xb215ce0 0xae90720 0xb1e7120 0xae76ea0 0xc22b320 0xc247f40, vf10's 0xb87e170): the host has none of those components.
constexpr uint32_t kMissingClasses[] = {0xc22cdf0, 0xb215ce0, 0xae90720, 0xb1e7120, 0xae76ea0, 0xc22b320, 0xc247f40, 0xb87e170, 0xc22e2c0};
// The clip event types the manager reads from a participant's event list (clip_ranges.cpp).
constexpr uint32_t kEventTypes[] = {0x89565fe0, 0x0948fe0d, 0xa469793b, 0x2bb08463, 0x3f0578ae, 0x6cbf87d9,
                                    0xf31c709e, 0x737a70ab, 0x5c8c0ec0, 0xc5c71e93, 0x5dd4e5a5};

template <class T> void Put(uint8_t* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template <class T> T Get(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

}  // namespace

// ---- HeroActor -----------------------------------------------------------------------------------------------------------------
ag::Graph& HeroActor::graph() { return anim_.heroGraph(); }
ag::Graph::RootPose HeroActor::frameRoot() const {
    if (frame_) return *frame_;
    const ag::Instance* in = anim_.heroGraph().Current(0);
    return in != nullptr ? anim_.frameRoot(*in) : ag::Graph::RootPose{{0, 0, 0, 1}, {0, 0, 0}};
}
ag::Graph::RootPose HeroActor::rootFromStart() const { return fromStart_ ? *fromStart_ : anim_.rootFromStart(); }
msm2::pose::Pose HeroActor::instancePose(const ag::Instance& in, float t) const { return joints_ ? joints_(in, t) : anim_.playedPose(in, t); }
ag::Graph::RootPose HeroActor::rootMotion(const ag::Instance& in, float t0, float t1) const { return anim_.rootMotion(in, t0, t1); }
msm2::pose::RootBlock HeroActor::rootBlock(const ag::Instance& in, float t0, float t1) const {
    if (!blocks_) NotHosted("the hero's root motion record beyond its first pair (SwingAnim has no rootBlock)");
    return blocks_(in, t0, t1);
}

// ---- the participants' byte images ------------------------------------------------------------------------------------------------
struct HostSyncedAnim::InstImage {
    alignas(16) uint8_t b[0x440] = {};  // an anim instance record (what 0x28b6720 and 0x28cc1a0 return)
    Part* part = nullptr;
    uint32_t handle = 0;  // the Graph's instance handle
};

struct HostSyncedAnim::Part {
    SyncedActor* actor = nullptr;
    size_t index = 0;
    alignas(16) uint8_t ent[0x100] = {};   // the entity record (an Actor)
    alignas(16) uint8_t obj[0x100] = {};   // its actor object
    alignas(16) uint8_t comp[0x700] = {};  // its synced anim component
    uint32_t syncValue = 0;                // the instance records' +0x42c (SetSyncFlag's value; the Graph has no such field)
    std::map<uint32_t, std::unique_ptr<InstImage>> insts;
};

// An anchor modifier component (SAAMFixedDistance, 0xb0 bytes: msm2/synced_anim.h); dead once the exe's 0x29ba570 would have destroyed it.
struct HostSyncedAnim::Modifier {
    alignas(16) uint8_t b[sa::kFixedDistanceSize] = {};
    bool dead = false;
};

HostSyncedAnim::HostSyncedAnim() : m_(std::make_unique<sa::SyncedAnimManager>()) { std::memset(m_->raw, 0, sizeof m_->raw); }
HostSyncedAnim::~HostSyncedAnim() = default;

HostSyncedAnim::Part& HostSyncedAnim::part(size_t i) const { return *parts_.at(i); }

HostSyncedAnim::Part* HostSyncedAnim::partOfEntity(const uint8_t* e) const {
    for (const auto& p : parts_)
        if (e == p->ent || e == p->ent + 0x58 || e == p->ent + 0x80) return p.get();
    return nullptr;
}

HostSyncedAnim::Part* HostSyncedAnim::partOfComponent(const void* c) const {
    for (const auto& p : parts_)
        if (c == p->comp) return p.get();
    NotHosted("a component that is none of the participants'");
}

HostSyncedAnim::Part* HostSyncedAnim::partById(uint32_t id) const {
    for (const auto& p : parts_)
        if (p->actor->id() == id && p->actor->present()) return p.get();
    return nullptr;
}

HostSyncedAnim::InstImage* HostSyncedAnim::instOf(const uint8_t* owner) const {
    if (owner == nullptr) return nullptr;
    for (const auto& p : parts_)
        for (const auto& [h, ii] : p->insts)
            if (owner == ii->b) return ii.get();
    NotHosted("an owner record that is no instance image of this host");
}

// The instance record of a Graph instance: +4 flags, +0x3f4 phase, +0x400 duration, +0x404 rate, +0x42c the sync value, +0x50 the
// graph token SetGraphTag gets back (flag bit 25 and byte +0x36c are 0 so 0x369d460 takes +0x50), +0x36c the pin count.
HostSyncedAnim::InstImage& HostSyncedAnim::image(Part& p, const ag::Instance& in) {
    auto& slot = p.insts[in.handle];
    if (!slot) {
        slot = std::make_unique<InstImage>();
        slot->part = &p;
        slot->handle = in.handle;
    }
    uint8_t* b = slot->b;
    Put<uint32_t>(b + 4, in.flags & ~0x2000000u);
    Put<uint64_t>(b + 0x50, uint64_t(reinterpret_cast<uintptr_t>(b)));
    Put<float>(b + 0x3f4, in.phase);
    Put<float>(b + 0x400, in.duration);
    Put<float>(b + 0x404, in.rate);
    Put<uint32_t>(b + 0x42c, p.syncValue);
    return *slot;
}

namespace {
uint32_t Encode(size_t part, uint32_t h) { return (uint32_t(part + 1) << 24) | (h & 0xffffffu); }
}  // namespace

void HostSyncedAnim::refresh() {
    for (const auto& pp : parts_) {
        Part& p = *pp;
        SyncedActor& a = *p.actor;
        // entity record: +0 the actor object, +8 (ushort) and +0xc the id parts, +0x88 the selector (above 0: the component table)
        std::memset(p.ent, 0, sizeof p.ent);
        Put<uint64_t>(p.ent, uint64_t(reinterpret_cast<uintptr_t>(p.obj)));
        const uint32_t id = a.id();
        Put<uint16_t>(p.ent + 8, uint16_t((id >> 20) & 0x7ffu));
        Put<uint32_t>(p.ent + 0xc, id & 0xfffffu);
        Put<uint16_t>(p.ent + 0x88, 1);
        // actor object: +0 the world transform (basis rows scaled), +0x5f the dead flag (0), +0x70 the scale
        std::memset(p.obj, 0, sizeof p.obj);
        Put<Mat4>(p.obj, a.objectTransform());
        Put<Vec3>(p.obj + 0x70, a.objectScale());
        // anim component: +0x48 the component flags (SyncedActor::componentFlags), +0x538 / +0x5b0 the root
        // blocks (0x78 bytes: byte 0, then pairs of a quaternion and a point at +4 / +0x14, +0x24 / +0x34, +0x40 / +0x50, +0x5c / +0x6c;
        // only the first pair is hosted, the others hold the identity ResetBlock leaves)
        std::memset(p.comp, 0, sizeof p.comp);
        Put<uint32_t>(p.comp + 0x1c, uint32_t(p.index + 1));  // the component's handle (the participant records' handle, Resolve)
        Put<uint32_t>(p.comp + 0x48, a.componentFlags());
        // +0x74 bit 9: the graph's synced flag (SyncedActor::graphSynced; ReleaseGraph sets / clears it)
        Put<uint32_t>(p.comp + 0x74, a.graphSynced() ? 0x200u : 0u);
        const auto block = [&](size_t off, const ag::Graph::RootPose& r) {
            uint8_t* blk = p.comp + off;
            Put<msm2::Quat>(blk + 4, r.q);
            Put<Vec3>(blk + 0x14, r.t);
            Put<float>(blk + 0x30, 1.0f);
            Put<float>(blk + 0x4c, 1.0f);
            Put<float>(blk + 0x68, 1.0f);
        };
        block(0x538, a.frameRoot());
        block(0x5b0, a.rootFromStart());
        // the instance records the graph holds now: refreshed lazily by image() when the manager looks one up
        p.insts.clear();
    }
    // The owner's component list block (entity +0x58) counts its slots at +0x18: the anchor modifier components.
    if (!parts_.empty()) Put<uint16_t>(parts_[0]->ent + 0x70, uint16_t(mods_.size()));
    eventStore_.clear();
    payloads_.clear();
    anchorBlocks_.clear();
}

void HostSyncedAnim::install(std::span<const Member> members) {
    parts_.clear();
    mods_.clear();
    for (size_t i = 0; i < members.size(); ++i) {
        auto p = std::make_unique<Part>();
        p->actor = members[i].actor;
        p->index = i;
        parts_.push_back(std::move(p));
    }
    m_->owner = parts_.empty() ? nullptr : parts_[0]->ent;
}

void HostSyncedAnim::begin(std::span<const Member> members, std::span<const Tag> tags, const SyncedSetup& setup) {
    if (members.empty() || members.size() > size_t(sa::kMaxParticipants)) NotHosted("a move with " + std::to_string(members.size()) + " participants");
    std::memset(m_->raw, 0, sizeof m_->raw);
    install(members);
    sa::SyncedAnimManager& m = *m_;
    m.owner = parts_[0]->ent;
    m.count = int32_t(members.size());
    for (size_t i = 0; i < members.size(); ++i) {
        sa::Participant& r = m.part[i];
        r.id = members[i].actor->id();
        r.handle = uint32_t(i + 1);
        r.kind = uint32_t(i);
        r.layer = members[i].clipClass;
    }
    m.cacheIndex = -1;
    m.kindOverride = m.modeOverride = -1;
    m.kind = setup.anchorKind, m.mode = setup.anchorMode, m.project = setup.project;
    m.reqKind = setup.anchorKind, m.reqMode = setup.anchorMode;
    m.hostIndex = setup.hostIndex;
    m.c4c = setup.queryTag;
    m.flags = 0x10;
    float one = 1.0f;
    std::memcpy(m.raw + 0x18, &one, 4);  // the manager's time scale (State_Dt multiplies by it)
    refresh();
    guestList_.clear();
    for (const auto& g : setup.guestEntries) sa::AddGuest(this, g[0], g[1], g[2], *this);
    for (const Tag& t : tags) sa::AddTag(m, t.hash, t.value, t.mode, *this);
    sa::Start(m, m.part[0].id, *this);
    if (setup.joinGuests)
        for (size_t i = 1; i < members.size(); ++i) join(i);
}

void HostSyncedAnim::create(std::span<const Member> members, const SyncedDescriptor& d, std::span<const Tag> tags) {
    const size_t guests = std::min<size_t>(d.guests.size(), 2);
    const size_t want = 1 + (guests == 0 ? 1 : guests);
    if (members.size() != want) NotHosted("a creation with " + std::to_string(members.size()) + " participants for " + std::to_string(want));
    std::memset(m_->raw, 0, sizeof m_->raw);
    install(members);
    sa::SyncedAnimManager& m = *m_;
    m.owner = parts_[0]->ent;
    const float one = 1.0f;
    std::memcpy(m.raw + 0x18, &one, 4);  // the manager's time scale (State_Dt multiplies by it)
    m.handle = 0x77;
    alignas(16) uint8_t prius[0x80] = {};
    sa::PriusDefaults(prius);
    Put<uint32_t>(prius + 8, d.animClass);
    Put<int32_t>(prius + 0x20, d.kind);
    Put<int32_t>(prius + 0x24, d.mode);
    Put<int32_t>(prius + 0x28, d.project);
    Put<int32_t>(prius + 0x2c, d.damageMode);
    Put<uint8_t>(prius + 0x30, d.flag30 ? 1 : 0);
    Put<uint8_t>(prius + 0x38, d.flag38 ? 1 : 0);
    Put<int32_t>(prius + 0x48, d.f48);
    guestList_.clear();
    for (const auto& g : d.guests) sa::AddGuest(this, g[0], g[1], g[2], *this);
    Put<uint32_t>(prius + 0x18, uint32_t(guestList_.size()));
    refresh();
    sa::GameInit(m, sa::PriusView{prius}, *this);
    sa::SetActionF34(m, d.actionF34);
    for (const Tag& t : tags) sa::AddTag(m, t.hash, t.value, t.mode, *this);
    if (d.anchor) m.anchor = *d.anchor;
    sa::Start(m, m.part[0].id, *this);
}

void HostSyncedAnim::guestFlags(bool b0, bool b1, bool b2) {
    refresh();
    sa::GuestFlags(*m_, b0, b1, b2, *this);
}
void HostSyncedAnim::detach() {
    refresh();
    sa::Detach(*m_, *this);
}
void HostSyncedAnim::anchorEvent(const msm2::animgraph::ClipEvent& ev) {
    refresh();
    const uint8_t* key = reinterpret_cast<const uint8_t*>(&ev);
    payloads_[key] = &ev;
    const uint8_t* object = EventBegin(sa::EventClass::SetAnchorType, key);
    sa::OnAnchorEvent(*m_, object, *this);
    EventEnd(sa::EventClass::SetAnchorType, object);
    payloads_.erase(key);
}

const uint8_t* HostSyncedAnim::GuestEntry(const void*, uint32_t index) {
    if (index >= guestList_.size()) NotHosted("a guest list entry past the list");
    return guestList_[index].data();
}
void HostSyncedAnim::LocationJoint(uint8_t*, const uint8_t*, uint32_t) { NotHosted("a participant's sub-location (a GTA ped has none)"); }
void HostSyncedAnim::AddHandler(uint32_t, uint32_t, uint32_t) {}  // the engine's event registrations: the host delivers the events itself
bool HostSyncedAnim::EventIgnored(const uint8_t*) { return false; }

void HostSyncedAnim::join(size_t index, const std::function<void()>& request) {
    if (index == 0 || index >= parts_.size()) NotHosted("a join of participant " + std::to_string(index));
    refresh();
    sa::Join(*m_, parts_[index]->ent, nullptr, *this);
    if (request) request();  // the instance records are looked up lazily (image()): the new instance needs no refresh
    sa::Start(*m_, m_->part[index].id, *this);
}

void HostSyncedAnim::adopt(std::span<const uint8_t> image, std::span<const Member> members) {
    if (image.size() != sizeof m_->raw) NotHosted("a manager image of another size");
    install(members);
    std::memcpy(m_->raw, image.data(), image.size());
    m_->owner = parts_[0]->ent;
    for (size_t i = 0; i < members.size() && int32_t(i) < sa::kMaxParticipants; ++i) {
        m_->part[i].id = members[i].actor->id();
        m_->part[i].handle = uint32_t(i + 1);
    }
    refresh();
}

void HostSyncedAnim::update(float dt) {
    refresh();
    dt_ = dt;
    for (const auto& mod : mods_)
        if (!mod->dead && !sa::FixedDistanceUpdate(mod->b, dt, *this)) mod->dead = true;
    sa::Update(*m_, dt, *this);
}

void HostSyncedAnim::preUpdate(float dt) {
    refresh();
    sa::PreUpdate(*m_, dt, *this);
}

Mat4 HostSyncedAnim::syncAnchor(uint32_t id, bool flagA, bool flagB) {
    refresh();
    return sa::SyncAnchor(*m_, id, flagA, flagB, *this);
}
bool HostSyncedAnim::isPlaying(uint32_t id) { return sa::IsPlaying(*m_, int(id)); }
float HostSyncedAnim::rate(uint32_t id, uint8_t which) { return sa::Rate(*m_, int(id), which); }
Mat4 HostSyncedAnim::locator(uint32_t id, uint8_t which) { return sa::Locator(*m_, int(id), which); }
Mat4 HostSyncedAnim::xformCopyOf(uint32_t id) { return sa::XformCopyOf(*m_, int(id)); }
bool HostSyncedAnim::allows(uint32_t id, uint32_t mask) {
    refresh();
    return sa::Allows(*m_, int(id), mask, *this);
}
bool HostSyncedAnim::windowOpen(uint32_t id) {
    refresh();
    return sa::WindowOpen(*m_, int(id), *this);
}
void HostSyncedAnim::release(uint32_t id) {
    refresh();
    sa::Release(*m_, int(id), *this);
}
void HostSyncedAnim::queueAnchor(int kind, int mode, const uint8_t* change) { sa::QueueAnchor(*m_, kind, mode, change); }
void HostSyncedAnim::markGuestDone(uint32_t id) { sa::MarkGuestDone(*m_, int(id)); }
void HostSyncedAnim::markPendingJoin(uint32_t id) { sa::MarkPendingJoin(*m_, int(id)); }
void HostSyncedAnim::motion(uint32_t id, Vec3* travel, Vec3* facing, Vec3* up) {
    refresh();
    sa::Motion(*m_, int(id), travel, facing, up, *this);
}

// ---- SyncedEnv: entities and components ------------------------------------------------------------------------------------------
const uint8_t* HostSyncedAnim::Entity(const uint32_t* id) {
    Part* p = partById(*id);
    return p != nullptr ? p->ent : nullptr;
}

void* HostSyncedAnim::Resolve(const uint32_t* handle) {
    if (*handle != 0 && *handle == m_->handle) return m_.get();  // the manager's own component handle (create())
    const uint32_t i = *handle - 1;  // the participant records' handles are index + 1 (begin / adopt)
    if (i >= parts_.size() || !parts_[i]->actor->present()) return nullptr;
    return parts_[i]->comp;
}

namespace {
bool Missing(uint32_t cls) {
    for (uint32_t c : kMissingClasses)
        if (c == cls) return true;
    return false;
}
}  // namespace

void* HostSyncedAnim::ComponentFromList(const void* list, uint32_t cls) {
    Part* p = partOfEntity(static_cast<const uint8_t*>(list));
    if (cls == sa::kSyncedManagerBase) return p != nullptr && p == parts_[0].get() ? m_.get() : nullptr;  // the manager is a component of its owner entity
    if (cls == sa::kSyncedAnimComponent) return p != nullptr && p->actor->present() ? p->comp : nullptr;
    if (Missing(cls)) return nullptr;
    NotHosted("a component of class 0x" + std::to_string(cls));
}
void* HostSyncedAnim::ComponentFromTable(const void* table, uint32_t cls) { return ComponentFromList(table, cls); }
void* HostSyncedAnim::ComponentFromListB(const void* list, uint32_t cls) {
    if (Missing(cls)) return nullptr;
    (void)list;
    NotHosted("a component of class 0x" + std::to_string(cls));
}

// 0x28cb870: the takes' answer in all 677 recorded updates is false (the tag the manager asks for is not on the owner's graph state).
bool HostSyncedAnim::QueryTag(void*, uint32_t) { return false; }

// The component iterator over the owner's anchor modifiers: slot k of the list block (its count at +0x18 is refresh()'s) holds modifier k; destroyed ones are
// skipped. The recorded takes' owners have none (finisher-feel-3 / -4: no SAAM component is created in any of their 27 moves); only CarryUp's move makes one.
void HostSyncedAnim::IterBegin(const void* list, sa::ComponentIter* it, uint32_t cls) {
    if (cls != sa::kAnchorModifierClass) NotHosted("a component iteration of class 0x" + std::to_string(cls));
    *it = {};
    it->block = static_cast<const uint8_t*>(list);
    it->index = uint16_t(mods_.size());
    for (size_t k = 0; k < mods_.size(); ++k)
        if (!mods_[k]->dead) {
            it->index = uint16_t(k);
            it->current = mods_[k]->b;
            return;
        }
}
void HostSyncedAnim::IterNext(sa::ComponentIter* it) {
    const size_t from = size_t(it->index) + 1;
    it->current = nullptr;
    it->index = uint16_t(mods_.size());
    for (size_t k = from; k < mods_.size(); ++k)
        if (!mods_[k]->dead) {
            it->index = uint16_t(k);
            it->current = mods_[k]->b;
            return;
        }
}

void HostSyncedAnim::ModifierInit(void* mod, const sa::SyncedAnimManager* m, const Mat4*, void*) {
    uint8_t* const b = static_cast<uint8_t*>(mod);
    if (!sa::FixedDistanceInit(b, const_cast<sa::SyncedAnimManager&>(*m), *this))
        for (const auto& mm : mods_)
            if (mm->b == b) mm->dead = true;  // the exe destroys it (0x29ba570); the solve step still runs on it this once
}
const Mat4* HostSyncedAnim::ModifierSolve(void* mod, float, const sa::SyncedAnimManager* m, const Mat4* anchor, void* owner) {
    modOut_ = sa::FixedDistanceSolve(static_cast<const uint8_t*>(mod), *m, *anchor, static_cast<const uint8_t*>(owner));
    return &modOut_;
}

void HostSyncedAnim::addFixedDistance(const float (&prius)[4]) {
    if (parts_.empty() || m_->handle == 0) NotHosted("an anchor modifier on a manager without its component (create() gives it)");
    refresh();
    auto mod = std::make_unique<Modifier>();
    Put<uint64_t>(mod->b + sa::kFixedDistanceEntity, uint64_t(reinterpret_cast<uintptr_t>(parts_[0]->ent)));
    sa::FixedDistanceCreate(mod->b, prius, *this);
    mods_.push_back(std::move(mod));
    refresh();
}
size_t HostSyncedAnim::modifierCount() const {
    size_t n = 0;
    for (const auto& m : mods_) n += !m->dead;
    return n;
}
const uint8_t* HostSyncedAnim::modifierImage(size_t i) const {
    for (const auto& m : mods_)
        if (!m->dead && i-- == 0) return m->b;
    return nullptr;
}

// ---- the graph: instances, tags, clocks --------------------------------------------------------------------------------------------
uint32_t HostSyncedAnim::GraphHandle(void* component, int slot) {
    Part* p = partOfComponent(component);
    const ag::Instance* in = p->actor->graph().Current(slot);
    return in != nullptr ? Encode(p->index, in->handle) : kInvalidHandle;
}

const uint8_t* HostSyncedAnim::LookupOwner(uint32_t handle) {
    if (handle == kInvalidHandle) return nullptr;
    const size_t pi = (handle >> 24) - 1;
    if (pi >= parts_.size()) return nullptr;
    Part& p = *parts_[pi];
    const ag::Instance* in = p.actor->graph().ByHandle(handle & 0xffffffu);
    return in != nullptr ? image(p, *in).b : nullptr;
}

uint32_t HostSyncedAnim::InstanceHandle(void* component, uint32_t layer) {
    Part* p = partOfComponent(component);
    const ag::Instance* in = p->actor->graph().CurrentOf(layer);
    return in != nullptr ? Encode(p->index, in->handle) : kInvalidHandle;
}

const uint8_t* HostSyncedAnim::CurrentInstance(void* component, uint32_t layer) {
    Part* p = partOfComponent(component);
    const ag::Instance* in = p->actor->graph().CurrentOf(layer);
    return in != nullptr ? image(*p, *in).b : nullptr;
}

void HostSyncedAnim::SetGraphTag(void* graph, uint32_t hash, uint32_t value) {
    const uint8_t* g = static_cast<const uint8_t*>(graph);
    for (const auto& p : parts_)
        for (const auto& [h, ii] : p->insts)
            if (g == ii->b || g == ii->b + 0x58) {
                p->actor->graph().SetTag(hash, value);
                return;
            }
    NotHosted("a graph that is none of the participants' instances");
}

void HostSyncedAnim::SetComponentTag(void* component, uint32_t hash, uint32_t value) {
    partOfComponent(component)->actor->graph().SetTag(hash, value);
}

void HostSyncedAnim::SetSyncFlag(void* component, uint32_t v) { partOfComponent(component)->syncValue = v; }

void HostSyncedAnim::SetClipRate(void* component, float rate) { partOfComponent(component)->actor->graph().SetRate(rate, 0); }

// 0x28d3e60(graph = component + 0x70, flag): acts only when graph +4 bit 9 differs from the flag: sets it to the flag, then clears (flag 1) or sets (flag 0)
// the 0x20000000 bit of every instance the graph's layers hold, which the actor mirrors (SyncedActor::setGraphSynced).
void HostSyncedAnim::ReleaseGraph(void* component, uint8_t flag) {
    Part* p = partOfComponent(component);
    uint32_t f = Get<uint32_t>(p->comp + 0x74);
    if (uint8_t(f >> 9 & 1) == flag) return;
    Put<uint32_t>(p->comp + 0x74, (f & ~0x200u) | uint32_t(flag) << 9);
    p->actor->setGraphSynced(flag != 0);
}

float HostSyncedAnim::LayerTime(void* component, int layer) {
    const ag::Instance* in = partOfComponent(component)->actor->graph().Current(layer);
    if (in == nullptr) NotHosted("LayerTime of a layer without an instance");
    return in->Time();
}
float HostSyncedAnim::LayerDuration(void* component, int layer) {
    const ag::Instance* in = partOfComponent(component)->actor->graph().Current(layer);
    if (in == nullptr) NotHosted("LayerDuration of a layer without an instance");
    return in->duration;
}
float HostSyncedAnim::LayerRate(void* component, int layer) {
    const ag::Instance* in = partOfComponent(component)->actor->graph().Current(layer);
    if (in == nullptr) NotHosted("LayerRate of a layer without an instance");
    return in->rate;
}
void HostSyncedAnim::SetLayerTime(void* component, float t) { partOfComponent(component)->actor->graph().SetLayerTime(0, t); }

// ---- poses and root motion -------------------------------------------------------------------------------------------------------
Mat4 HostSyncedAnim::JointMatrix(const uint8_t* owner, const void*, float t, uint32_t joint) {
    InstImage* ii = instOf(owner);
    const ag::Instance* in = ii->part->actor->graph().ByHandle(ii->handle);
    if (in == nullptr) NotHosted("a joint matrix of an instance that is gone");
    return ii->part->actor->instancePose(*in, t).Joint(joint);
}

Mat4 HostSyncedAnim::ActorMatrix(const uint8_t* entity) {
    Part* p = partOfEntity(entity);
    if (p == nullptr) NotHosted("the actor matrix of an entity that is none of the participants'");
    return p->actor->actorMatrix();
}

bool HostSyncedAnim::PlatformQuery(Vec3*) { return false; }  // no moving platform under a participant (the takes' answer)
Vec3 HostSyncedAnim::PlatformPoint(void*, const Vec3&) { NotHosted("a moving platform component"); }
Vec3 HostSyncedAnim::PlatformDir(void*, const Vec3&, const Vec3&) { NotHosted("a moving platform component"); }

void HostSyncedAnim::RootDelta(void* component, uint8_t* block, float t0, float t1) {
    Part* p = partOfComponent(component);
    const ag::Instance* in = p->actor->graph().Current(0);
    if (in == nullptr) NotHosted("RootDelta of a graph without an instance");
    const ag::Graph::RootPose r = p->actor->rootMotion(*in, t0, t1);
    Put<msm2::Quat>(block + 4, r.q);
    Put<Vec3>(block + 0x14, r.t);
}

// 0x28d79e0(owner, &out, 0, t, 0): the root motion record of the instance from 0 to t (0x2936380's output, as Graph::RootMotionBlock): the manager reads its
// first two rotation / translation pairs (+4 / +0x14 and +0x24 / +0x34); the other 0x40 bytes the manager does not read are left alone.
void HostSyncedAnim::SamplePose(const uint8_t* owner, float t, uint8_t* out) {
    InstImage* ii = instOf(owner);
    const ag::Instance* in = ii->part->actor->graph().ByHandle(ii->handle);
    if (in == nullptr) NotHosted("SamplePose of an instance that is gone");
    const msm2::pose::RootBlock b = ii->part->actor->rootBlock(*in, 0.0f, t);
    Put<msm2::Quat>(out + 4, b.pair[0].q);
    Put<Vec3>(out + 0x14, b.pair[0].t);
    Put<msm2::Quat>(out + 0x24, b.pair[1].q);
    Put<Vec3>(out + 0x34, b.pair[1].t);
}

float HostSyncedAnim::StateDt(const sa::SyncedAnimManager& m) {
    float scale;
    std::memcpy(&scale, m.raw + 0x18, 4);
    return float(msm2::sf(dt_) * msm2::sf(scale));
}

Vec3 HostSyncedAnim::ActorPosition(const sa::SyncedAnimManager&) {
    const Mat4 t = parts_.at(0)->actor->objectTransform();
    return {t.r[3].x, t.r[3].y, t.r[3].z};
}

// ---- the clip events -----------------------------------------------------------------------------------------------------------------

sa::EventList HostSyncedAnim::ConfigBegin(const uint8_t*, const uint8_t* owner, float limit) {
    InstImage* ii = instOf(owner);
    const ag::Graph& g = ii->part->actor->graph();
    const ag::Instance* in = g.ByHandle(ii->handle);
    if (in == nullptr) return {nullptr, 0};
    std::vector<ag::Graph::Event> evs;
    for (uint32_t type : kEventTypes)
        for (const ag::Graph::Event& e : g.EventsOf(*in, type))
            if (!(e.time > limit)) evs.push_back(e);
    std::stable_sort(evs.begin(), evs.end(), [](const auto& a, const auto& b) { return a.time < b.time; });
    const size_t n = evs.size();
    eventStore_.emplace_back(n * 4 + n * 2 + 2, 0);
    uint64_t* w = eventStore_.back().data();
    uint8_t* recs = reinterpret_cast<uint8_t*>(w);
    uint8_t* defs = recs + n * 0x20;
    for (size_t i = 0; i < n; ++i) {
        uint8_t* def = defs + i * 0x10;
        Put<uint32_t>(def + 4, evs[i].ev->type);
        payloads_[def + 8] = evs[i].ev;
        Put<uint64_t>(recs + i * 0x20, uint64_t(reinterpret_cast<uintptr_t>(def)) | 1u);
        Put<float>(recs + i * 0x20 + 8, evs[i].time);
    }
    return {recs, n};
}

uint32_t HostSyncedAnim::EventsOfType(const uint8_t* owner, const uint8_t** data, const uint8_t*, float limit, uint32_t hash) {
    InstImage* ii = instOf(owner);
    const ag::Graph& g = ii->part->actor->graph();
    const ag::Instance* in = g.ByHandle(ii->handle);
    std::vector<ag::Graph::Event> evs;
    if (in != nullptr)
        for (const ag::Graph::Event& e : g.EventsOf(*in, hash))
            if (!(e.time > limit)) evs.push_back(e);
    const size_t n = evs.size();
    eventStore_.emplace_back(n * 4 + n * 2 + 2, 0);
    uint8_t* recs = reinterpret_cast<uint8_t*>(eventStore_.back().data());
    uint8_t* defs = recs + n * 0x20;
    for (size_t i = 0; i < n; ++i) {
        uint8_t* def = defs + i * 0x10;
        Put<uint32_t>(def + 4, evs[i].ev->type);
        payloads_[def + 8] = evs[i].ev;
        Put<uint64_t>(recs + i * 0x20, uint64_t(reinterpret_cast<uintptr_t>(def)) | 1u);
        Put<float>(recs + i * 0x20 + 8, evs[i].time);
    }
    *data = recs;
    return uint32_t(n);
}

// The reflection object of an event payload. SyncedAnimImpactEvent: +0x138 Participant. SyncedAnimSetAnchorTypeEvent: +0x138 AnchorPosType, +0x13c
// AnchorRotType, +0x140 GuestAnchor, +0x148 the blend object (a SyncedAnimSetAnchorBlendTypeTimed: bytes +0x28 / +0x29 / +0x2a ApplyBlendToHost /
// Guest1 / Guest2, floats +0x2c PosBlendDelay, +0x30 PosBlendTime, +0x34 RotBlendDelay, +0x38 RotBlendTime) and +0x150 its type object (the int
// 0xc5cfc249 at +8). A field the event does not set keeps its reflection default (0, but 1 for the Participant enum fields).
namespace {

// An enum field of a clip payload is stored as the crc of its enumerator's name (the install's seven SetAnchorType events: MultiKill_2RL_v1 "kHost",
// Stealth_Kill_Beast_v1 "kGuest", ...); the engine's event object holds the enumerator's value. data/re/enums.tsv 91b33164 (AnchorPosType),
// b40cfc5d (AnchorRotType), 19aa8603 (Participant, GuestAnchor). A word that is no enumerator's name is taken as the value itself.
struct Enumerator {
    const char* name;
    uint32_t value;
};
constexpr Enumerator kAnchorPos[] = {{"kHost", 0}, {"kGuest", 1}, {"kExternalAnchorIsMayaOrigin", 2}, {"kExternalAnchorIsGuest", 3}, {"kExternalAnchorIsHost", 4}};
constexpr Enumerator kAnchorRot[] = {{"kHost", 0},  {"kGuest", 1},   {"kHostToGuest2D", 2},          {"kHostToGuest3D", 3},
                                     {"kExternalAnchorIsMayaOrigin", 4}, {"kExternalAnchorIsGuest", 5}, {"kExternalAnchorIsHost", 6}, {"kGuestToGuest2D", 7}};
constexpr Enumerator kParticipant[] = {{"kHost", 0}, {"kGuest1", 1}, {"kGuest2", 2}};

template <size_t N> uint32_t EnumValue(const Enumerator (&table)[N], uint32_t raw) {
    for (const Enumerator& e : table)
        if (raw == msm2::assets::NameHash(e.name)) return e.value;
    return raw;
}

}  // namespace

const uint8_t* HostSyncedAnim::EventBegin(sa::EventClass cls, const uint8_t* payload) {
    std::memset(eventObject_, 0, sizeof eventObject_);
    const auto it = payload != nullptr ? payloads_.find(payload) : payloads_.end();
    if (cls == sa::EventClass::OrientationHint) NotHosted("an orientation hint event");
    const auto field = [&](const char* name) -> const uint32_t* {
        return it != payloads_.end() ? it->second->Field(msm2::assets::NameHash(name)) : nullptr;
    };
    // The Participant enum (type 0x19aa8603) defaults to 1 in an event that does not serialize it: every SyncedAnimImpactEvent of the 12 recorded starts
    // (dev/syncanim-host-1) has kind 1 and none of their payloads carries the field. GuestAnchor is the same enum: the same default, by analogy.
    if (cls == sa::EventClass::Impact) {
        const uint32_t* v = field("Participant");
        Put<uint32_t>(eventObject_ + 0x138, v != nullptr ? EnumValue(kParticipant, *v) : 1u);
        return eventObject_;
    }
    const auto putEnum = [&](size_t off, const char* name, uint32_t fallback, auto&& decode) {
        const uint32_t* v = field(name);
        Put<uint32_t>(eventObject_ + off, v != nullptr ? decode(*v) : fallback);
    };
    putEnum(0x138, "AnchorPosType", 0, [](uint32_t v) { return EnumValue(kAnchorPos, v); });
    putEnum(0x13c, "AnchorRotType", 0, [](uint32_t v) { return EnumValue(kAnchorRot, v); });
    putEnum(0x140, "GuestAnchor", 1, [](uint32_t v) { return EnumValue(kParticipant, v); });
    static const char* const kBlend[] = {"ApplyBlendToHost", "ApplyBlendToGuest1", "ApplyBlendToGuest2", "PosBlendDelay", "PosBlendTime", "RotBlendDelay", "RotBlendTime"};
    bool timed = false;
    for (const char* n : kBlend) timed = timed || field(n) != nullptr;
    if (timed) {
        anchorBlocks_.emplace_back(0x10, 0);  // 0x80 bytes: the blend object (read at +0x28 .. +0x3c) and its type object (int at +8)
        uint8_t* blend = reinterpret_cast<uint8_t*>(anchorBlocks_.back().data());
        for (int i = 0; i < 3; ++i)
            if (const uint32_t* v = field(kBlend[i])) blend[0x28 + i] = uint8_t(*v);
        for (int i = 3; i < 7; ++i)
            if (const uint32_t* v = field(kBlend[i])) Put<uint32_t>(blend + 0x2c + 4 * (i - 3), *v);
        // the type object lives past the blend object's fields in the same block
        anchorBlocks_.emplace_back(0x4, 0);
        uint8_t* type = reinterpret_cast<uint8_t*>(anchorBlocks_.back().data());
        Put<int32_t>(type + 8, int32_t(0xc5cfc249));
        Put<uint64_t>(eventObject_ + 0x148, uint64_t(reinterpret_cast<uintptr_t>(blend)));
        Put<uint64_t>(eventObject_ + 0x150, uint64_t(reinterpret_cast<uintptr_t>(type)));
    }
    return eventObject_;
}
void HostSyncedAnim::EventEnd(sa::EventClass, const uint8_t*) {}

float HostSyncedAnim::ConfigRange(const uint8_t*, const uint8_t* owner, uint32_t hash) {
    InstImage* ii = instOf(owner);
    const ag::Graph& g = ii->part->actor->graph();
    const ag::Instance* in = g.ByHandle(ii->handle);
    if (in == nullptr) return -1.0f;
    const auto e = g.FirstEvent(*in, hash);
    return e ? e->time : -1.0f;
}

// 0x38d0920 + 0x38d0c60: a new 0x18-byte entry in the guest list (the host keeps the list; the Prius object itself is the caller's token)
uint8_t* HostSyncedAnim::AppendEntry(void*) {
    guestList_.emplace_back();
    guestList_.back().fill(0);
    return guestList_.back().data();
}
// 0x36a1160 does nothing unless the manager flag 4 is set and it has more than two participants (its first test): that early exit is hosted, the
// three-participant orientation scoring is not.
void HostSyncedAnim::OrientationHints(sa::SyncedAnimManager& m) {
    if ((m.flags & 4) == 0 || m.count <= 2) return;
    NotHosted("the orientation hints (three-participant syncs)");
}

// ---- the game virtuals' other engine calls: only behind components the host has none of ------------------------------------------------
bool HostSyncedAnim::Faa950(void*, float*) { NotHosted("0xfaa950"); }
float HostSyncedAnim::E28a5370(const uint8_t*) { NotHosted("0x28a5370"); }
Vec3 HostSyncedAnim::Afa230(void*, float, const Vec3&) { NotHosted("0xafa230"); }
Vec3 HostSyncedAnim::E9d9a60(void*) { NotHosted("0x9d9a60"); }
void* HostSyncedAnim::E3f6410() { NotHosted("0x3f6410"); }
void* HostSyncedAnim::E3675360() { NotHosted("0x3675360"); }
void* HostSyncedAnim::E3675a90(void*, void*) { NotHosted("0x3675a90"); }
const uint8_t* HostSyncedAnim::E3f68c0() { NotHosted("0x3f68c0"); }
const uint8_t* HostSyncedAnim::E3f5ba0() { NotHosted("0x3f5ba0"); }
bool HostSyncedAnim::E3674f80(void*, uint32_t) { NotHosted("0x3674f80"); }
Vec3 HostSyncedAnim::E8a2e70(void*) { NotHosted("0x8a2e70"); }
uint64_t HostSyncedAnim::E354cbb0(void*) { NotHosted("0x354cbb0"); }
Vec3 HostSyncedAnim::E3f8490(const Vec3&, const Vec3&, uint64_t, uint32_t) { NotHosted("0x3f8490"); }

}  // namespace msm2host
