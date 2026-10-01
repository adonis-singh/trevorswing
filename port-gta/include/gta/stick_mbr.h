// GTA V Enhanced 1.0.1158.13: the player's stick -> desired move-blend ratio, 0x18c1b90 (docs/re-gta/locomotion.md).
// Only the MBR result is ported; the desired-heading part (0x18c1da7-0x18c2196) is reproduced only where it changes
// the MBR inputs (the pi+0x1060 bit 0 hold and the stick it substitutes).
#pragma once
#include <cstdint>

namespace gta {

// Game functions 0x18c1b90 calls that the port does not reproduce. The port calls each at the same point and under
// the same conditions as the game.
struct StickMbrCalls {
  virtual bool Call1b5f3d0() = 0;          // 0x1b5f3d0(ped, 0, 0, 0, 1, 1)
  virtual bool Calld694a0() = 0;           // 0xd694a0(ped+0x530, byte ped+0x623)
  virtual bool Call1b6bff0() = 0;          // 0x1b6bff0(ped)
  virtual float Calld82b60(int kind) = 0;  // 0xd82b60(playerinfo, kind, 1); kind 3 or 0
  virtual bool Call1b83300() = 0;          // 0x1b83300(ped)
};

struct StickMbrIn {
  float stick_x, stick_y;  // IoValue_GetNorm(deadzone 0.33) of CControl+0xa850 (LR) and +0xa898 (UD)
  bool keyboard;           // CControl+0x285a8 == -4
  bool has_anim_flags;     // [ped+0x50] and [[ped+0x50]+0x48] non-null
  uint32_t anim_flags;     // [[ped+0x50]+0x48]+0x5c
  // ped
  float cur_mbr_x, cur_mbr_y;  // +0x584, +0x588
  float des_mbr_x, des_mbr_y;  // +0x58c, +0x590 before this call
  uint32_t ped_5e0;
  uint8_t ped_622;
  uint32_t ped_1098;
  uint8_t ped_147c, ped_14cb, ped_14d0;
  // task
  uint8_t task_a0;
  float task_b4;  // MBR cap
  // player info [ped+0x10a8]
  uint8_t pi_1054, pi_1057, pi_1060;
  float pi_ec0, pi_ec8, pi_ecc;
  // globals
  bool g_47cf780;          // byte .data 0x47cf780 != 0
  bool g_15f0d0_8eb;       // byte [.data 0x2e97778]+0x8eb != 0 (read only on the 0x1b5f3d0 path)
  bool g_54eae0;           // 0x54eae0: dword .data 0x3dea828 != 0 || byte .data 0x3de4a94 bit 0
  bool g_d878c0;           // 0xd878c0: byte .data 0x29cb211 != 0 && dword .data 0x3dfc2a8 == 1
  float walk, run, sprint;  // .data 0x29387c8, 0x29387cc, 0x29387d0 (1, 2, 3)
  float start_min;          // .data 0x29387d8 (0.35)
};

struct StickMbrOut {
  float mbr;        // passed to SetMoveBlendRatio(ped+0x530, ped+0x58c, mbr, 0) and stored at task+0x98
  uint8_t task_a0;  // task+0xa0 after the call
};

StickMbrOut StickToDesiredMbr(const StickMbrIn& in, StickMbrCalls& calls);

}  // namespace gta
