// Move-network parameters of the on-foot motion task (onfoothuman.mrf; docs/re-gta/locomotion.md, Move network).
#pragma once
#include <cstdint>

namespace gta {

// 0x190afe0 ('moving' state update), the part before its state logic: the floats it sends and the two task timers.
// task = the state after 0x190d840 (which runs first); heading = vf+0x330 (0x18f1720) of the task.
struct MovingParamsIn {
  float heading;
  float dt;       // .data 0x42f3950
  float dt2;      // .data 0x2e97274, replaces dt for task+0x228 when ped+0x1128 bit 6 and |heading| > 0.1
  uint8_t ped_1128;
  float ped_588;  // current MBR (forward)
  float ped_590;  // desired MBR (forward)
  float ped_5a4;  // MBR limit
  float task_220;
  float task_228;
  float task_278;
  uint8_t task_2b2;
};
struct MovingParamsOut {
  float straight;           // id 0x47d4f60 = new task+0x278
  float desired_direction;  // DesiredDirection 0x47d4f04
  float direction;          // Direction 0x47d4f08
  float desired_speed;      // desiredspeed 0x47d4f18
  bool has_speed;           // Speed is sent unless task+0x2b2 bit 1
  float speed;              // Speed 0x47d4f1c
  float task_228;
  bool ped_1143_bit6;       // ped+0x1143 |= 0x40
};
MovingParamsOut MovingParams(const MovingParamsIn& in);

// Clip rate in 0x190ca90 (ids 0x47d4ef0 and 0x47d4ef4 = rate * task+0x250). Inputs are the state after 0x190d0f0.
// The lean factor after it (task+0x240, task+0x2b0) is gated by 0x1bb0, an obfuscated stub that returns 0 in this
// build, so it never applies.
struct ClipRateIn {
  float ped_5e4;
  bool has_10a8;
  float d7de60;  // 0xd7de60(ped+0x10a8) when has_10a8
  float task_24c, task_250, task_254, task_258;
  bool has_298;
  float at_298;  // *(float*)task+0x298
};
struct ClipRateOut {
  float rate;     // 0x47d4ef0
  float rate250;  // 0x47d4ef4
};
ClipRateOut ClipRate(const ClipRateIn& in);

}  // namespace gta
