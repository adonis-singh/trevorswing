// The real SyncedAnimManagerGame of a hosted melee move (melee_manager.h).
#include "melee_manager.h"

#include <stdexcept>
#include <string>

#include "ported.h"

namespace msm2host {

namespace {

// The hero graph's tags the weapon user links onto the manager (0xfb9900 -> AddTag, mode 0 every graph; value = the hero graph's tag).
constexpr uint32_t kLinkedTags[] = {0x4548da6, 0x7e41973b, 0xd86b4289, 0x1f389aec, 0xd2af81f0, 0xb3fcf4f3, 0x3b8958d4, 0xb10c9f04};

[[noreturn]] void unhosted(const std::string& what) { throw std::logic_error("MeleeManager: " + what + " is not hosted"); }

}  // namespace

void MeleeManager::heroFrame(const Frame& f) {
    hero_->setActorMatrix(f.hero);
    hero_->setObject(f.hero, {1.0f, 1.0f, 1.0f});
}

// MSM2's order for vf25's manager (port/state/melee_synced.cpp Vf25): the component from the Prius (the guests as the move's targets, the preview of
// each guest's reaction clip), the weapon user's tag link (0xfb9900), the hero's Start (the Start's own update included).
void MeleeManager::create(const Frame& f, const msm2::state::MeleeSyncedEngine::ManagerDesc& d, const std::function<uint32_t(uint32_t)>& pedOf,
                          uint32_t tagSkipCount, const Mat4* anchor) {
    end(&f);
    guests_ = f.guests;
    if (d.guestCount > 0 && !f.guests) unhosted("a synced move's guests without a MeleeGuests");
    if (tagSkipCount != 0) unhosted("a HeroStateType that leaves tags off the manager");
    hero_ = std::make_unique<HeroActor>(kHeroId, *f.anim, [a = f.anim](const msm2::animgraph::Instance& in, float t0, float t1) {
        return a->rootBlock(in, t0, t1);
    });
    heroFrame(f);
    SyncedDescriptor desc;
    desc.animClass = d.animClass;
    desc.kind = int32_t(d.f20), desc.mode = int32_t(d.f24), desc.project = int32_t(d.f28);
    desc.damageMode = int32_t(d.mode);
    desc.flag30 = d.f30 != 0, desc.flag38 = !d.f38Clear;
    desc.f48 = int32_t(d.f48);
    desc.actionF34 = d.actionF34;
    self_ = std::make_shared<MeleeManager*>(this);
    desc.anchor = anchor;
    std::vector<HostSyncedAnim::Member> members{{hero_.get(), d.animClass}};
    slotCount_ = size_t(d.guestCount);
    for (size_t i = 0; i < slotCount_; ++i) {
        const uint32_t ped = pedOf(d.guests[i]);
        if (ped == 0 || ped == kHeroId) {
            slotCount_ = i;
            end(&f);
            unhosted("a synced move's target that is no ped");
        }
        slots_[i].ped = int(ped);
        slots_[i].joined = false;
        slots_[i].proxy.pedId = ped;
        slots_[i].proxy.real = f.guests->syncPreview(int(ped), d.guestAnim, [self = std::weak_ptr<MeleeManager*>(self_), i](SyncedActor* a, const std::function<void()>& request) {
            const auto m = self.lock();
            return m && (*m)->join(i, a, request);
        });
        desc.guests.push_back({ped, d.guestAnim, d.subLocation});
        members.push_back({&slots_[i].proxy, d.guestAnim});
    }
    if (slotCount_ == 0) {
        absent_.pedId = 0;
        absent_.real = nullptr;
        members.push_back({&absent_, 0});
    }
    std::vector<HostSyncedAnim::Tag> tags;
    for (uint32_t t : kLinkedTags) tags.push_back({t, f.anim->heroGraph().Tag(t), 0});
    sync_.create(members, desc, tags);
    live_ = true;
}

// The manager leaves (a new move's RemoveManager, the state's exit, a hand-back): the guests are theirs again.
void MeleeManager::end(const Frame* f) {
    for (size_t i = 0; i < slotCount_; ++i) {
        slots_[i].proxy.real = nullptr;
        if (f != nullptr && f->guests) f->guests->syncPreviewEnd(slots_[i].ped);
    }
    slotCount_ = 0;
    live_ = false;
    self_.reset();
    hero_.reset();
}

bool MeleeManager::join(size_t i, SyncedActor* actor, const std::function<void()>& request) {
    if (!live_ || i >= slotCount_ || slots_[i].joined || actor == nullptr) return false;
    slots_[i].proxy.real = actor;
    sync_.join(i + 1, request);
    slots_[i].joined = true;
    return true;
}

// One frame of the manager component (before the state's batches).
void MeleeManager::dropGone() {
    if (!guests_) return;
    for (size_t i = 0; i < slotCount_; ++i)
        if (slots_[i].joined && slots_[i].proxy.real && !guests_->syncDriven(slots_[i].ped)) slots_[i].proxy.real = nullptr;  // the reaction ended
}

// BotStateSyncedHitReact vf12 0x889c70 (read from the disassembly, no oracle): while the bot's manager lives, the hero's participant plays (its flags bit 1) and
// the guest's sync window is not open yet (0x36a1040), the guest's clip keeps the rate the manager's CopyRates gave it; from then on the bot takes it back to 1
// every frame, min(rate + 8 dt, 1) (dev/clipclock-1 4910: CopyRates' 2.829 from 0x36a3d0e, then 1.0 from 0x889cfe; the guest's clip steps at the hero's rate on
// the two frames after the hit pause and at its own from the third). The bot state's update comes after the manager's pre-update and before the bot's advance.
void MeleeManager::guestRates(float dt) {
    for (size_t i = 0; i < slotCount_; ++i) {
        Slot& s = slots_[i];
        if (!(s.joined && s.proxy.real)) continue;
        if (sync_.isPlaying(kHeroId) && !sync_.windowOpen(uint32_t(s.ped))) continue;
        msm2::animgraph::Graph& g = s.proxy.real->graph();
        const msm2::animgraph::Instance* c = g.Current(0);
        g.SetRate(msm2::fmin_sse(float(msm2::sf(c ? c->rate : 1.0f) + msm2::sf(dt) * msm2::sf(8.0f)), 1.0f), 0);
    }
}

void MeleeManager::frame(const Frame& f) {
    if (!live_) return;
    guests_ = f.guests;
    heroFrame(f);
    for (size_t i = 0; i < slotCount_; ++i)
        if (!slots_[i].joined) f.guests->syncRefresh(slots_[i].ped);
    dropGone();
    if (f.airStep != 0.0f)
        for (size_t i = 0; i < slotCount_; ++i)
            if (slots_[i].joined && slots_[i].proxy.real) f.guests->syncShift(slots_[i].ped, f.airStep);
    sync_.update(f.dt);
    for (size_t i = 0; i < slotCount_; ++i) {
        if (!(slots_[i].joined && slots_[i].proxy.real)) continue;
        f.guests->syncPlace(slots_[i].ped, sync_.xformCopyOf(uint32_t(slots_[i].ped)));
        // The guest's own state asks the manager for its motion every frame (0x369f210 on its participant: dev/finisher-feel-4's guests all carry flags
        // bit 7, which only Motion sets, from the first frame after the join). It writes the participant's blend rates and flags the next update reads;
        // with bit 7 the guest counts as ready and its clip's root motion (a flip, a throw's flight) is placed on its transform. The returned travel is not
        // applied: the guest actor equals xformCopy in the take (all joined frames of the 60e0258e pair, distance 0.000).
        sync_.motion(uint32_t(slots_[i].ped), nullptr, nullptr, nullptr);
    }
}

Mat4 MeleeManager::syncAnchor(const Mat4& hero) {
    hero_->setActorMatrix(hero);
    hero_->setObject(hero, {1.0f, 1.0f, 1.0f});
    return sync_.syncAnchor(kHeroId, false, false);
}

// 0x369f210(m, clock, &disp, &face, 0): the hero's motion this frame from the manager's anchor solve and its participants' clips.
void MeleeManager::motion(const Frame& f, Vec3* disp, Vec3* face) {
    heroFrame(f);
    sync_.motion(kHeroId, disp, face, nullptr);
}

}  // namespace msm2host
