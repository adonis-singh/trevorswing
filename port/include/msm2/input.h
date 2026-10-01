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

}  // namespace msm2::input
