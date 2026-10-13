// The active finisher's trackers and the focus bars on the host (finisher_host.h).
#include "finisher_host.h"

#include <cstring>
#include <stdexcept>

namespace msm2host {

namespace mf = msm2::finisher;

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

// The image's global switches: 0xb216a20 = 0 (every living hostile target is "possible" at once), 0x99c9b74..7b = 1.
constexpr mf::Switches kSwitches{0, 1, 1, 1, 1, 1, 1, 1, 1};
// The DamageModMultOutgoing component AddFocus creates on first use.
constexpr uint32_t kDamageModHandle = 0x3ffffff5;
// STAND-IN for the health component: GTA's ped health runs 100 (dead) .. 200; the tracker's health is the span above the
// kill threshold, so 0 .. 100 (its fraction is what the CanKill test reads, and a finisher is a kill at any health).
constexpr float kGtaDeadHealth = 100.0f, kHealthSpan = 100.0f;

}  // namespace

HostFinisher::HostFinisher(const FinisherInstall& install) : install_(install), switches_(kSwitches) {
    focusView_ = install_.focus.view();
    if (install_.focus.segments.size() < 4) throw std::runtime_error("HostFinisher: HeroSpiderAssaultConfig has fewer than 4 segments");
    resetFocus(0.0f);
}

void HostFinisher::reset() {
    boxes_.clear();
    byIndex_.clear();
    nextIndex_ = 1;
}

void HostFinisher::resetFocus(float firstFill) {
    events_.clear();
    scratchHash_ = 0;
    focus_ = {};
    // HeroSpiderAssaultManager as the save leaves it (docs/re/wam-user.md, dev/wamuser-4: three bars, +0xd9 = 0x18, scale 1).
    focus_.at<float>(mf::Focus::kScale) = 1.0f;
    focus_.at<uint8_t>(mf::Focus::kFlags) = 0x18;
    focus_.at<uint32_t>(mf::Focus::kCount) = 3;
    for (uint32_t i = 0; i < 3; ++i) focus_.max(i) = install_.focus.segments[i].maxEnergy;
    focus_.fill(0) = firstFill;
    damageMultiplier_ = rageMeterMultiplier_ = cooldownRate_ = 1.0f;
}

HostFinisher::Box* HostFinisher::box(uint32_t h) const {
    if ((h >> 28) != 3) return nullptr;
    const auto it = byIndex_.find((h >> 4) & 0xffffffu);
    return it == byIndex_.end() || !it->second->listed ? nullptr : it->second;
}

const HostFinisher::Box* HostFinisher::boxOf(uint64_t actor) const {
    for (const auto& [id, b] : boxes_)
        if (b->listed && b->actor == actor) return b.get();
    return nullptr;
}

void HostFinisher::frame(const std::vector<Ped>& peds, double now, float dt, const msm2::wamuser::HeroWAMUser& user, bool engaged) {
    now_ = now;
    engaged_ = engaged;
    for (auto& [id, b] : boxes_) b->listed = false;
    std::vector<mf::Tracker*> list;
    for (const Ped& p : peds) {
        auto& slot = boxes_[p.id];
        if (!slot) {
            slot = std::make_unique<Box>();
            slot->index = nextIndex_++;
            byIndex_[slot->index] = slot.get();
            // WAMTarget::vf7 0xfdc800 and the component's activation 0xfc3a80: a ped authors no WAMTargetPrius values.
            slot->tracker.at<uint64_t>(mf::Tracker::kActor) = p.actor;
            mf::Configure(slot->tracker, mf::LoadTrackerSetup(nullptr));
            activating_ = slot.get();
            mf::Activate(slot->tracker, *this);
            activating_ = nullptr;
        }
        Box& b = *slot;
        b.listed = true;
        b.actor = p.actor;
        b.dead = p.dead;
        b.wamTarget = p.wamTarget;
        b.tracker.at<uint64_t>(mf::Tracker::kActor) = p.actor;
        Put<uint32_t>(p.wamTarget, 0x1c, handle(b, kWamTarget));
        Put<uint32_t>(p.wamTarget, 0x6c, handle(b, kTracker));
        // The health image: +0xa0 max, +0xd0 now, +0x100 byte (bit 1 dying), +0x101 dead (the host's own), +0x1a1 no finisher.
        Put<float>(b.health, 0xa0, kHealthSpan);
        const float span = p.health - kGtaDeadHealth;
        Put<float>(b.health, 0xd0, span < 0.0f ? 0.0f : span > kHealthSpan ? kHealthSpan : span);
        b.health[0x100] = 0;
        b.health[0x101] = p.dead;
        b.health[0x1a1] = 0;
        list.push_back(&b.tracker);
    }
    for (auto it = boxes_.begin(); it != boxes_.end();) {
        if (it->second->listed) {
            ++it;
        } else {
            byIndex_.erase(it->second->index);
            it = boxes_.erase(it);
        }
    }
    mf::Update(list.data(), int(list.size()), dt, &user, &install_.percents, *this);
}

