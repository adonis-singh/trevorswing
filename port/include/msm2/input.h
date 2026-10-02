// Pad state -> Input_Axis values (docs/re/input.md).
#pragma once

#include <cstdint>

namespace msm2::input {

enum class Stick { Left, Right };

// GamepadXInput 0x3221970 for a thumbstick: raw XInput shorts -> floats in [-1, 1].
// deadzone/rescale = device flags +0xda/+0xde (left) or +0xdb/+0xdf (right); radius = +0xe4 / +0xe8
// (XInput's 7849 / 8689). Returns the device's "moved" result (either |v| > 1e-5).
bool XInputStick(Stick s, int16_t x, int16_t y, bool deadzone, bool rescale, int32_t radius, float* ox,
                 float* oy);

// GamepadXInput 0x3221970 for a trigger (idx 0/1, raw 0..255): deadzone/rescale = flags +0xd8/+0xdc (left)
// or +0xd9/+0xdd (right), threshold = +0xe0 (XInput's 30); value written to +0xb8/+0xbc. Returns
// |v| > 1e-5, which is also what GetButtonState 0x31bebe0 reports as pressed (ids 600/601) with rescale on.
bool XInputTrigger(int16_t raw, bool deadzone, bool rescale, int32_t threshold, float* v);

// 0x2a25780: stick shaper (mode bit 2 of the side's mode word) with the game's constant settings
// (inner 0, outer 1, axial 0): square clamp at 0.99, zero below length 1e-4, length through LinearStep.
void ShapeStick(float* x, float* y);

// Input source history (the source's +8 block) and its ring of earlier frames.
struct Ring {
  int32_t capacity;
  int32_t count;
  int32_t head;
  const float* values;  // capacity entries, stride 2 floats (value, state)
};
struct History {
  float value;      // +8 current value
  float prevValue;  // +0xc, read when there is no ring
  const Ring* ring;  // +0x10, may be null
  uint32_t state = 0;      // +0 the current entry's state word
  uint32_t prevState = 0;  // +4, read when there is no ring
};
// Input context frame-dt ring (+0x2e0 size, +0x2e8 head, +0x2f0 values).
struct DtRing {
  int32_t size;
  int32_t head;
  const float* dts;
};

// One source's value in Input_Axis 0x348aad0: the current value for window < 1e-4, else the walk of
// 0x29dbdf0/0x29e02e0 weighting the current value with frameDt (f64 0x14c10e700) and ring entry i
// with the dt ring entry (head + 2*size - i) % size, until the summed time reaches the window.
float SourceValue(const History& h, const DtRing& dt, float window, double frameDt);
// Input_Axis keeps the value with the largest magnitude over its sources, starting from 0.
float SelectAxis(float acc, float v);
// One source in 0x29decf0(ctx, binding, p), which is true when any bound source passes: with the history cursor
// of 0x29e1c30 / 0x29e02e0 started at time p[2], the value at that point and every older one until the summed
// dt reaches (p[1], 10 when 0) + p[2] (or the ring runs out) exceeds |p[0]| in magnitude. False when the walk
// starts past the end.
bool HeldAbove(const History& h, const DtRing& dt, const float p[3]);
// 0x29deee0 per source (the action is pressed when any bound source is): walking the same window from the newest
// entry back, an entry at or below |p[0]| with state bit 0 clear right after a newer one above it.
bool PressedIn(const History& h, const DtRing& dt, const float p[3]);
// 0x29df0e0 per source: walking the same window, an entry above |p[0]| right before a newer one at or below it whose
// state bit 0 is clear (a release).
bool ReleasedIn(const History& h, const DtRing& dt, const float p[3]);

// The move stick as the game's input table holds it (sides 0 and 2): XInputStick with the device
// settings every recording shows (dead zone and rescale on, radius 7849), x negated, then ShapeStick.
void MoveStick(int16_t lx, int16_t ly, float* x, float* y);

// The camera stick (sides 1 and 3, mode 8): XInputStick with radius 8689, x negated, then the side's
// callback 0x33611c0 = DeadZone 0x348ad30(inner 0.24, outer 0.88, dead zone 0.16) under the radial
// switch 0x14bb50cf9.
void CameraStick(int16_t rx, int16_t ry, bool radial, float* x, float* y);

// A trigger with the recorded settings (dead zone and rescale on, threshold 30): v = min((raw - 30)/97, 1)
// above 30, else 0; returns pressed (raw > 30).
bool Trigger(uint8_t raw, float* v);

// Host-side copy of one input source's history and the input context's frame-dt ring, kept the way the
// game keeps them: each frame the previous value enters the value ring (capacity 60) at head + 1 and the
// frame dt (as float) enters the dt ring (300) at head + 1. Starts empty.
class Track {
 public:
  Track() = default;
  Track(const Track&) = delete;  // ring_ and dt_ point into this object
  Track& operator=(const Track&) = delete;
  void frame(float value, double dt);  // once per frame, before that frame's reads
  float read(float window) const;      // the source's value in Input_Axis
  bool heldAbove(const float p[3]) const;  // the source in 0x29decf0
  bool pressedIn(const float p[3]) const;  // the source in 0x29deee0 (states 0)
  bool releasedIn(const float p[3]) const;  // the source in 0x29df0e0 (states 0)
  int32_t frames() const { return ring_.count; }

 private:
  float values_[2 * 60] = {};
  float dts_[300] = {};
  Ring ring_{60, 0, 59, values_};
  DtRing dt_{300, 299, dts_};
  float value_ = 0.0f, prev_ = 0.0f;
  double frameDt_ = 0.0;
  bool started_ = false;
};

}  // namespace msm2::input
