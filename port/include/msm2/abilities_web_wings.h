// Web wings: HeroStateWingsuitGlideLocal per-frame flight (update 0x143fbe0 and its steps). Layouts of MSM2
// v1.131.0.0. docs/re/abilities/web-wings.md. The driver and both configs are kept as raw bytes addressed by
// their offsets in the original (field names in web-wings.md), because the flight code touches several
// hundred scattered fields.
#pragma once
#include <cstdint>
#include <cstring>

#include "msm2/camera.h"
#include "msm2/dropoff.h"
#include "msm2/math.h"
#include "msm2/state_air.h"

namespace msm2::abilities {

// Image offsets of the perk ClassInfos the flight code looks up on the actor.
constexpr uint32_t kPerkWingsDiveBoost = 0xb6b9ef0;
constexpr uint32_t kPerkWingsDrag = 0xb6b9ff0;
constexpr uint32_t kPerkWingsLift = 0xb6ba1f0;
constexpr uint32_t kPerkWingsSteer = 0xb6ba2f0;

template <uint32_t N>
struct Bytes {
  alignas(8) uint8_t b[N];
  template <class T>
  T get(uint32_t o) const {
    T v;
    std::memcpy(&v, b + o, sizeof v);
    return v;
  }
  template <class T>
  void set(uint32_t o, const T& v) {
    std::memcpy(b + o, &v, sizeof v);
  }
  float f(uint32_t o) const { return get<float>(o); }
  sf s(uint32_t o) const { return sf(get<float>(o)); }
  Vec3 v(uint32_t o) const { return get<Vec3>(o); }
  uint8_t u8(uint32_t o) const { return b[o]; }
  void setf(uint32_t o, float x) { set(o, x); }
  void setf(uint32_t o, sf x) { set(o, x.v); }
  void setv(uint32_t o, const Vec3& x) { set(o, x); }
};

using WingsuitGlideLocal = Bytes<0x838>;  // driver; H = [+0x508], S = [+0x510]
static_assert(sizeof(WingsuitGlideLocal) == 0x838);
using HeroWingsuitConfig = Bytes<0x160>;  // H
using WingsuitSetupConfig = Bytes<0x2a0>;  // S
using WingsPerkData = Bytes<0x40>;
// HeroSwingConfig +0xed8..+0xf2c (fall momentum after the glide, read by 0x1441160); offsets below are relative
// to +0xed8.
using WingsSwingMomentumConfig = Bytes<0x54>;
// HeroTraversalConfig ActionRewardData.WingsuitData +0x1fc0..+0x1fdf (read by 0x1440a10).
using WingsRewardConfig = Bytes<0x20>;         // 0x15a13e0(perk component): ramp +0x8/+0xc/+0x10/+0x14, values +0x18..

struct WingsEnv {
  // Actor_FindComponent on the perk's ClassInfo (image offset) is non-null.
  virtual bool HasPerk(uint32_t perk) = 0;
  // 0x15a13e0 / 0x15a23e0 on that component (only called when HasPerk).
  virtual const WingsPerkData& PerkData(uint32_t perk) = 0;
  virtual float TimeInState() = 0;  // 0x3673d70(driver), constant within a frame
  // Updraft volumes (authored MSM2 content; Los Santos has none): 0x29bd7b0 resolves the handle at +0x5d0,
  // 0x1024da0 finds a volume around the position +0x7b4 (radius 1 + [updraft cfg 0x107e2a0]+0x54).
  virtual bool UpdraftHandleLive(uint32_t handle) = 0;
  virtual bool UpdraftVolumeAt(const Vec3& pos) = 0;
  virtual void ClearTrackerUpdraftBit() = 0;  // [[[this+0x128]+0x250]+0x771] &= ~8 when the tracker exists
  // Row 2 of HeroCameraManager_GetCurrentMatrix 0x1059030 on [this+0x118].
  virtual Vec3 CameraForward() = 0;
};

// 0x143f7d0 after the config reload: aero drag scale +0x5c8 from the aero value
// [[[this+0x128]+0x250]+0x398] and the dive boost perk.
void WingsAeroDragScale(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float aero, WingsEnv& env);
// Sub-steps, h = dt/4.
void WingsDiveBoost(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h, WingsEnv& env);  // 0x143a690
void WingsDeployDrag(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float h);                 // 0x1439110
void WingsAero(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, const HeroWingsuitConfig& H, float h,
               WingsEnv& env);  // 0x14395e0
// 0x143b1f0 without an updraft volume. Inside a volume (or leaving one, updraft state +0x5d8 != 0) it traps:
// the volume push is not ported.
void WingsUpdraft(WingsuitGlideLocal& d, WingsEnv& env);
// 0x1441c70: turn rate +0x560 from stick x (+0x7dc), yaw limits, barrel roll scale and, after 0.33 s without
// stick (+0x7f0), alignment with the camera (or, in an updraft, with the sub-step start velocity); rotates
// the velocity about +Y.
void WingsSteer(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h, WingsEnv& env);
// 0x143a9e0: pitch input +0x574 from stick y (+0x7e0), dive rate +0x56c / rise rate +0x570, rotation of the
// velocity about its side axis within the pitch limits, speed kept from the energy balance with gravity +0x578.
void WingsPitch(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h);

// 0x143a340: after a mover contact (normal n), the velocity part along n shrinks by |v_n|*H+0xa0*dt and the
// rest by |v_n|*H+0xa4*dt (neither below 0).
void WingsImpact(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float dt, bool contact, const Vec3& n);
void WingsStrafe(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt);        // 0x1442920
void WingsDiveMomentum(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt);  // 0x143f9c0
// 0x14387d0: look-ahead avoidance from the collider's probe distances (this+0x1c0, 3x7, and this+0x40c, 2x4):
// eased yaw/pitch offsets 0x5b0/0x5b4 and the displacement offset 0x5a4..0x5ac.
void WingsLook(WingsuitGlideLocal& d, float dt, WingsEnv& env);

// Look-ahead probe issue 0x146ca60 (glide batch job, outside the state update).
struct WingsProbeEnv {
  virtual Vec3 ActorPosition() = 0;  // entity transform +0x30
  // Coll_IssueSweep 0x2c00900(world 0x9f57530, &handle, filter, from, to, radius, 2, ...): async sphere sweep.
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
};
void WingsIssueLookAhead(WingsuitGlideLocal& d, WingsProbeEnv& env);

// What the frame update reaches outside the driver.
struct WingsFrameEnv : WingsEnv {
  // Collider 0x146d050: Coll_GetResult(&handle) of a sweep from the last issue; hit position and the second
  // result vector (0x2bf1960). slot: 0..20 fan (row*7 + column), 21..24 right, 25..28 left side probes.
  virtual bool ProbeResult(int slot, uint32_t handle, Vec3* hit, Vec3* normal) = 0;
  // Camera leveling (0x105fce0, 0x1061950) and deploy shake 0x143dec0(this, 1), once 0.2 s after entry.
  virtual void DeployLeveling() = 0;
  virtual void CameraEffectTimerDone(float dt) = 0;  // 0x143f3b0 when +0x81c runs out
  virtual bool HighAltitude() = 0;                   // 0x34c9f50(0x34c8e20())
  virtual void TransitionTimerDone() = 0;            // 0x113a530([this+0x110]) when +0x780 runs out
  virtual uint32_t CreateGlideShake() = 0;  // HeroCameraManager vf 0xc0 'UpdateGlideShake' while +0x818 == 0
  virtual void GlideShake(uint32_t handle, float intensity) = 0;  // 0x2986730(handle) +0x270/+0x274
  // 0x2d38870 on the audio component 0xc0db720 (when the actor has one): 0x652cd104, 0xd28c9b42.
  virtual void AudioParams(float a, float b) = 0;
  // HeroCameraManager +0x14c = v, +0x158 = 1, then 0xf74520(+0xc98, &this+0x808).
  virtual void CameraHeading(const Vec3& v) = 0;
  // Mover [[this+0x128]+0xf8]: +0x1a8 contact flag, +0x16c contact normal (read by the impact step).
  virtual bool MoverContact(Vec3* normal) = 0;

