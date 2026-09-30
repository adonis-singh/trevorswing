// GTA V Enhanced 1.0.1158.13: player input to move-blend ratio (docs/re-gta/locomotion.md).
#pragma once
#include <cstdint>

namespace gta {

// rage::ioValue, the fields GetNorm reads. Layout from 0x6d7ee0; the recorded dump is 0x40 bytes.
struct IoValue {
  float value;          // +0x00
  float scale;          // +0x04
  uint8_t pad08[8];
  uint32_t source;      // +0x10 device/source kind (0..25 bitmask test 0x380007e)
  uint8_t pad14[0x26];
  uint8_t flags3a;      // +0x3a low 2 bits == 1: value enabled
  uint8_t pad3b;
  uint8_t flags3c;      // +0x3c bit 1: value enabled when ReadOptions bit 4 is set
  uint8_t pad3d[3];
};
static_assert(sizeof(IoValue) == 0x40);

// rage::ioValue::ReadOptions.
struct ReadOptions {
  float deadzone;
  uint32_t flags;  // bit 0 no deadzone, bit 1 deadzone for all sources, bit 3 read disabled values, bit 4 see flags3c
};

// 0x6d7ee0 rage::ioValue::GetNorm: value * scale, deadzone rescaled to (0, 1], clamped to [-1, 1].
float IoValue_GetNorm(const IoValue& v, const ReadOptions& o);

// The move-blend-ratio block that 0xd692d0 is called on (desired MBR: this = ped+0x530, out = ped+0x58c;
// current MBR: out = ped+0x584). Only the fields it reads.
struct MbrLimits {
  float max;   // this+0x64 (ped+0x594, 3.0 on foot)
  float min;   // this+0x68 (ped+0x598, -1.0)
  bool vector;  // this+0xb0 bit 6: clamp the {x, y} vector length instead of y alone
};

// 0xd692d0: stores {x, y} into out[0..1] clamped by the limits. With `keep_y` (stack argument 5) and scalar
// mode only out[0] = 0 is written.
void SetMoveBlendRatio(const MbrLimits& lim, float out[2], float y, float x, bool keep_y);

}  // namespace gta
