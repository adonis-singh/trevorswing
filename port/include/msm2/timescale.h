// MSM2's time scale system and its ramped request component, from the disassembly (docs/re/finisher-feel.md sections 3 and 7).
// RVAs are image-relative (Spider-Man2.exe 1.131.0.0). The system is the global object at .data 0x9f97420 (TimeScaleSystem, vtable
// 0x82b78b8, 0x988 bytes); the finisher's slow motion is a `TimeScaleRamped` component (ClassInfo 0xc10e840, 0x90 bytes, vtable 0x82b7658)
// that asks the system for a scale on channel 0x15 each frame (dev/finisher-feel-1: every request of the three finishers comes from
// TimeScaleRamped::vf10 0x2dade10 or its removal 0x2dada40). Engine calls these functions make (the owner's events, the component's
// disabling, the actor's anim scale, the audio smoothing) go through the Env structs.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::timescale {

constexpr int kChannels = 0x1c;
constexpr uint32_t kNoRequestBits = 0x7149f2ca;  // 1.0e30 (.rdata 0x52f96c0): a channel's request slot when nobody asked

// Events the resolve posts (hash of the event class name), with the owner's handle as sender; +0x138 of each is the channel's table value.
enum : uint32_t {
  kEventChannelStart = 0x746f85e0,  // a channel left 1.0
  kEventChannelStop = 0xbd895b40,   // a channel is back at 1.0
  kEventSystemStart = 0xcf03229,    // the global scale left 1.0 (with the active channel's name)
  kEventSystemStop = 0x1b1bc0ab,    // the global scale is back at 1.0
  kEventSlowEntered = 0x40daea3,    // some channel with type 1 slows and none with type 3 does
};

// ---- TimeScaleSystem (0x988 bytes) ------------------------------------------------------------------------------------------
//   +0x0c owner handle        +0x10 global scale (float; also .data 0x9f97430, which the camera, the combos and 50 more read)
//   +0x14 smoothed scale      +0x18 + 4 c channel scale     +0x88 + 4 c previous frame's channel scale
//   +0xf8 + 4 c channel rate  +0x168 + 4 c request type    +0x1d8 + 4 c default type    +0x248 + 4 c priority (an int)
//   +0x2b8 active channel     +0x2bc slowed flag           +0x2bd + 0x18 c channel name (24 bytes)
//   +0x560 + 0x24 c request: +0 handle, +4 scale (1e30 = none), +8 type, +0xc name (24 bytes)
//   +0x950 + c enabled        +0x96c bitmask of slowing channels   +0x970 bit 0 smooth   +0x978 / +0x980 function pointers (first slow / last restore)
struct System {
  alignas(16) uint8_t b[0x990];  // the object ends after the pointer at +0x980
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kOwner = 0xc, kGlobal = 0x10, kSmoothed = 0x14, kScale = 0x18, kPrevScale = 0x88, kRate = 0xf8, kType = 0x168, kDefaultType = 0x1d8,
    kPriority = 0x248, kActive = 0x2b8, kSlowed = 0x2bc, kName = 0x2bd, kRequests = 0x560, kEnabled = 0x950, kMask = 0x96c,
    kFlags = 0x970, kFirstSlow = 0x978, kLastRestore = 0x980,
  };
};