  // Input step 0x1440cd0.
  virtual float Axis(uint32_t action, float deadzone) = 0;  // 0x348aad0([[this+0x130]+0x50], action, deadzone)
  virtual bool InputRampIn() = 0;                           // byte 0xbb50cf8
  virtual Vec3 TmStickDir() = 0;                            // 0x1136c70: TM+0x760
  virtual float TmStickIdle() = 0;                          // 0x1136cb0: TM+0x7d4
  virtual bool TmBit802_5() = 0;                            // 0x1138d20
  virtual Mat4 ActorMatrix() = 0;                           // [[this+0x10]] (identity 0xa019980 without one)
  virtual float TimeInPhase() = 0;                          // 0x3673d20(this, 0)
  virtual bool PitchInputNormal() = 0;                      // PlayerSettingsSystemGame vf63 0x162d580
  virtual bool YawInputInverted() = 0;                      // PlayerSettingsSystemGame vf64 0x162d5c0
  virtual bool FloorPoint(const Vec3& from, Vec3* hit) = 0; // 0xf0baa0(&from, hit, 1, actor)
  virtual bool DiveLocked() = 0;     // [cache+0x60] HeroAbilityLock_IsLocked 0x33cf2b0(0x45); false without one
  virtual bool DivePressed() = 0;    // 0x12d4a10(actor): kFallDive
  // View basis 0x1442590: glide constraint volume at the hero (0x102a250).
  virtual bool ViewVolume() = 0;
  // Updraft push 0x1442b80: push volume at the hero (0x102c150).
  virtual bool PushVolume() = 0;
  virtual void PostEvent(uint32_t hash) = 0;  // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this), ...)
  // Move 0x14414f0.
  virtual Vec3 Slipstream(const Vec3& v) = 0;  // 0x102c870(out, actor position, &v)
  virtual bool MoverDescends() = 0;            // mover +0x716 (0: the displacement's y is floored at 0)
  virtual Vec3 MoverVelocity() = 0;            // mover vf16 0x350f0e0(excludePlatform = 1)
  // 0x119f930: HeroStateWingsuitGlideAction message, displacement 0xcb86ef8f and facing 0xb37847ee.
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;

