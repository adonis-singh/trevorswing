// GTA V Enhanced 1.0.1158.13: the motion task's current move-blend ratio update, 0x19087f0
// (docs/re-gta/locomotion.md). Ported from after the 0x190e310 and 0x190e470 calls through the 0xd692d0 call that
// writes ped+0x584, plus the ped+0x5ac / +0x5e4 / task+0x2c0 stores. The task+0x254 and task+0x258 updates are not
// ported.
#pragma once
#include <cstdint>

namespace gta {

// Game functions 0x19087f0 calls that the port does not reproduce, called at the same point and under the same
// conditions as in the game.
struct CurMbrCalls {
  virtual bool Call1b5f3d0() = 0;  // 0x1b5f3d0(ped, 0, 0, 0, 1, 1)
  virtual void Call190f570(float cur[2], float target[2]) = 0;  // 0x190f570(task, &cur, &target)
  virtual bool Callc6b6f0() = 0;  // 0xc6b6f0([ped+0x108]+0x30)
  // 0x19089ab-0x19089eb: o = 0x18623e0([ped+0x10b8]); flag = o ? [o+0x40] : ([[ped+0x10b8]+0x68] or else +0x70);
  // returns flag && [flag+0x901] bit 3.
  virtual bool Chain10b8() = 0;
};

struct CurMbrIn {
  // ped
  float cur[2];      // +0x584 current MBR {x, y}
  float desired[2];  // +0x58c desired MBR {x, y}
  float limit;       // +0x5a4
  uint32_t ped_5e0;
  uint8_t ped_1090, ped_0c0, ped_18a, ped_1456, ped_1479, ped_14aa;
  int32_t ped_100;
  bool has_108_30;        // [ped+0x108] and [[ped+0x108]+0x30] non-null
  uint32_t ped_230;
  float ped_248;
  bool has_10b8;          // [ped+0x10b8] non-null
  bool keep;              // word [[[ped+0x10a0]+0x380]+0x28]+0x34 == 0x22
  bool has_anim;          // [ped+0x50] non-null
  float anim_60;          // [[ped+0x50]+0x60]
  float ped_5e4, ped_5e8;
  // task
  uint8_t task_36;
  float task_248;
  uint32_t task_2c0;
  // globals
  float dt;             // .data 0x42f3950
  float rates[4];       // .data 0x47d4ba8 {up, down} per second (4, 4), then 0x47d4bb0 (2, 2) used when ped+0x5e0
                        // bit 1 is clear and ped+0x1090 & 3 != 3
  float slow_scale;     // .data 0x47d4bb8 (0.5), when task+0x36 == 8
  bool g_29cb211;
  uint32_t time_ms;     // .data 0x2e97268
};

struct CurMbrOut {
  float forward;  // xmm2 of 0xd692d0(ped+0x530, ped+0x584, forward, 0, keep)
  bool keep;
  float ped_5ac, ped_5e4;
  uint32_t task_2c0;
};

// Returns false when the function returns at entry (ped+0x5e0 bit 6); `out` is then unchanged.
bool UpdateCurrentMbr(const CurMbrIn& in, CurMbrCalls& calls, CurMbrOut& out);

}  // namespace gta