struct SystemEnv {
  virtual ~SystemEnv() = default;
  virtual double RealDt() = 0;                                // .data 0xc10e700
  virtual void SetGlobalDouble(double v) = 0;                 // .data 0xc10e6a0
  virtual void CallFirstSlow(System& s) = 0;                  // the pointer at +0x978 (called when it is non-null)
  virtual void CallLastRestore(System& s) = 0;                // the pointer at +0x980
  virtual bool HasOwner() = 0;                                // 0x29bd7b0(sys + 0xc) != 0 (the exe dereferences null when not: events are skipped here)
  virtual float ChannelTable(int channel) = 0;                // [[.data 0x9fc4500] + 0x20] + 4 channel
  virtual void PostEvent(uint32_t hash, int channel) = 0;     // 0x2a3eea0, then +0x138 = ChannelTable(channel), flags |= 0x200 (a start event also copies the name)
  virtual void PostSystemStart(int active) = 0;               // 0xcf03229, then 0x2fb94e0(event, name of `active`)
  virtual void PostSystemStop() = 0;                          // 0x1b1bc0ab
  virtual void PostSlowEntered() = 0;                         // 0x40daea3
  virtual void LogChange(float scale) = 0;                    // 0x2d53120 (the profiler's counter)
  virtual void Smoothed(float v, System& s) = 0;              // 0x2bfb920(.data 0x9f574a8, v, sys)
  virtual void ClearSlowed(System& s) = 0;                    // 0x2daf100(sys)
};

// 0x2db0130: the smallest scale asked for the channel this frame wins; `name` is copied to the request (at most 23 characters).
void Request(System& s, uint32_t channel, float scale, uint32_t handle, const char* name, int32_t type);
// 0x2db0190: a channel takes a scale and a rate (negative: 30 / s), a disabled channel ignores it.
void Set(System& s, uint32_t channel, float scale, float rate, const char* name, int32_t type, SystemEnv& e);
// 0x2dafaf0: the per-frame resolve: requests become channel scales, the strongest channel moves the global scale by MoveTowards.
void Resolve(System& s, SystemEnv& e);

// ---- TimeScaleRamped (0x90 bytes) -------------------------------------------------------------------------------------------
//   +0x1c handle  +0x48 actor handle (units 2)  +0x4c Duration  +0x50 TimeScale  +0x54 channel  +0x58 units (1: real time via the global scale,
//   2: the actor's anim time, else the dt as is)  +0x5c name (24 bytes)  +0x78 BlendInDuration  +0x7c BlendOutDuration  +0x80 / +0x84 exponents
//   +0x88 state (0 blend in, 1 hold, 2 blend out, 3 finished)  +0x8c clock
struct Ramped {
  alignas(16) uint8_t b[0x90];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kHandle = 0x1c, kActor = 0x48, kDuration = 0x4c, kTimeScale = 0x50, kChannel = 0x54, kUnits = 0x58, kName = 0x5c, kBlendIn = 0x78,
    kBlendOut = 0x7c, kExpIn = 0x80, kExpOut = 0x84, kState = 0x88, kClock = 0x8c,
  };
};

struct RampedEnv {
  virtual ~RampedEnv() = default;
  virtual double RealDt() = 0;                                // .data 0xc10e700 (units 1 with a global scale of 0 or less)
  virtual bool ActorScale(uint32_t actorHandle, float* scale) = 0;  // units 2: 0x28a8970 -> the actor's component 0xba9e3a0 -> 0x28cc700(comp, 0); false = none
  virtual float ChannelTable(int channel) = 0;                // [[.data 0x9fc4500] + 0x20] + 4 channel
  virtual void PostBlendOut(float tableValue, float blendOut) = 0;  // TimeScaleChannelBlendOutEvent {+0x80 = table value, +0x7c = BlendOutDuration} to the component's handle
  virtual void Disable() = 0;                                 // 0x29ba570(component, 0): enabled flag (+0x25 bit 0) off and bit 1 on (the take: 0x01 -> 0x02), runs vf3 = RampedRelease, removes the component
};

// 0x2dae6a0: the component's clock step for a frame of `dt` (units 1: the sim dt over the global scale, so real time).
float ClockDelta(const Ramped& c, const System& s, float dt, RampedEnv& e);
// 0x2dade10 (vf10): one frame: advances the state machine and asks the system for the channel's scale (not in state 3 or at the end of the blend out).
void RampedUpdate(Ramped& c, System& s, float dt, RampedEnv& e);
// 0x2dada40 (vf3, TimeScaleBase's, shared): the component's release asks for 1.0 on its channel.
void RampedRelease(const Ramped& c, System& s);

}  // namespace msm2::timescale
