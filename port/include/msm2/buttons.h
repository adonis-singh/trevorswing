// HeroButtonCache: per-action press/hold state built each frame from the input bindings, and the queries the
// hero states make on it (docs/re/abilities/buttons.md).
#pragma once

#include <cstdint>
#include <cstring>
#include <optional>

namespace msm2::input {

// The component's memory from +0x0 to +0x2808. Up to 64 slots of 0x78 bytes at +0x9d8 (count +0x27e8):
//   +0x00 slot index u32, +0x08 three u64 button masks (bit id 0 = MSB of the first word), +0x20 action hash,
//   +0x28 input context, +0x3c the hash the context was bound for, +0x40 f64 suppressed until, +0x48 f64 down
//   time, +0x50 f64 press time (-1 pending, -2 cancelled), +0x58 f64 release time (1e30 while down),
//   +0x60 f32 hold time, +0x64 f32 press delay, +0x68 flags (bit 1 down, bit 2 input held), +0x70 u64 slots
//   with an overlapping (not equal) binding.
// +0x58 u32 entries in the hash -> slot map (+0x48), +0x27dc last pressed slot, +0x27e0 f64 its time,
// +0x27ec u32[4] blocked action hashes (count +0x27fc), +0x2800 updates off, +0x2801 rebind pending.
struct ButtonCache {
  uint8_t b[0x2808];

  template <class T>
  T get(uint32_t o) const {
    T v;
    std::memcpy(&v, b + o, sizeof v);
    return v;
  }
  template <class T>
  void set(uint32_t o, T v) {
    std::memcpy(b + o, &v, sizeof v);
  }
};

class ButtonCacheEnv {
 public:
  virtual ~ButtonCacheEnv() = default;
  // 0x29df650(slot context, &out, binding, 0) for a slot with a context: byte 0 an input of the binding rose
  // above its threshold this frame, byte 1 one is above it. nullopt when the action has no binding
  // (0x29e1050(context, &slot+0x28) null: cached +0x30 when +0x38 matches the context's generation +0x248,
  // else looked up by hash and cached).
  virtual std::optional<uint16_t> State(uint32_t slot) = 0;
  // 0x14777b0(a, b): button ids a and b share a physical input (the player's control bindings).
  virtual bool ShareInput(uint32_t a, uint32_t b) = 0;
};

// 0x10573b0 after the rebind step (the caller handles +0x2801): now = f64 0xc10e6f8, inputDt = f64 0xc10e700.
void ButtonCacheUpdate(ButtonCache& c, double now, double inputDt, ButtonCacheEnv& env);
// HeroButtonCache_Pressed 0x1056720(cache, hash, window, evenConsumed, sinceDown): pressed within the window
// (sinceDown: went down within it) and, unless evenConsumed, not consumed since.
bool ButtonPressed(const ButtonCache& c, uint32_t hash, float window, bool evenConsumed, bool sinceDown,
                   double now);
// 0x1056430(cache, hash, minHold, maxAge, evenConsumed, inputHeld): unless evenConsumed, not consumed since it went
// down; down (or, with inputHeld, its input held), released within maxAge or pressed this instant, and held for at
// least minHold. Without inputHeld a pending or cancelled press is not held.
bool ButtonHeld(const ButtonCache& c, uint32_t hash, float minHold, float maxAge, bool evenConsumed, bool inputHeld,
                double now);
// 0x10569d0(cache, hash, window, maxHold, evenConsumed, anyPress): a tap. Unless evenConsumed, not consumed since it
// went down; unless anyPress, its press not pending or cancelled; up again after a hold of at most maxHold, released
// within the window.
bool ButtonTapped(const ButtonCache& c, uint32_t hash, float window, float maxHold, bool evenConsumed, bool anyPress,
                  double now);
// 0x1056290(cache, hash): now - the slot's +0x40, 0 for an unbound or blocked action.
float ButtonHoldTime(const ButtonCache& c, uint32_t hash, double now);
// 0x10563c0(cache, hash): the slot's down time (+0x48), 0 for an unbound or blocked action.
double ButtonDownTime(const ButtonCache& c, uint32_t hash);
// 0x10560e0(cache, hash, window, anyPress): the slot's hold time (+0x60) while down (flags bit 1) or released within the
// window; unless anyPress, only when not consumed since it went down. 0 otherwise.
float ButtonHoldFor(const ButtonCache& c, uint32_t hash, float window, bool anyPress, double now);
// 0x1056680(cache, hash): a pending press (+0x50 -1, or NaN) with the input held (flags bit 2).
bool ButtonPendingHeld(const ButtonCache& c, uint32_t hash);
// Input_ActionDown 0x1056910(cache, hash, downOnly).
bool ButtonDown(const ButtonCache& c, uint32_t hash, bool downOnly);
// HeroButtonCache_Consume 0x1056b90(cache, hash, window, skipHash, shared): suppresses new presses of the
// action's slot and of the slots with the same binding until now + window; shared (with setting byte
// 0xbb50cf8) also those sharing a physical input. Slots of action skipHash are left alone.
void ButtonConsume(ButtonCache& c, uint32_t hash, float window, uint32_t skipHash, bool shared, bool g50cf8,
                   double now, ButtonCacheEnv& env);
// 0x1057040(cache, hash, on): blocked actions are never pressed or down.
void ButtonBlock(ButtonCache& c, uint32_t hash, bool on);
// 0x1056f40(cache, hash, t): the action counts as pressed and held for t seconds.
void ButtonForce(ButtonCache& c, uint32_t hash, float t, double now);

}  // namespace msm2::input