  // Swing exit 0x1441160.
  virtual const WingsSwingMomentumConfig& SwingMomentumConfig() = 0;  // GetHeroSwingConfig 0x107dd00 +0xed8
  virtual void FallMomentum(float a, float b, float c) = 0;  // HeroTraversalTracker_FallMomentum 0xf2d8d0
  virtual void FallMomentumBoost(float a, float b, float c) = 0;  // 0xf2d830(tracker, ...)
  // 0x1440a10.
  virtual const WingsRewardConfig& RewardConfig() = 0;  // GetHeroTraversalConfig 0x107e070 +0x1fc0
  virtual void GlideReward(float amount) = 0;  // 0x10f1ed0([cache+0x188], amount, 10, "Wingsuit Glide") if present
  virtual void GlideMeter(float amount) = 0;   // 0x10ece70([cache+0x180], amount, 10, "Wingsuit Glide") if present
  // Anim step 0x143e620. AnimRequest is 0x143d2a0's engine part (AnimGraph_Request, clip lookup, wingsuit anim
  // vars, graph params); nullptr when the clip is missing.
  struct AnimClip {
    float rate;        // clip +0x3f4
    float length;      // clip +0x400
    float exit_phase;  // EntityConfig_Range(clip, 0x3bff28c9)
    float range820;    // EntityConfig_Range(clip, 0x6d366ecc)
    bool vars;         // EntityConfig_FindWingsuit(clip, 0x91b1df61) found
    uint32_t vars_id;  // its +8
    float vars_f;      // the parsed anim vars float
  };
  virtual const AnimClip* AnimRequest(uint32_t hash, float blend) = 0;
  virtual float ClipRange(uint32_t hash) = 0;  // EntityConfig_Range(last requested clip, hash)
  virtual bool GraphPending() = 0;             // graph +0xa0 bit 0
  virtual bool GraphBlending() = 0;            // graph +0xa8 bit 0
  virtual bool GraphNearEnd(float window) = 0;  // 0x28cb900(graph, window, 0)
  virtual void SetGraphSpeed(float s) = 0;     // 0x28ce590(graph, s, 0)
  virtual bool AnimRateLocked() = 0;           // byte 0xb2600c4
  virtual float StateClockNow() = 0;           // time source of StateClock_Set 0x3676910 for this+0x700
  virtual bool TmCanDodge() = 0;               // 0x1139290(TM, 0)
  virtual bool ButtonPressed(uint32_t action, float buffer) = 0;  // HeroButtonCache_Pressed 0x1056720
  virtual bool DodgeManagerFree() = 0;         // [cache+0x168] null or !0x1087f60(mgr)
  virtual void DodgeStart(const Vec3& dir) = 0;  // HeroDodgeManager_Start 0x1088d40(mgr, 9, 0, &dir, 1)
  virtual void DodgeContinue() = 0;            // HeroDodgeManager_Continue 0x1089220
  // Pose 0x143ed00: 0x28cc750(anim graph [cache+0x50], 0) and float params 0x28cebc0(graph, hash, value).
  virtual float AnimGraphPhase() = 0;
  virtual void SetAnimParam(uint32_t hash, float value) = 0;
  // Intensity 0x1440430: global render params WingsuitSwoopIntensity (swoop), WingsuitDiveIntensity (dive) and
  // WingsuitSpeedLine_AlphaScale (alpha), _SpawnScale and _SpeedScale (lines).
  virtual void IntensityParams(float swoop, float dive, float alpha, float lines) = 0;
  // Wind 0x143c3a0: active wind source of the environment manager (0x1148a40 non-null with +0x5d set).
  virtual bool WindActive() = 0;

};

void WingsInput(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt, WingsFrameEnv& env);  // 0x1440cd0
void WingsUpdraftPush(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);                          // 0x1442b80
// 0x1442590: without a glide constraint volume (none in Los Santos; a volume traps) the identity basis and
// open limits.
void WingsViewBasis(WingsuitGlideLocal& d, WingsFrameEnv& env);
// 0x14414f0: entry blend of the velocity, displacement (velocity, strafe, offsets 0x764/0x6f4/0x5a4), mover
// velocity blend while 0x558 < 1, then the move message.
void WingsMove(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);
void WingsSwingExit(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);  // 0x1441160
void WingsRewards(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);    // 0x1440a10
void WingsCollide(WingsuitGlideLocal& d, WingsFrameEnv& env);  // 0x146d3b0 -> 0x146d050 (collider at +0x140)
void WingsAnim(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, const WingsuitSetupConfig& S, float dt,
               WingsFrameEnv& env);  // 0x143e620
void WingsPose(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);       // 0x143ed00
void WingsIntensity(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env);  // 0x1440430
// 0x143c3a0 without wind (none in Los Santos; an active wind source traps).
void WingsWind(WingsuitGlideLocal& d, WingsFrameEnv& env);

// 0x143fbe0 WingsuitGlideLocal::Update after the config reload (the caller passes H and S); aero as in
// WingsAeroDragScale.
void WingsUpdate(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, const WingsuitSetupConfig& s, float aero,
                 float dt, WingsFrameEnv& env);

// DeployLeveling's TargetSettle description for override slot 0 (0x143fbe0), from the HeroCameraManager vf16
// (vtable +0x80) matrix: the flattened camera forward pitched 8 deg about the camera's right row, rates scaled by
// its angle to the forward. The debug name (+0x38, 'Hero::HeroStateWingsuitGlideLocal::TriggerCameraLeveling') is
// left 0; 0x105fa00 does not keep it.
camera::CameraSettleDesc WingsLevelingSettle(const Mat4& camera);

// 0x143dec0(driver, leveling): the deploy camera shake's amplitude (instance +0x270) from the carried vertical speed
// +0x51c, or false for no shake (speed above the high end). OnEnter calls it with leveling 0 (-40..-20 m/s, x0.8),
// the update's deploy leveling with 1 (-30..-10 m/s). The shake is HeroCameraConfig ShakeWingsuitDeploy through
// HeroCameraManager vf 0xc0 (stopPrev 0, flag 1, 'Hero::HeroStateWingsuitGlideLocal::TriggerDeployCameraShake').
bool WingsDeployShake(const WingsuitGlideLocal& d, bool leveling, float* amplitude);

// TransitionData passed to OnEnter (rdx): +0x21 state byte, +0x24 entry anim hash (0 = default), +0x28 velocity,
// +0x34 -> +0x780, +0x38 -> +0x55c, +0x3c -> +0x824, +0x40 no entry anim, +0x41 fast entry, +0x42 keep the
// graph, +0x43 bit 0 (no deploy blend).
using WingsEnterData = Bytes<0x48>;

struct WingsEnterEnv {
  // 0x14367a0 tail: when [0x107e260(actor+0x80)]+0x280, [[actor]+0x60]->vf10(1, 2, 0.0).
  virtual void BaseEnterNotify() = 0;
  virtual float GameSetting(uint32_t id) = 0;  // 0x3603c70(0xb6c9270, id)
  // The current graph node (Handle_Get [anim+0x70], EntityRegistry_Lookup) has hash 0x8cf29450.
  virtual bool GraphInGlide() = 0;
  virtual bool ForceEnterAnim() = 0;  // byte 0x99e838c
  virtual void GraphReset() = 0;      // 0x28cb150(anim, 0)
  virtual void AnimRequestBool(uint32_t var, bool v) = 0;  // 0x28daca0 on the request just made
  virtual float AnimParam(uint32_t hash) = 0;              // 0x28d2a10(anim+0x70, &v = 0, hash, 1)
  // Swing component [actor comp +0x250]: mode +0x130; 0xf329f0(1, 0, 0) and 0xf32690 end the swing;
  // 0xf30120 returns +0x338, +0x334 and the rate.
  virtual uint32_t SwingMode() = 0;
  virtual void SwingEnd() = 0;
  virtual void SwingCarry(float* a, float* b, float* rate) = 0;
  virtual void DeployCameraShake() = 0;     // 0x143dec0(driver, 0)
  virtual void FastEntryEffect(float v) = 0;  // 0x33341a0(component of the entity [[actor+0x108]+0x1a8], v)
  // [[actor+0x108]]+0xcdf = fast, +0x80 = 1, +0x84 = 2; 0x1136250([driver+0x110]); [[actor+0x2d8]]+0x240 = 2;
  // two 0x29b9ef0 message subscriptions.
  virtual void EnterNotify(bool fast) = 0;
};

// 0x14370c0 HeroStateWingsuitGlideLocal::OnEnter. The collider's driver pointer (+0x1b8) and the config
// pointers (+0x508, +0x510) are engine pointers the host owns. s is the setup config 0x143f7d0 loads.
void WingsEnter(WingsuitGlideLocal& d, const WingsEnterData& a, const WingsuitSetupConfig& s, float aero,
                WingsFrameEnv& frame, WingsEnterEnv& env);

struct WingsExitEnv {
  // 0x1436800: HeroStateBaseLocal_OnExit 0x119f330, then [[actor]+0x60]->vf11(1, 2).
  virtual void BaseExit() = 0;
  // Traversal component [actor+0x108] when present: 0x1062330(comp, shake, fade), comp +0x14c..+0x158 = 0,
  // 0xf73920(comp+0xc98).
  virtual void StopGlideShake(uint32_t shake, float fade) = 0;
  // 0x113a500([actor+0xb8]) when present; then 0x113a610([driver+0x110], 1) when the next state (rdx) is
  // 0xb2604c0.
  virtual void ExitNotify() = 0;
  // Swing component [actor+0x250] when present: +0x771 = (x & ~8) | 0x10; 0xf33500(carry); then
  // 0xf33090(0.5, 1.25) when flag20 (+0x831 bit 5), else 0xf330b0.
  virtual void SwingHandoff(float carry, bool flag20) = 0;
  virtual void ConsumeButton(uint32_t action) = 0;  // HeroButtonCache_Consume 0x1056b90([driver+0x110]+0x60, ...)
};

// 0x1437f10 HeroStateWingsuitGlideLocal::OnExit.
void WingsExit(WingsuitGlideLocal& d, WingsFrameEnv& frame, WingsExitEnv& env);

// HeroStateWingsuitGlide's state OnEnter vf11 0x14368f0 / OnExit vf13 0x1436940, with HeroStateWingsuitBase vf11
// 0x1436430 / vf13 0x1436490, around the driver's OnEnter / OnExit above. Their HeroMacroState 0x10000000 is the
// host's macro for the glide; the state object's +0x100 / +0x104 (read by 0x1436f17's check) are not hosted.
struct WingsStateEnv {
  virtual void MoverFlags(bool set) = 0;               // 0x119e1c0 / 0x119e210(actor): mover +0x77c |= / &= ~0xa0
  virtual void WingsMesh(bool show, float delay) = 0;  // 0xf33320(tracker, show, delay)
  virtual void Timer308(float t) = 0;                  // 0xf33560(tracker, t)
  // 0xf2d4a0(tracker, 0x1436ff0, 1): WingsZipHide runs at the state change that ends the web zip.
  virtual void ZipExitHide() = 0;
};
// The next state as 0x1436940 tests it (0x29ba530): IsA HeroStateJump 0xb245e90 (Fall and the jumps),
// HeroStateCombatChoreoBase 0xb22f4c0, HeroStateWebZip 0xb2550a0, HeroStateWingsuitBase 0xb25fdc0.
enum class WingsNext { Jump, CombatChoreo, WebZip, Wingsuit, Other };
// The mover's own fall off (+0x77c 0xa0, as on every recorded glide frame: 0x80a0, vyLimit 0), then the wings mesh
// shown 0.3 s after the deploy.
void WingsStateEnter(WingsStateEnv& env);
// The mover flags cleared; the mesh hides 0.25 s after the exit into a HeroStateJump or a web zip of kind 4 (td
// +0x93: the zip button held), 0.01 s into combat choreo, else at once (then +0x308 = 0.1); not into another
// wingsuit state. Every web zip registers ZipExitHide. The effect 0x2a3eea0 (hash 0x9e4ff0a) 0x1436490 spawns is
// not ported.
void WingsStateExit(WingsNext next, uint32_t zipKind, WingsStateEnv& env);
// 0x1436ff0 (state change after ZipExitHide): into HeroStateSwingJump 0xb2544a0 the mesh hides 0.25 s later and
// 0x1436f70 is registered for the next state change (returns true); else it hides at once.
bool WingsZipHide(bool intoSwingJump, WingsStateEnv& env);
// 0x1436f70: hides 0.25 s later into HeroStateWingsuitGlide 0xb25ffc0, else at once.
void WingsSwingJumpHide(bool intoGlide, WingsStateEnv& env);

// Landing requests of 0x143d9d0 (HeroState_RequestTransition 0x119fac0). JumpLandIdle 0xb250bc0, data from
// 0x1365e90: +0x40, +0x44, +0x48 hash, +0x33 = f33; settled: +0x4c dword 0x101000c, +0x50 word 0x100; else
// +0x4c byte 0xb, +0x4f byte 1.
struct WingsLandIdle {
  float f40, f44;
  uint32_t hash48;
  bool settled;
  uint8_t f33;
};
// JumpLand 0xb246af0, data from 0x12e5f60: +0x4c, +0x50, +0x54, +0x58 byte, +0x45 byte, then
// 0x13020c0(data, &dir, 0), then float +0x3f and +0x48 hash.
struct WingsLand {
  float f4c, f50, f54;
  uint8_t f58, f45;
  Vec3 dir;
  float f3f;
  uint32_t hash48;
};

// What CheckTransitions 0x14378d0 obtains from other systems. Transition slots of the HeroTransitionManager
// [driver+0x110] (vtable offset, function, arguments) return true when the target state accepted.
struct WingsCheckEnv {
  virtual double FrameDt() = 0;     // double at image 0xc10e700
  virtual bool TmF7c4Bit30() = 0;   // [tm+0x7c4] bit 30
  virtual bool AssistMode() = 0;    // 0x11392d0: game setting 0x5a (0x3603cd0) == 1
  virtual float StateClockSince() = 0;  // 0x3676890(driver+0x700): max(clock now - [+0x704], 0)
  virtual float HeroGravity() = 0;      // 0xf2fcf0(actor)
  virtual float MoverF6dc() = 0;        // [[driver+0x128]+0xf8]+0x6dc
  virtual float MoverF6e0() = 0;        // [[driver+0x128]+0xf8]+0x6e0
  // Swing tracker [actor comp +0x250]: 0xf30f70, 0xf37b80(t, x), 0xf2f010(t, x).
  virtual bool LandingEnabled() = 0;
  virtual bool LandingIdle(float t, float x) = 0;
  virtual void LandingPredict(float t, float x) = 0;
  virtual uint8_t Tm1138820() = 0;      // 0x1138820(tm)
  virtual bool RequestLandIdle(const WingsLandIdle& r) = 0;
  virtual bool RequestLand(const WingsLand& r) = 0;

