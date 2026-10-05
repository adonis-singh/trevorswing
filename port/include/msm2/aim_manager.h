// HeroAimManagerLocal ([HeroPointerCache+0x128], ClassInfo 0xb21f680, 0xcab0 bytes): the aim mode (LT) and its type,
// the SyncField +0x58 whose value +0x68 every "aim set" reader takes ([cache+0x128] +0x68 != 0). Its per-frame batch
// 0x10461a0 -> 0x104d500 calls the update 0x104c100 (also reached through 0x10478a0 and 0x104a8f0, which set +0xc9af).
// RE notes: docs/re/abilities/slingshot.md "Aim mode".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/aim_view.h"

namespace msm2::aim {

// The manager's words the update and its helpers read and write (activation 0x10455e0 sets the ones it names).
struct AimManager {
  uint8_t pad0[0x68];
  int32_t type;             // +0x68 SyncField value: 0 off, 1 aim, 2 aim latched (setting 0x99e7514 modes 1..3)
  uint8_t pad6c[0x90 - 0x6c];
  ViewColl view[5];         // +0x90 the camera view collision records (msm2/aim_view.h)
  uint8_t pad1d0[0xb9e0 - 0x1d0];
  uint8_t cameraCut;        // +0xb9e0 entering type 1 cuts the camera (0x105bf70); the activation's 0x10410c0 zeroes it
                            //        (+0x1d8 block +0xb808), the aim target update 0x10434b0 writes it
  uint8_t padb9e1[0xba74 - 0xb9e1];
  uint32_t release;         // +0xba74 handle 0x1047450 releases (0x29bd730)
  uint32_t input;           // +0xba78 handle written by 0x104d500 each frame: the object 0xfebb40 updates
  uint32_t quiet;           // +0xba7c handle written by 0x104d500: its +0x48 byte mutes events, lock 0x2d, slow motion
  uint8_t padba80[0xc988 - 0xba80];
  int32_t entered;          // +0xc988 1 at an entry, 0 at an exit (activation 0)
  int32_t latched;          // +0xc98c 1 entering type 2, 0 leaving it (activation 0)
  float minTime;            // +0xc990 MinAimModeDuration left, counted down by the frame dt (activation 0)
  float hold;               // +0xc994 how long the aim binding has been held (activation 0)
  float slowDelay;          // +0xc998 slow motion StartDelay left (activation 0)
  float slowCooldown;       // +0xc99c > 0 blocks the slow motion (activation 0)
  float slowMax;            // +0xc9a0 slow motion MaxDuration (activation 0)
  uint8_t slowEnabled;      // +0xc9a4 activation 1; only HeroStateARMinigameLocal vf11/vf13 change it
  uint8_t events;           // +0xc9a5 the start/stop events (activation 1)
  uint8_t turning;          // +0xc9a6 blocks the slow motion; set by ledge / run states (activation 0)
  uint8_t padc9a7;
  int32_t slowState;        // +0xc9a8 0 idle, 1 delaying, 2 requested (activation 0)
  uint8_t heldBand;         // +0xc9ac 0x29de910's last answer on the aim binding (activation 0)
  uint8_t released;         // +0xc9ad the aim was left and the binding not let go since (activation 1)
  uint8_t skip;             // +0xc9ae no entry this frame (0x1046fa0 sets it; the update clears it) (activation 0)
  uint8_t force;            // +0xc9af enter regardless of the hold (0x104a8f0 sets it, 0x10478a0 clears it)
  uint8_t fc9b0;            // +0xc9b0 cleared at an entry (activation 0)
  uint8_t padc9b1[3];
  int32_t fc9b4;            // +0xc9b4 -1 at an entry
  uint8_t padc9b8[0xc9bc - 0xc9b8];
  int32_t fc9bc;            // +0xc9bc 0 at 0x1047450
  int32_t fc9c0;            // +0xc9c0 -1 at 0x1047450
  int32_t fc9c4;            // +0xc9c4
  int32_t fc9c8;            // +0xc9c8
  int32_t fc9cc;            // +0xc9cc
  uint8_t fc9d0;            // +0xc9d0
  uint8_t fc9d1;            // +0xc9d1 0x1047780 clears the [cache+0x1a8] flag 0x10 hold
  uint8_t padc9d2[0xc9d8 - 0xc9d2];
  uint32_t fc9d8;           // +0xc9d8 an id 0x1047450 ends with 0xdf7820(id, 0)
  uint8_t padc9dc[0xc9e4 - 0xc9dc];
  int32_t fc9e4;            // +0xc9e4 -1 at an entry (activation -1)
  int32_t fc9e8;            // +0xc9e8 0 at an entry
  uint8_t padc9ec[0xca5c - 0xc9ec];
  uint8_t setting54;        // +0xca5c game setting 0x54 != 0, rewritten every update
  uint8_t padca5d[0xca74 - 0xca5d];
  int32_t lockOn;           // +0xca74 0x1049200 sets, 0x1049250 clears; nonzero blocks the slow motion
  uint8_t padca78[0xcab0 - 0xca78];
};
static_assert(offsetof(AimManager, type) == 0x68 && offsetof(AimManager, view) == 0x90 &&
              offsetof(AimManager, cameraCut) == 0xb9e0 &&
              offsetof(AimManager, release) == 0xba74 && offsetof(AimManager, quiet) == 0xba7c &&
              offsetof(AimManager, entered) == 0xc988 && offsetof(AimManager, hold) == 0xc994 &&
              offsetof(AimManager, slowEnabled) == 0xc9a4 && offsetof(AimManager, slowState) == 0xc9a8 &&
              offsetof(AimManager, heldBand) == 0xc9ac && offsetof(AimManager, force) == 0xc9af &&
              offsetof(AimManager, fc9b4) == 0xc9b4 && offsetof(AimManager, fc9bc) == 0xc9bc &&
              offsetof(AimManager, fc9d0) == 0xc9d0 && offsetof(AimManager, fc9d8) == 0xc9d8 &&
              offsetof(AimManager, fc9e4) == 0xc9e4 && offsetof(AimManager, setting54) == 0xca5c &&
              offsetof(AimManager, lockOn) == 0xca74 && sizeof(AimManager) == 0xcab0);

// The fields 0x10455e0 (the activation) writes that the update and the view collision read.
void AimManagerActivate(AimManager& m);

// HeroAimModeConfig (0x808) as 0x1045390 finds it: [[cache+0x80]+0x48]+0x900, null without [cache+0x80].
struct AimModeConfig {
  uint8_t pad0[0x30];
  float minDuration;     // +0x30 MinAimModeDuration
  uint8_t pad34[4];
  uint8_t repress;       // +0x38 AimingRequiresRepress: the binding's press edge 0x29df5b0 instead of AnalogAbove
  uint8_t pad39[0x1d0 - 0x39];
  float slowScale;       // +0x1d0 TimeScaleData (+0x1c8) TimeScale
  float slowDelay;       // +0x1d4 StartDelay
  float slowMax;         // +0x1d8 MaxDuration
  float slowTimeOut;     // +0x1dc TimeOut
  uint8_t pad1e0[0x808 - 0x1e0];
};
static_assert(offsetof(AimModeConfig, minDuration) == 0x30 && offsetof(AimModeConfig, repress) == 0x38 &&
              offsetof(AimModeConfig, slowScale) == 0x1d0 && sizeof(AimModeConfig) == 0x808);

// The globals the update reads.
struct AimGlobals {
  double frameDt;        // f64 0xc10e700, narrowed by vcvtpd2ps
  int32_t control;       // 0x99e7514 aim control setting: 0 hold, 1 analog threshold, 2 toggle button, 3 combat
  uint8_t g50cf8;        // byte 0xbb50cf8: with the 0xff5f38cd aim action, no hold threshold
};

// Callees of the update 0x104c100 and its helpers; [cache] is +0x48. Input queries take the binding of `action` on
// [cache+0xa0] +0x50 through 0x29e1050 and answer -1 when either is missing.
struct AimManagerEnv {
  virtual bool HasLock() = 0;                       // [cache+0x60]
  virtual bool LockHas(uint32_t bit) = 0;           // [cache+0x60] vf+0x70(bit), false without
  virtual void LockAdd(uint32_t bit, uint32_t set) = 0;      // [cache+0x60] vf+0x50(bit, set, 0.0)
  virtual void LockRelease(uint32_t bit, uint32_t set) = 0;  // [cache+0x60] vf+0x58(bit, set)
  virtual uint32_t GameSetting(uint32_t id) = 0;    // 0x3603cd0(.data 0xb6c9270, &id)
  virtual bool HasSelector() = 0;                   // [cache+0x78]
  virtual int32_t SelectorMode() = 0;               // 0x1069280([cache+0x78])
  virtual uint32_t ActorHandle() = 0;               // *0x29ba730(manager)
  virtual bool ActorHeld(uint32_t h) = 0;           // 0x3362cc0(h, 0)
  virtual bool ActorFree(uint32_t h) = 0;           // 0x34711b0(h)
  virtual bool HasMacro() = 0;                      // [cache+0xa8]
  virtual bool MacroHas(uint32_t bits) = 0;         // [cache+0xa8] vf+0x60(bits): HeroMacroState +0x4c & bits
  virtual bool HasCombat() = 0;                     // [cache+0xd0]
  virtual bool CombatAction() = 0;                  // 0x115bac0([cache+0xd0], 0) != null
  virtual uint32_t ActionFlags() = 0;               // that action's vf+0x70()
  virtual void ActionPoll() = 0;                    // that action's vf+0x3c8()
  virtual uint8_t ActionF624() = 0;                 // that action's +0x624
  virtual bool HasCamera() = 0;                     // [cache+0x108] HeroCameraManager
  virtual bool CameraActive() = 0;                  // 0x105e270(cm, 0)
  virtual bool CameraIdle() = 0;                    // 0x105e100(cm, 0)
  virtual const AimModeConfig* Config() = 0;        // 0x1045390
  virtual bool HasInputMap() = 0;                   // [cache+0xa0] +0x50
  virtual int32_t InputAbove(uint32_t action, const float* threshold) = 0;  // Input_AnalogAbove 0x29df9b0
  virtual int32_t InputPressed(uint32_t action) = 0;   // 0x29df5b0(map, binding, null)
  virtual int32_t InputHeld(uint32_t action) = 0;      // 0x29de910(map, binding, null)
  virtual bool Setting53() = 0;                     // 0x1138610: game setting 0x53 == 1 or int 0xbae9018 == 1
  virtual float TriggerB8() = 0;                    // [cache+0xb8] +0x7f0
  virtual void TargetTick() = 0;                    // 0xfc6450([cache+0x208], 0.0)
  virtual bool HasInputObject() = 0;                // 0x29bd7b0(+0xba78)
  virtual void InputObjectUpdate() = 0;             // 0xfebb40(that object), answer unused
  virtual int32_t QuietF48() = 0;                   // 0x29bd7b0(+0xba7c) +0x48, -1 when it resolves to nothing
  virtual bool ButtonPressed(uint32_t action) = 0;  // HeroButtonCache_Pressed 0x1056720([cache+0x68], action, 0.0, 0, 0)
  virtual void ButtonConsume(uint32_t action) = 0;  // HeroButtonCache_Consume 0x1056b90([cache+0x68], action, 0.0, action, 0)
  virtual const float* AnalogThresholds() = 0;      // [cache+0x328] +0xf0 (type 0/1) and +0xf4 (type 2)
  virtual void Event(uint32_t hash, uint32_t handle) = 0;  // 0x2a3eea0(0xbb51c20, hash, handle, &handle, 1, 0, ...)
  virtual void SyncDirty() = 0;                     // +0x58 vf+0x20(1)
  // [[cache+0x108] +0x1a8] through 0x28a8970, its LookCameraMover (0xc200760): +0x282 = v; false when either is missing.
  virtual bool LookMoverGyro(uint8_t v) = 0;
  virtual void CameraCut(float time) = 0;           // 0x105bf70([cache+0x108], time, &zero, 0, 0)
  virtual bool PerchTargetF9c() = 0;                // [cache+0x248] and 0x10c0f60: its +0xf9c
  virtual void TimeScale(float scale) = 0;          // 0x2db0190(.data 0x9f97420, 0xc, scale, -1.0, 0, 0)
  virtual bool HasEffects() = 0;                    // [cache+0x1a8]
  virtual void EffectsClear(uint32_t flag) = 0;     // 0xf26f00([cache+0x1a8], flag)
  virtual int32_t EffectsCurrent() = 0;             // *0xf27050([cache+0x1a8], &out, 0)
  virtual void EffectsStop() = 0;                   // 0xf26f10([cache+0x1a8], 0)
  virtual void ReleaseHandle() = 0;                 // 0x29bd730(+0xba74)
  virtual void EndId(uint32_t id) = 0;              // 0xdf7820(id, 0)
};

bool AimAllowed(const AimManager& m, AimManagerEnv& env);           // 0x10471a0
bool AimSlowMotionReady(const AimManager& m, const AimGlobals& g, AimManagerEnv& env);  // 0x1047340
void AimSlowMotion(AimManager& m, bool now, AimManagerEnv& env);    // 0x104b180
void AimStop(AimManager& m, AimManagerEnv& env);                    // 0x1047450 (with 0x1047780)
void AimManagerUpdate(AimManager& m, float dt, const AimGlobals& g, AimManagerEnv& env);  // 0x104c100

}  // namespace msm2::aim
