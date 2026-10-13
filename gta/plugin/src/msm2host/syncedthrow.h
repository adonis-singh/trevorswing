// MSM2's HeroStateSyncedThrow on the host (port/state/synced_throw*.cpp, msm2/state_synced_throw*.h): the web yank's
// kick throw of an enemy (docs/re/web-yank.md), with a GTA ped as its target. Frame order (MSM2's hero update):
//   request frame: request() [the state's data], after the current state's OnExit enter() [vf10 / vf11 of the
//                  processor (with the manager setup 0x1276ab0) and the Local], then step()
//   later frames:  check() [HeroStateSyncedThrowLocal vf12 0x1277a40], exit() when it took a transition, else step()
//   step():        the manager's update, the guest's placed transform, batch A 0x1276710, B 0x12767b0 and the Local's
//                  batch 0x1277b90, after the graph advance.
// The hero and the ped are the participants of a SyncedAnimManager (port/syncanim) run by HostSyncedAnim; the ped is
// the bot host's managed guest (MeleeGuests::syncBegin .. syncEnd).
//
// Not MSM2 here, named STAND-IN in syncedthrow.cpp:
// - How the state is requested: MSM2 takes HTM +0x268 from the web line fire with the target's reaction record
//   (HitReactGame 0x69ae40) naming the synced throw and its clip; the host builds the data with HTM +0x480
//   (TransitionSyncedThrow, ported) and the fields the take's request had (dev/yank-1: the class KickThrow, kind
//   0x26, modes 1 / 2 / 1). The guest's class is the hunter's React_KickThrow.
// - The manager's settings from the Prius descriptor the state builds (the component's creation is not ported).
// - The anchor modifiers the state creates (SAAMSyncJointTravelDir / SAAMAlignSyncJointPos: they steer the throw
//   along the state's direction), the camera, target lock and ability lock calls: not hosted. The facing request
//   0x1276f10 is: the hero graph's kDirection tag from the throw direction, which picks the clip of the KickThrow
//   class (and, the same tag given to the guest, of React_KickThrow).
// - The bot after the kick: MSM2's react graph goes on to its fly back (BotStateFlung); the host launches GTA's
//   ragdoll with that node's speed and pitch (MeleeGuests::syncEnd, HostEnemies).
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2host {

class SwingAnim;

// The host's calls the state makes outside its own words (Ported).
struct SyncedThrowHooks {
    virtual ~SyncedThrowHooks() = default;
    // 0x11a0420(driver, window, mask, null): the clip's ground transition window over the host's states.
    virtual bool groundWindow(const msm2::state::TransitionWindow& w, uint32_t mask) = 0;
    // MoverStandard_Move 0x35145b0(mover, &disp, &heading, 1, 0).
    virtual void move(const Vec3& disp, const Vec3& heading) = 0;
    virtual void moverOr(uint32_t bits) = 0;    // MoverStandard +0x77c |= bits
    virtual void moverAnd(uint32_t keep) = 0;   // MoverStandard +0x77c &= keep
};

struct SyncedThrowFrame {
    double now = 0;
    float dt = 0;
    Mat4 hero{};  // the actor matrix (feet origin, scale 1)
    SwingAnim* anim = nullptr;
    MeleeGuests* guests = nullptr;
    SyncedThrowHooks* hooks = nullptr;
};

class HostSyncedThrow {
public:
    HostSyncedThrow();
    ~HostSyncedThrow();
    void reset();
    // The state's request on a ped (its matrix now): true when the data is built (entered by enter()).
    bool request(const SyncedThrowFrame& f, int ped, const Mat4& pedWorld);
    void enter(const SyncedThrowFrame& f);
    // CheckTransitions 0x1277a40: true when it took a transition (through the hooks).
    bool check(const SyncedThrowFrame& f);
    void step(const SyncedThrowFrame& f);
    void exit(const SyncedThrowFrame& f);
    // A hand-back to GTA mid-state: the state is gone without its OnExit; the ped goes to GTA.
    void drop(const SyncedThrowFrame& f);
    bool active() const;
    // The state's WebLineEventManager (its OnEnter makes one on the target, 0x1032080 / 0x28a42c0 class 0xb21e980; its OnExit releases it): where its lines end
    // now, the guest's bounds centre (the manager's guest, then the thrown ped in the world: a released line's far end stays on its entity); false while the
    // state has none.
    bool webPoint(Vec3* at, World& world) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