  virtual bool Tm7a0() = 0;                    // +0x7a0 0x11319b0 (1, &zero vector)
  virtual bool Swing() = 0;                    // +0x3b8 0x1119d70 TransitionSwing (0)
  virtual bool WingsuitStop() = 0;             // +0x470 0x1120c40
  virtual bool WebZipEarly(uint32_t a) = 0;    // +0x3e0 0x111b670 (a, 0, 0)
  virtual void Tm113a610() = 0;                // 0x113a610(tm, 0)
  virtual bool WebLineFire() = 0;              // +0x260 0x110c8a0 (0, 1)
  virtual bool SwingCorner(uint32_t b) = 0;    // +0x3c8 0x111a870 (2, b)
  virtual bool AirTrick(float gravity) = 0;    // +0x808 0x1133780 (SwingJumpData 0xf3b840 +0x18 = gravity, 0.0f, 0, 0)
  virtual bool Jump() = 0;                     // +0xe0 0x1105420 (0.2f, 0, 0, 0, 0, 0, -1.0f, -1)
  virtual bool Drag() = 0;                     // +0x490 0x11210b0 (0, 0, 0, 1, 0, 0)
  virtual bool LedgeGrab() = 0;                // +0x2b0 0x1110150 (0x14, 0)
  virtual bool WallRun(uint32_t flags, float f) = 0;  // +0x5c8 0x1127070 (flags, 0, 0, f)
  virtual bool Swim() = 0;                     // +0x700 0x112ede0 (0x7855324c, 0, 0)
  virtual bool Pickup() = 0;                   // +0x758 0x1130c50 (1)
  virtual bool WebYank() = 0;                  // +0x270 0x110dd50
  virtual bool Tm668() = 0;                    // +0x668 0x112c300 (xmm1 -1.0f, r8 0, xmm3 -0.9f, 0)
  virtual bool PowerJump() = 0;                // +0x130 0x1107910
  virtual bool VenomDash() = 0;                // +0x128 0x11076e0
  // +0xb0 0x1103dc0 TransitionFall(&vel, 1, data): FallRequest 0x1134e30 with +0x00 hash, +0x0c hashC,
  // +0x98 bit 4 and +0x99 bit 0 = flag.
  virtual bool Fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) = 0;
  virtual void Tm113a520() = 0;                // 0x113a520(tm)
};

