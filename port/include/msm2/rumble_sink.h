// MSM2's controller rumble output stage (MSM2 v1.131.0.0, docs/re/rumble.md): the Wwise Motion device's sink
// NxInputRumbleSink (vtable 0x812be78; base class methods at 0x4cf47b0 / 0x4cf4990) keeps each motion channel's peak
// per audio frame (512 samples at 48 kHz) and publishes it to the input system (0x2d2b370 -> .data 0x9f6ac18); the
// sound update hands the published peaks to the pad (NxInputImpl vf72 0x31c12f0) and the XInput gamepad sends them
// (GamepadXInput vf3 0x3222230).
#pragma once
#include <cstdint>

namespace msm2::rumble {

// The sink's state after its vtable: +0x08 audio frames since the last Consume, +0x0c motion channels (2: left and
// right motor), +0x10 the peaks.
struct Sink {
  uint32_t idle = 0;
  uint32_t channels = 2;
  float peak[4] = {};
};

// AkAudioBuffer as the sink reads it: channel-major samples, maxFrames per channel, the channel count.
struct Buffer {
  const float* samples;
  uint32_t channels;
  uint16_t maxFrames;
};

// 0x4cf47b0 Consume: idle = 0; per channel up to min(sink, buffer) channels, peak = max(|sample| * gain, peak) over
// the buffer's maxFrames samples, gain going from volPrev by (volNext - volPrev) / maxFrames per sample.
void Consume(Sink& s, const Buffer& b, float volPrev, float volNext);

// 0x4cf4990 OnFrameEnd: ++idle; on the first two frames after a Consume, publish (0x2d2b370: max(channels, 2) peaks
// to `published`) and zero the peaks. Returns whether it published.
bool FrameEnd(Sink& s, float published[4]);

// 0x31c12f0: a motor value as the pad keeps it, clamped to [0, 1] (vmaxss with 0 first: NaN gives 0).
float PadMotor(float v);

// 0x3222230: the XInput motor speed, trunc(v * 65535) as a 16-bit word (no clamp: the pad clamped).
uint16_t XInputSpeed(float v);

}  // namespace msm2::rumble
