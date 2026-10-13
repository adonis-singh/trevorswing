// The hero's own time scale: HeroTimeScaleManager (Hero::, ClassInfo 0xb223b40; [cache+0xb0]), the air assist the melee system asks of it
// ([cache+0x178]: 0x10b9400 / 0x10b95e0 / 0x10b6c30) and the ActorTimeScaleMatchRealTime component it keeps on the hero actor (ClassInfo 0xc2039b0,
// 0x68 bytes). From the disassembly of Spider-Man2.exe 1.131.0.0; RVAs image-relative. docs/re/web-shooter.md "Round nineteen".
//
// What it does: a record asks for a world scale and a hero scale, both in real time, for a duration with linear blends. Each frame the manager's
// update sets the first running record's world scale on its time scale channel (0x2db0190; the system's resolve moves the global scale to it) and
// gives the hero's scale to the match component, whose update sets the actor's time scale to hero / world, so the hero's components run at the
// hero's scale of real time while the world runs at the world's. The air shot (HeroStateAirFireLocal's listener 0x1222150) asks for
// HeroMeleeConfig.AirAssistFireGadget in record 4 on channel 19 (kAirAssist).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/timescale.h"

namespace msm2::timescale {

// ---- HeroTimeScaleManager -----------------------------------------------------------------------------------------------------
//   +0x10 the actor   +0x48 the match component's handle   +0x4c + 0x28 i: record i of six
//   +0x21c record 3's target handle   +0x220 the channel last set (-1: none)   +0x228 the hero's cache
// A record: +0 HeroTimeScale, +4 WorldTimeScale, +8 the hero's scale at the start (global x actor), +0xc the global scale at the start,
// +0x10 the duration left (on the update's dt), +0x14 BlendInTime, +0x18 BlendOutTime, +0x1c the blend's time left (real time), +0x20 the channel,
// +0x24 flags (bit 0 blending out, bit 1 the request's +0x1c, bit 2 AllowExternalTimeScaleToAffectHero, bit 3 running).
struct HeroManager {
  alignas(16) uint8_t b[0x230];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t { kMatch = 0x48, kRecords = 0x4c, kRecordSize = 0x28, kTarget3 = 0x21c, kChannel = 0x220 };
  enum : size_t { kHero = 0, kWorld = 4, kStartHero = 8, kStartWorld = 0xc, kDuration = 0x10, kBlendIn = 0x14, kBlendOut = 0x18, kLeft = 0x1c, kRecChannel = 0x20, kFlags = 0x24 };
};
constexpr int kHeroRecords = 6;

// The request of 0x1100b70 (0x20 bytes on the caller's stack).
struct HeroRequest {
  int32_t record;
  float hero, world, duration, blendIn, blendOut;
  int32_t channel;
  uint8_t flag2;          // +0x1c -> the record's flag bit 1 (the match component then keeps the actor's scale at 1 or above)
  uint8_t allowExternal;  // +0x1d -> bit 2
};

struct HeroManagerEnv {
  virtual ~HeroManagerEnv() = default;
  virtual float ActorScale() = 0;                      // [[mgr+0x10]+0x90]
  virtual double SimDt() = 0;                          // .data 0xc10e6e8
  virtual bool Target3Gone(uint32_t handle) = 0;       // 0x28b6720(0xba9da60, handle) is null or its +4 has bit 21
  virtual uint8_t UserFlags() = 0;                     // [[[mgr+0x228]+0x1f0]+0x16c] (bit 2: record 5 alone decides nothing)
  virtual bool MatchSet(float hero, bool atLeastOne) = 0;        // 0x29bd7b0(mgr+0x48): the component's +0x64 and +0x60 (0x33684a0); false without it
  virtual uint32_t MatchCreate(float hero, bool atLeastOne) = 0;  // 0x28a42c0(actor, 0xc2039b0, prius {MaxTime -1, BlendOutTime 0, hero, atLeastOne}): its handle
  virtual void MatchRemove() = 0;                      // 0x29bd730(mgr+0x48)
  virtual void ChannelClear(uint32_t channel) = 0;     // 0x2daf240(system, channel)
  virtual void ChannelSet(uint32_t channel, float scale, int32_t type) = 0;  // 0x2db0190(system, channel, scale, -1.0, null, type)
};

// 0x1100b70: record `r.record` starts from the scales of now.
void HeroStart(HeroManager& m, const HeroRequest& r, const System& s, HeroManagerEnv& e);
// 0x11006d0: a running record blends out over `blendOut` (negative: its own BlendOutTime), or ends at once when that is not above 0.
void HeroStop(HeroManager& m, uint32_t record, float blendOut);
// 0x1100990
bool HeroRunning(const HeroManager& m, uint32_t record);
// 0x1100c90 (the component's update; dt is the manager's own, the hero actor's).
void HeroUpdate(HeroManager& m, const System& s, float dt, HeroManagerEnv& e);

// ---- the manager's channel watcher (0x11009b0; the hero cache's per-frame pass 0xf081c0 calls it on [cache+0xb0]) --------------------------------
// After the records (+0x13c + 8 c, c < 0x1c): the channel's scale as the last call saw it (float), a byte "a rise was announced" (+0x140 + 8 c) and a
// byte "a fall was announced" (+0x141 + 8 c). A channel whose scale (TimeScaleSystem +0x18 + 4 c, 0x2daf300) fell below the last one announces
// HeroTimeScaleDecreasingStartEvent once (until a rise), one that rose announces HeroTimeScaleIncreasingStartEvent once (until a fall); a channel at 1.0 forgets both.
// The Conduits answer these with the takedown's time scale sounds (hero_aud_shared: Channel kHeroMeleeKill).
constexpr size_t kWatchBase = 0x13c;
enum : uint32_t { kEventScaleFalls = 0x9526af7e, kEventScaleRises = 0x898032ff };
struct ChannelEnv {
  virtual ~ChannelEnv() = default;
  // 0x29ba730(manager, &out) gives the sender handle; 0x2a3eea0(0xbb51c20, hash, ...) posts the event, then +0x138 = the channel and flags |= 0x200 (+8, +0x18).
  virtual void Post(uint32_t hash, uint32_t channel) = 0;
};
void HeroChannelEvents(HeroManager& m, const System& s, ChannelEnv& e);

// ---- the melee system's air assist ([cache+0x178]: +0x128 the kind, +0x12c a start delay, +0x140 bit 5 running) ----------------
struct AirAssist {
  int32_t kind = 0;      // 1 AirAssistFireGadget, 2 (and any other) AirAssistDefault, 3 AirAssistJumpOffTarget, 4 AirAssistAirCounterDodge
  float delay = 0;
  uint8_t flags140 = 0;
};
// HeroMeleeConfig's MeleeAirAssistData of a kind (0x28 bytes: +8 Enabled, +0xc HeroTimeScale, +0x10 WorldTimeScale, +0x14 Duration, +0x18 BlendInTime,
// +0x1c BlendOutTime, +0x20 AllowExternalTimeScaleToAffectHero) and its channel (0x13 kAirAssist; kind 4: 0x14 kHeroTimeScale).
size_t AirAssistOffset(int32_t kind, int32_t* channel);
// 0x10b9400(melee, kind, delay): a negative delay starts at once (0x10b95e0: record 4 of the manager from the config's data when it is Enabled);
// `config` is HeroMeleeConfig (0x107ddc0 of [cache+0x80]) or null. What counts a delay of 0 or more down is not read.
void AirAssistStart(AirAssist& a, int32_t kind, float delay, const uint8_t* config, HeroManager& m, const System& s, HeroManagerEnv& e);
// 0x10b6c30: record 4 blends out by its own time, bit 5 off.
void AirAssistEnd(AirAssist& a, HeroManager& m);

// ---- ActorTimeScaleMatchRealTime (0x68 bytes) -----------------------------------------------------------------------------------
//   +0x4c MaxTime left   +0x50 BlendOutTime   +0x54 the blend out's time left   +0x58 blending out   +0x60 the scale in real time   +0x64 not under 1
struct Match {
  alignas(16) uint8_t b[0x68];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t { kMaxTime = 0x4c, kBlendOut = 0x50, kBlendLeft = 0x54, kBlendingOut = 0x58, kScale = 0x60, kAtLeastOne = 0x64 };
};
// vf10 0x33682a0: the actor's scale that makes it run at +0x60 of real time under the global scale (the double 0xc10e6a0).
float MatchScale(const Match& c, double global);
// 0x3367fc0(comp, dt): the scale to give the actor this frame (0x28a6230); *disable when the component removes itself (0x29ba570: back at 1).
float MatchUpdate(Match& c, double global, float dt, bool* disable);
// 0x28a6230(actor, scale): the actor's requested time scale +0x94 takes a value that differs by more than 0.0001; true when it changed (the actor
// is then queued for the engine to apply it: +0x10 bit 14, the list 0xc0bec88).
bool SetActorTimeScale(float* requested, float scale);

}  // namespace msm2::timescale