// 0x14378d0 HeroStateWingsuitGlideLocal::CheckTransitions; true when a transition was taken.
bool WingsCheckTransitions(WingsuitGlideLocal& d, WingsFrameEnv& frame, WingsCheckEnv& env);

// Glide entry from the air and swing states: HeroTransitionManager vf +0x468 TransitionWingsuitGlide 0x1120960,
// its button/height/air-time test 0x1138ee0 and the deploy velocity 0x1135b90. TM fields read: +0x740/+0x748
// camera forward, +0x79c stick, +0x7a8 hero velocity, +0x7c4, +0x7d0, +0x7ec, +0x7ff, +0x801, +0x802,
// +0xae0, +0xae5, +0xb01, +0xb1d; written on failure +0xae0, +0xae4, on success +0xae6, +0xaec.
struct WingsTransitionEnv {
  virtual int GameSetting(uint32_t id) = 0;                       // 0x3603cd0(.data 0xb6c9270, &id)
  virtual int InputMode() = 0;                                    // .data 0xbae9018
  virtual bool ButtonTap(uint32_t action, float window) = 0;      // 0x10569d0(cache, action, window, .data 0xc27a008, 0, 0)
  virtual bool ButtonPressed(uint32_t action, float window) = 0;  // 0x1056720(cache, action, window, 0, 0)
  virtual bool ButtonHeld(uint32_t action) = 0;                   // 0x1056910(cache, action, 1)
  virtual void ConsumeButton(uint32_t action) = 0;                // 0x1056b90(cache, action, 0, 0, 0)
  // Hero air state component (Actor_FindComponent type 0xb245e90): 0 none, 1 HeroStateAirDodge, 2 another.
  virtual int AirState() = 0;
  virtual float AirStateTime() = 0;     // State_TimeInState 0x3673d70
  virtual float AirStateAirTime() = 0;  // vf +0xe0 (0x12dce10)
  virtual bool NearGround(float a, float b) = 0;  // 0xf0c150(a, b, actor)
  virtual bool PushVolume() = 0;                  // 0x102c150(tm+0x710)
  virtual bool UpdraftVolume() = 0;               // 0x1024da0(tm+0x710, 0)
  virtual const uint8_t* Mover() = 0;      // [[tm+0x658]+0xf8]: +0x278, +0x440, +0x444, +0x6e0
  virtual const uint8_t* Abilities() = 0;  // [[tm+0x658]+0x128]+0xbaa4: 0x34-byte entries, state +0, flags +0x14
  virtual float SwingTracker3f8() = 0;     // [[tm+0x658]+0x250]+0x3f8
  virtual Vec3 MoverVelocity() = 0;        // mover vf +0x80
  virtual bool RequestGlide(const WingsEnterData& a) = 0;  // SSM_RequestState 0x3676d30(HeroStateWingsuitGlide 0xb25ffc0)
};
// 0xf0c150(a, b, actor) on the hero's DropoffHunter: true at the first probe (of 24, in order) whose issued start
// lies within a horizontally of the hero and within the forward distance +0x48c and that found no floor or a floor
// more than b below the hero; false at the first probe beyond either distance.
bool WingsDropoffNear(const dropoff::DropoffHunter& D, const Vec3& hero, float a, float b);
bool WingsInputTest(const state::TransitionManager& tm, bool buffered, WingsTransitionEnv& env);
void WingsDeployVelocity(const state::TransitionManager& tm, Vec3* vel, float* blend);
// flags: bit 0 -> data +0x40, bit 1 buffered input, bit 2 -> +0x41 and +0x3c, bit 3 -> +0x42 (keep the mover
// velocity), bit 4 ignores +0xae5, bit 5 anim 0xecdcf64e. arg > 0 skips the input and speed tests.
bool WingsTransition(state::TransitionManager& tm, uint32_t flags, const Vec3* vel, const float* arg, uint32_t anim,
                     WingsTransitionEnv& env);

}  // namespace msm2::abilities
