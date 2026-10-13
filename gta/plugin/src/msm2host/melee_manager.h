// The real SyncedAnimManagerGame of a hosted melee move (HeroStateMeleeSynced vf25's component): HostSyncedAnim with the hero and the move's
// guests as its participants, and the engine order around it. HostMeleeSynced (melee.cpp) answers the state's manager calls with this;
// tests/host/melee_manager_host.cpp drives it over a bot host without a game.
//   create   vf25: the component from the Prius (the targets as guests, each guest's reaction clip previewed on a private graph), the weapon
//            user's tag link, the hero's Start
//   frame    the component's tick, before the state's batches: the manager updates, the placed transform goes to each guest it drives
//   (a guest joins from its own start, in the bot host's frame: the function create() gives HostEnemies::syncPreview)
//   motion / aligned / guest4 / release / guestFlags / detach / finisher: the state's calls on it
//   end      the state's exit / a new move's RemoveManager: the guests are theirs again
// STAND-IN (each named where it is): the preview graph of a guest before its reaction joins (HostEnemies::syncPreview); the hero's tag link
// takes the hero graph's tag values (0xfb9900); a HeroStateType that leaves tags off the link is not hosted. MSM2 space; call inside GameMxcsr.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>

#include "msm2/state_melee_synced.h"
#include "syncanim_host.h"
#include "traversal.h"

namespace msm2host {

class SwingAnim;

class MeleeManager {
public:
    static constexpr uint32_t kHeroId = 1;  // the hero's entity id in the manager (a GTA ped's is its handle)
    struct Frame {
        Mat4 hero;               // the hero's actor matrix (feet origin, scale 1)
        float dt;
        SwingAnim* anim;         // the hero graph and its clips' root motion
        MeleeGuests* guests;     // the GTA peds' reactions (HostEnemies)
        float airStep = 0.0f;    // [ours] the hero's AirCombatMotion step of this frame (HeroStateMeleeAir's air combo): MeleeGuests::syncShift
    };
    // pedOf: a WAM target handle's ped (0: it is none); tagCount: HeroStateType +0xd0 (the tags the weapon user's link leaves out); anchor: the
    // anchor the state pins itself before the hero's Start (HeroStateMeleeIntoCollision), null for the creation's own.
    void create(const Frame& f, const msm2::state::MeleeSyncedEngine::ManagerDesc& d, const std::function<uint32_t(uint32_t)>& pedOf,
                uint32_t tagSkipCount, const Mat4* anchor = nullptr);
    void frame(const Frame& f);
    bool live() const { return live_; }
    // Right before the hero's graph advances by dt (HostSyncedAnim::preUpdate).
    void preAdvance(float dt) {
        if (!live_) return;
        dropGone();  // a guest whose reaction ended since the last frame (its bot may be gone: the wall flop's throw) before the layer refreshes it
        sync_.preUpdate(dt);
        guestRates(dt);
    }
    void end(const Frame* f);
    void motion(const Frame& f, Vec3* disp, Vec3* face);
    bool aligned() { return sync_.windowOpen(kHeroId); }                                          // 0x36a1040
    bool guest4(uint32_t ped) { return sync_.allows(ped, 4); }                                    // 0x36a0db0
    void release(uint32_t ped) { sync_.markPendingJoin(ped); }                                    // 0x36a10e0
    void guestFlags(bool b0, bool b1, bool b2) { sync_.guestFlags(b0, b1, b2); }                  // 0x16ed4f0
    void detach() { sync_.detach(); }                                                             // 0x16ed1b0
    void anchorEvent(const msm2::animgraph::ClipEvent& ev) { sync_.anchorEvent(ev); }              // 0x36a0cf0
    void finisher() { sync_.release(kHeroId); }                                                   // 0x369e170
    // 0x36a0340 for the hero participant with the hero's matrix as it is now (the camera asks after the state moved the hero): the anchor the finisher camera's
    // mover takes (0x99e1e0 passes flagA = 0 and its byte +0x2a0 as flagB; in the take both values give the same anchor).
    Mat4 syncAnchor(const Mat4& hero);
    HostSyncedAnim& sync() { return sync_; }
    // True once guest slot i (participant i + 1) joined the manager.
    bool joined(size_t i) const { return i < slotCount_ && slots_[i].joined; }
    size_t guests() const { return slotCount_; }

private:
    void heroFrame(const Frame& f);
    // Guest slot i's reaction started: the manager's Join (0x369d2e0), the bot's class request (`request`), and the manager's Start (0x369cc80) of
    // participant i + 1 over the bot's own actor.
    bool join(size_t i, SyncedActor* actor, const std::function<void()>& request);
    struct Slot {
        int ped = 0;
        ProxyActor proxy;
        bool joined = false;
    };
    bool live_ = false;
    HostSyncedAnim sync_;
    std::unique_ptr<HeroActor> hero_;
    std::array<Slot, 2> slots_;
    size_t slotCount_ = 0;
    ProxyActor absent_;  // the empty second participant of a move without a target
    MeleeGuests* guests_ = nullptr;  // the last frame's (create, frame): preAdvance has no frame of its own
    void dropGone();                 // the joined guests the bot host no longer drives leave the manager
    void guestRates(float dt);       // BotStateSyncedHitReact vf12's rate, after the manager's CopyRates
    std::shared_ptr<MeleeManager*> self_;  // what the guests' join functions hold weakly: gone with the move (end) and with the manager
};

}  // namespace msm2host
