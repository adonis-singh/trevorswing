// The hero's weapon poll: what the weapon state Locals (HeroWeaponStateIdleReadyLocal, HeroWeaponStateFiringLocal: both HeroWeaponStateDriverLocal) do between the
// fire button and the Firing state. Each frame 0x146dd50 asks the manager's weapons for a shot (WeaponGame vf21 0x1858060 loops the triggers through the try-fire of
// msm2/weapon_web_shooter.h) and leaves the answer in the driver's three words; CheckTransitions' 0x146e350 turns it into the HeroWeaponStateFiring request, or, while
// the hero is not in a fire state yet, hands it to the manager (+0x910 / +0x914 / +0x918), where the hero's weapon transition HTM +0x688 reads it. From the
// disassembly; docs/re/web-shooter.md "Round seventeen".
#pragma once
#include <cstdint>

#include "msm2/weapon_manager.h"

namespace msm2::weapon {

// A timed state byte (the weapon's trigger slots, 0x38 bytes each from weapon +0x188): 0x3676910(s, state).
#pragma pack(push, 1)
struct TimedState {
  uint8_t state;     // +0
  uint8_t previous;  // +1 the state before the last change
  uint8_t flags;     // +2 bit 0: set once; bits 1 / 2 / 3 pick the clock
  uint8_t pad3;
  float time;        // +4 the clock at the last set
  uint32_t handle;   // +8 the object whose clock bit 3 asks
};
#pragma pack(pop)
struct TimedStateEnv {
  virtual ~TimedStateEnv() = default;
  virtual float Clock2() = 0;                               // 0x34588b0(): flags bit 1
  virtual double InputTime() = 0;                           // the f64 global 0xc10e6f8: bit 2
  virtual bool ObjectTime(uint32_t handle, double* t) = 0;  // 0x28a5340(0x28a8970(&handle)): bit 3; false without the object
  virtual double GameTime() = 0;                            // the f64 global 0xc10e6e0
};
void TimedStateSet(TimedState& s, uint8_t state, TimedStateEnv& env);
// 0x3738420(w, index, state): the slot's state and, at the slot's +0x28, the u32 global 0xc10e6f4 (`stamp`).
void WeaponSetSlotState(uint8_t* w, uint32_t index, uint8_t state, uint32_t stamp, TimedStateEnv& env);

// WeaponGame vf21 0x1858060(w, input, f, out): the triggers' loop. Nothing is asked while a trigger of a kind other than 4, 11 and 12 is in slot state 3 (firing), or, with
// the config's byte +0x140, in a state above 2. Else every trigger's try-fire (vf22) runs in order: the first that answers and whose mode is of the picked hand (the
// mode definition's +0x60 against 0x115bae0's answer, 2 without a user or a manager) is the answer and ends the loop; an answer of the other hand is kept when out[1] is
// still 0 and the loop goes on. After a loop without a hand match: a kind 12 mode with the result 1 asks vf106 for the charged trigger's index (and posts an event when
// the weapon's byte +0x624 is 2).
struct FireAllEnv {
  virtual ~FireAllEnv() = default;
  virtual bool HasManager() = 0;                          // the user (0x3737cb0) and its component 0xb2240a0
  virtual uint32_t Hand() = 0;                            // 0x115bae0(manager, vf131(w, buffer, 0, &the user's position))
  virtual bool HasConfig() = 0;                           // [w + 0x48]
  virtual uint32_t ModeCount() = 0;                       // its +0xd8
  virtual uint8_t ConfigF140() = 0;                       // its +0x140
  virtual uint32_t TriggerKind(uint32_t index) = 0;       // vf62 (+0x1f0)
  virtual const uint8_t* ModeDef(uint32_t index) = 0;     // 0x3984880(config, index): +0x18 the definition when +0x20's class id (+8) is 0x18b5f6c5, else null
  virtual bool TryFire(uint64_t input, float f, uint32_t index, uint32_t out[2]) = 0;  // vf22 (+0xb0)
  virtual uint32_t ModeTotal() = 0;                       // 0x3737980(w)
  virtual const uint8_t* Mode(uint32_t index) = 0;        // 0x3737c80(w, index), of the class 0x18b5f6c5 (the exe reads a null's +0xc)
  virtual int32_t ChargedIndex(bool two, uint32_t index) = 0;  // vf106 (+0x350)(w, two, index, 0)
  virtual void ChargedEvent(int32_t index) = 0;           // the message 0xbfa51f62 with +0x138 = index and the mode 0x3737900(w, index)
};
void WeaponGameTryFireAll(const uint8_t* w, uint64_t input, float f, uint32_t out[2], FireAllEnv& env);

// The driver's words: +0x130 the trigger index, +0x134 the fire result (0: none), +0x138 the weapon's handle (-1: none).
struct PollWords {
  uint32_t index, result, handle;
};
// One of the eleven 0x18-byte entries of the button table the poll builds on its stack and hands to the weapons as `input`: the action of entry i is the u32 at
// .data 0x99e9f38 + 4 * i (entry 0: kUseGadget 0x9d43c80f, the web shooter's triggers 0 .. 3; entry 10: 0, its triggers 4 and 5).
#pragma pack(push, 1)
struct PollButton {
  uint64_t device;  // [[cache + 0x70] + 0x48] + 8
  uint64_t zero8;
  uint32_t zero10;
  uint32_t action;
};
#pragma pack(pop)
constexpr uint32_t kPollActions[11] = {0x9d43c80f, 0x29fa2b69, 0xce5cf705, 0x5a1ef6a4, 0xa2558c45, 0, 0x04453c00, 0x73420c96, 0xa120fda2, 0x07674961, 0};
// The gadget buttons of the manager's slots 6 .. 9, put into entry 0 while that slot's weapon is asked.
constexpr uint32_t kGadgetActions[4] = {0x2fd40183, 0xc54b889b, 0x36800c53, 0xd76a5ad6};

struct WeaponPollEnv {
  virtual ~WeaponPollEnv() = default;
  virtual uint8_t* SlotWeapon(uint32_t slot) = 0;       // 0x3746d10(manager, slot): the weapon object of a manager slot, null without
  virtual uint64_t Device() = 0;                        // [[cache + 0x70] + 0x48] + 8
  virtual const uint8_t* Mover() = 0;                   // [cache + 0xf8]: +0x2d4 position, +0x3c4 last position, +0x44c dt, +0x304 a vector, +0x2f8 12 bytes
  virtual bool MoverActor(uint32_t* handle) = 0;        // 0x35135e0(mover): its packed handle; false without
  virtual void TryFireAll(uint8_t* w, PollButton* input, float f, uint32_t out[2]) = 0;  // the weapon's vf21 (+0xa8)
  virtual void Aim(uint8_t* w) = 0;                     // its vf130 (+0x410)(w, 0, 0, 0, 0)
  virtual bool GadgetsBlocked() = 0;                    // 0x1451dc0(the hero)
  virtual bool Slot0Blocked() = 0;                      // 0x1451e00(the hero)
  virtual void GadgetTaken() = 0;                       // 0x115e0a0(manager)
  virtual bool ManagerCanFire() = 0;                    // the manager's vf33 (+0x108; HeroWeaponManagerLocal 0x115ab10)
  virtual const uint8_t* ModeOf(uint64_t weapon, uint32_t index) = 0;  // 0x3737c80(weapon, index); +0x14 its flags
};
// 0x146daf0(driver, w, input, action): the weapon gets the hero's motion (+0xec velocity from the mover's two positions, +0xf8, +0x114, +0x130 the mover's actor,
// flag bits of +0x68), then its triggers are asked with f = 0.2 into d.index / d.result; an answer stores the weapon's handle (w +0x5bc) and, for the results 1 and 9,
// calls its vf130. A nonzero action replaces the table's first entry for the call. Nothing without a weapon.
void WeaponPollOne(PollWords& d, uint8_t* w, PollButton* input, uint32_t action, WeaponPollEnv& env);
// 0x146dd50(driver): the frame's poll. The words are cleared; a request handed in (manager +0x92c == 1 with its weapon) is taken first. While the manager's +0x934
// has bit 4 and the hero does not block it, the gadget weapons of the slots 6 .. 9 are asked in order; else slot 3's weapon and then, unless blocked, slot 0's. With an
// answer the manager's stored request (+0x910) is cleared, and the answer is dropped when a Firing state with a pending shot exists and the result is 1; without one the
// manager's stored request comes back (0x115dd50 / 0x115db00). An answer the manager may not fire now (vf33) is dropped unless its mode's flags have bit 1.
void WeaponPoll(PollWords& d, WeaponManager& m, WeaponPollEnv& env, WeaponManagerEnv& me);

struct FiringRequestEnv {
  virtual ~FiringRequestEnv() = default;
  virtual bool ManagerCanFire() = 0;                                   // the manager's vf33 (+0x108)
  virtual const uint8_t* ModeOf(uint64_t weapon, uint32_t index) = 0;  // 0x3737c80(weapon, index): +0x14 flags, +0x28 its shot index
  virtual void WeaponVf24(uint64_t weapon, uint32_t index) = 0;        // +0xc0: a mode with flag bit 1 fires without the Firing state
  virtual void WeaponCancel(uint64_t weapon, uint32_t index) = 0;      // vf26 (+0xd0): the result 2
  virtual void WeaponVf78(uint64_t weapon) = 0;                        // +0x270: the result 8
  virtual uint32_t HeroF_b70() = 0;                                    // [[manager + 0x8d8] + 0xb8] + 0xb70, a frame number (0x115df30)
  virtual uint32_t ShotCount(uint64_t weapon) = 0;                     // [weapon + 0x48] + 0xc8
  virtual uint32_t ShotClass(uint64_t weapon, uint32_t shot) = 0;      // the class id of [0x39848e0(config, shot) + 8]
  virtual void ShotAnnounce(uint64_t weapon, uint32_t shot) = 0;       // 0x113a320([cache + 0xb8], that object)
  virtual void RequestInit(uint8_t* request) = 0;                      // 0x146f0a0: the transition data's base
  virtual bool RequestFiring(const uint8_t* request) = 0;              // the manager's vf58 (+0x1d0)(manager, HeroWeaponStateFiring 0xb2639b0, request)
};
// 0x115df30(manager): the hero must change its state before the weapon fires: mode 3, or mode 2 unless the hero's frame word is newer than the mode's frame and not
// behind the frame counter.
bool FireNeedsHeroState(const WeaponManager& m, uint32_t heroFrame, uint32_t frame);
// 0x115e100(manager, &words, handle): the request stored for the hero's weapon transition; +0x920 takes the time unless a usable request with its weapon was there.
void StoreRequest(WeaponManager& m, const PollWords& d, WeaponManagerEnv& me);
// 0x146e350(driver): true when it requested HeroWeaponStateFiring. The results 1 and 9 ask for the shot (request +0x23 the handle's low word, +0x25 the manager's
// +0x874, +0x26 the result, +0x2a the trigger index); 2 cancels the trigger, 8 calls vf78; both clear the words.
bool WeaponFiringRequest(PollWords& d, WeaponManager& m, FiringRequestEnv& env, WeaponManagerEnv& me);

}  // namespace msm2::weapon
