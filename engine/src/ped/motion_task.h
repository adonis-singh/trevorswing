// GTA's player motion tasks, on GTA-layout task and ped images: lift.py translations of the methods the player's
// CTaskHumanLocomotion (vtable .rdata 0x26da400, MoVE helper task+0x130, onfoothuman.mrf) and CTaskMotionPed
// (vtable .rdata 0x26da780, helper task+0x160, pedmotion.mrf) run every frame (gta-re/hook/specs/pedtask.spec,
// ped = task+0x10). Their MoVE helper calls are host calls, defined by the translation's host (the helper's network
// in the game, the exe's own functions or the recorded calls in a replay test).
#pragma once

#include <cstdint>

namespace tse::pedtask {

// Each translation runs at entry rsp `rsp` on a stack the caller owns, as tse::pedphys's.
uint32_t locoPost(uint64_t rsp, uint64_t task);       // vf +0xb0 0x190ca90: ten flags and the clip rate
uint8_t locoSignals(uint64_t rsp, uint64_t task);     // vf +0x118 0x19063f0: reads the network's output flags
uint32_t motionPre(uint64_t rsp, uint64_t task);      // vf +0xa8 0x1911620
uint32_t motionPost(uint64_t rsp, uint64_t task);     // vf +0xb0 0x1911da0: moving flag (ped +0x58c), sprint input
void motionF0(uint64_t rsp, uint64_t task);           // vf +0xf0 0x1910a20
uint8_t motionSignals(uint64_t rsp, uint64_t task);   // vf +0x118 0x19112a0

// MoVE helper calls (helper = the task's helper, id = the parameter's joaat hash; gta-re/hook/specs/mvparams.spec)
void mvSetFloat(uint64_t helper, uint32_t id, float v);         // 0x162d380
void mvSetFlag(uint64_t helper, uint32_t id, bool v);           // 0x162d430
void mvSetBool(uint64_t helper, uint32_t id, bool v);           // 0x1630be0
void mvTrigger(uint64_t helper, uint32_t id);                   // 0x1615400 SendTrigger
bool mvGetFlag(uint64_t helper, uint32_t id);                   // 0x16156b0: the last update's bool output
float mvGetFloat(uint64_t helper, uint32_t id);                 // 0x16157e0: float output, -1 when absent
void mvSetClip(uint64_t helper, uint32_t id, uint64_t clip);    // 0x162d2c0
void mvSetClipSet(uint64_t helper, uint32_t var, uint32_t set); // 0x1630a50: binds clip set `set` to variable `var`

}  // namespace tse::pedtask
