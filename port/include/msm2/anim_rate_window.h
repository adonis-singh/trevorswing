// AnimRateWindowController (ClassInfo 0xad68900, the actor component the WAM's move request 0xfc5a00 fills through
// 0x3b5da0): up to eight sections of one anim class, each a clip range [from, to) to be played in `duration` seconds.
// Its update 0x3b6e00 (system 0x3b6d10, every frame before the graph advances; dt = 0x28a5370 of the owner: the sim
// step times the actor's time scale) sets the clip's rate so the section's rest takes the section's remaining time;
// the system's second pass 0x3b6bd0 sets the stored rate again (after the synced manager's update put 1.0 back).
// Read from the disassembly of 0x3b6e00, 0x3b6bd0, 0x3b6d10, 0x3b5da0.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::anim {

struct RateWindow {
  uint32_t tag;      // +0x00 the section's name (0x26270aa anticipation, 0x79b4c2f5 action, 0x486a219a, 0x9422eb9)
  uint8_t active;    // +0x04 the clip was inside the section at the last update
  uint8_t pad[3];
  float from;        // +0x08 clip time, -1e30 unset
  float to;          // +0x0c clip time, 1e30 unset
  float duration;    // +0x10 seconds the section should take
  float rate;        // +0x14 the rate the last update gave it
  float remaining;   // +0x18 seconds left of the duration
  float lastTime;    // +0x1c the clip time at the last update inside the section
};
static_assert(sizeof(RateWindow) == 0x20);

// The component's +0x4c .. +0x15c (the request 0x3b5da0 copies is its first 0x108 bytes).
struct RateWindows {
  uint32_t anim;         // +0x4c the anim class the sections belong to
  int32_t count;         // +0x50
  RateWindow window[8];  // +0x54
  float rate;            // +0x154 the last update's rate
  uint8_t hold;          // +0x158 nonzero: the update and the second pass set the rate on the graph
  uint8_t pad[3];
};
static_assert(sizeof(RateWindows) == 0x110 && offsetof(RateWindows, rate) == 0x108 && offsetof(RateWindows, hold) == 0x10c);

struct RateWindowEnv {
  // The owner's anim component's playing instance (the handle at its +0x70): false without; *anim its class (its
  // first word).
  virtual bool Instance(uint32_t* anim) = 0;
  virtual bool Frozen() = 0;        // the anim component's +0x48 bit 12: the update's dt counts as 0
  virtual float AnimTime() = 0;     // 0x28cc750(component, 0)
  virtual float AnimRate() = 0;     // 0x28cc700(component, 0): the instance's +0x404, 1 without
  virtual float ActorDt() = 0;      // 0x28a5370(owner)
  virtual void SetRate(float rate) = 0;  // 0x28ce590(component, rate, 0)
  virtual void Remove() = 0;        // 0x29ba570(controller, 0)
};

// 0x3b6e00(controller, dt).
void RateWindowUpdate(RateWindows& c, float dt, RateWindowEnv& e);
// 0x3b6bd0's body for one controller.
void RateWindowApply(const RateWindows& c, RateWindowEnv& e);
// 0x3b5da0's writes on the found or made controller: the request's 0x108 bytes, hold, and the update with dt 0.
void RateWindowSet(RateWindows& c, const uint8_t* request, RateWindowEnv& e);

}  // namespace msm2::anim