const mf::Tracker* HostFinisher::trackerOf(uint64_t actor) const {
    const Box* b = boxOf(actor);
    return b ? &b->tracker : nullptr;
}

bool HostFinisher::damageScale(uint64_t actor, float* amount) {
    const Box* b = boxOf(actor);
    if (!b) return false;
    *amount = mf::DamageScale(b->tracker, *this);
    return true;
}
bool HostFinisher::flatDamage(uint64_t actor) {
    const Box* b = boxOf(actor);
    return b && mf::FlatDamage(b->tracker);
}
bool HostFinisher::level(uint64_t actor, uint32_t* out) {
    const Box* b = boxOf(actor);
    if (!b) return false;
    *out = mf::Level(b->tracker, *this);
    return true;
}
bool HostFinisher::locked(uint64_t actor) {
    const Box* b = boxOf(actor);
    return b && mf::FinisherLocked(b->tracker, *this);
}
bool HostFinisher::canFinish(uint64_t actor, uint32_t bars) {
    const Box* b = boxOf(actor);
    return b && mf::CanFinish(b->tracker, bars, *this);
}

void HostFinisher::spend(float amount) {
    mf::AddFocus(focus_, amount, 10, *this);
    Post(0);  // flushes the last event
}

void HostFinisher::refill() {
    const uint32_t bars = focus_.at<uint32_t>(mf::Focus::kCount);
    if (focus_.at<uint32_t>(mf::Focus::kFull) == bars) return;
    float lack = 0.0f;
    for (uint32_t i = 0; i < bars; ++i) lack += focus_.max(i);
    // AddFocus scales a gain by the segment's FocusMultiplier, so one call need not fill them
    for (int i = 0; i < 8 && focus_.at<uint32_t>(mf::Focus::kFull) != bars; ++i) mf::AddFocus(focus_, lack, 0, *this);
    Post(0);
    if (focus_.at<uint32_t>(mf::Focus::kFull) != bars) throw std::runtime_error("HostFinisher: the focus bars do not fill");
}

std::vector<HostFinisher::Event> HostFinisher::takeEvents() { return std::exchange(events_, {}); }

mf::FocusEvent& HostFinisher::Post(uint32_t hash) {
    if (scratchHash_) events_.push_back({scratchHash_, scratch_.flags8, scratch_.u138});
    scratch_ = {};
    scratchHash_ = hash;
    return scratch_;
}

mf::Obj HostFinisher::Resolve(uint32_t h) {
    const Box* b = box(h);
    if (!b) return nullptr;
    switch (h & 15) {
        case kWamTarget: return b->wamTarget;
        case kHealth: return b->health;
        case kBot: return b->bot;
        case kTracker: return &b->tracker;
    }
    return nullptr;
}

uint8_t HostFinisher::HealthLocked(mf::Obj c) { return static_cast<const uint8_t*>(c)[0x1a1]; }
float HostFinisher::HealthMax(mf::Obj c) { return Get<float>(static_cast<const uint8_t*>(c), 0xa0); }
float HostFinisher::HealthNow(mf::Obj c) { return Get<float>(static_cast<const uint8_t*>(c), 0xd0); }
float HostFinisher::HealthFraction(mf::Obj c) { return HealthNow(c) / HealthMax(c); }
float HostFinisher::HealthPhase(mf::Obj c) { return HealthNow(c); }
bool HostFinisher::HealthDead(mf::Obj c) { return static_cast<const uint8_t*>(c)[0x101] != 0; }
uint8_t HostFinisher::HealthByte100(mf::Obj c) { return static_cast<const uint8_t*>(c)[0x100]; }
uint32_t HostFinisher::TargetFlagsLow(mf::Obj wt) { return Get<uint32_t>(static_cast<const uint8_t*>(wt), 0x108); }
uint32_t HostFinisher::TargetFlagsHigh(mf::Obj wt) { return Get<uint32_t>(static_cast<const uint8_t*>(wt), 0x10c); }

uint32_t HostFinisher::HandleOf(mf::Actor, uint32_t classRva) {
    if (!activating_) throw std::logic_error("HostFinisher: a component lookup outside the activation");
    switch (classRva) {
        case 0xb2173d0: return handle(*activating_, kWamTarget);
        case 0xc21e6b0: return handle(*activating_, kHealth);
        case 0xad6ec60: return handle(*activating_, kBot);
    }
    return 0;
}

bool HostFinisher::HitReactLevel(mf::Actor, uint32_t* level) {
    *level = install_.barsRequired;
    return true;
}

mf::Obj HostFinisher::ResolveDamageMod(uint32_t h) { return h == kDamageModHandle ? damageModImage_ : nullptr; }
mf::Obj HostFinisher::CreateDamageMod(uint32_t* h) {
    *h = kDamageModHandle;
    return damageModImage_;
}

}  // namespace msm2host
