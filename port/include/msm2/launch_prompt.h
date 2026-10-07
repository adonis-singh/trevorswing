// The point-launch part of the button prompt manager's update 0x104eaa0 (input object +0xba80; slots of 0x34 bytes
// from +0xba88, staged from +0xc320 every update). It runs after the hero states, before the perch targeting's issue,
// and TM_TransitionPointLaunch reads its slots on the next frame. docs/re/pointlaunch.md section 6c.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_tm.h"
#include "msm2/math.h"

namespace msm2::launch {

struct PromptSlot {  // input +0xba88 + k * 0x34
  uint32_t Id;        // +0x00 entity id (0 for slot 5)
  uint32_t F04;       // +0x04
  Vec3 Pos;           // +0x08 world position; a zero position is never shown
  uint32_t Priority;  // +0x14
  float Score;        // +0x18 0x1049640(Pos) + the request's bias
  uint32_t Code;      // +0x1c button code: 0x1e / 0x25 take TM_TransitionPointLaunch's trigger path
  uint32_t Icon;      // +0x20
  uint32_t F24, F28, F2c;
  uint8_t Flags;      // +0x30 bit 0 requested, 1 shown, 2 suppressed, 3 from 0x1049e50, 4 / 5 request bytes
  uint8_t pad31[3];
};
static_assert(sizeof(PromptSlot) == 0x34 && offsetof(PromptSlot, Code) == 0x1c && offsetof(PromptSlot, Flags) == 0x30);

// Input object +0xba80 .. +0xbda0 (what tm_pointlaunch records): +0xba86 and slots 0 .. 14.
struct PromptInput {
  uint8_t pad80[6];
  uint8_t TopCrest;  // +0xba86 set with the wall run's top crest prompt; opens TM_TransitionPointLaunch's input test
  uint8_t pad87;
  PromptSlot Slots[15];
  uint8_t pad394[0xc];
};
static_assert(sizeof(PromptInput) == 0x320 && offsetof(PromptInput, Slots) == 8);

struct PromptFrame {
  uint32_t Frame;  // 0xc10e708
  uint32_t TmA28;  // TM +0xa28: TM_TransitionPointLaunch's frame (and 0x1139bb0's stamp)
  uint32_t TmA44;  // TM +0xa44: TransitionWallRunJump's top crest frame
  uint32_t Tm7c4;  // TM +0x7c4
  Mat4 Camera;     // HeroCameraManager ([cache+0x108]) vf+0x80: rows 2 (forward) and 3 (position) score a slot
};

struct PromptQueries {
  // 0x11490c0: the perch targeting's ResolvedTarget 0x10c0f10 (null unless Selected).
  virtual const PerchRecord* PerchTarget() = 0;
  // 0x28a8970(record +0x9c) and its LedgePath component (ClassInfo 0xb1f8b70): null when the id resolves to no
  // entity.
  virtual const LedgePathComponent* Component(uint32_t id) = 0;
  // 0xf508b0([cache+0x290]): the wall probe's contour 1 result; true with its +0x30, *pos = its +0x0c.
  virtual bool TopCrest(Vec3* pos) = 0;
};

// 0x1049640: (1 - Sat(Acos(dir . camera forward) * 1.3021768 - 0.022727273)) * 0.8 + (1 - Sat(dist * 0.01)) * 0.2
// for the camera position to p.
float PromptScore(const Mat4& camera, const Vec3& p);

// 0x104eaa0 for the prompts the point launch reads, from the staged slots (empty here):
// 1. Top crest: frame == TM +0xa44 and 0xf508b0's +0x30: slot 5 through 0x1049fb0 (priority 6, +0x2c 5).
// 2. on = frame == TM +0xa28 and [cache+0xa0] +0x134 (1 on every recorded frame); +0xba86 = on and top crest; the
//    perch prompt is allowed when on and not top crest.
// 3. Perch prompt (0x1050bcc) for 0x11490c0's record when allowed and (TM +0x7c4 bit 0 clear, or kind 2 and bit 1
//    clear): slot 0xe, code 6 / 0x25 (path flag 30) / 0x6d (flag 31), priority 6 / 4 (flag 30), icon 0x24 / 0x20
//    (component flag 16) / 0x41 (flag 30), position = record +0xd0, bias -0.1, flag bit 5 = component flag 0x20,
//    through 0x1049e50. Not ported: an entity with a CustomPointLaunch component (0xb1f88f0; none in Los Santos)
//    takes slot 4, icon 0x2d and 0xf98430's position.
// 4. Shown: every requested slot that is not suppressed and has a non-zero position gets bit 1.
// The prompts that compete with these come from systems Los Santos does not have: the tunnel target 0x1148a40,
// VentOffer 0x1149120, the ZipToWallMarkup target 0x11490d0, the drag target 0x1148790, the ZipToGround target
// 0x1149040, [cache+0x138]'s type 9 target, the interaction focus and the UI-hidden bits.
void PromptUpdate(PromptInput& in, const PromptFrame& f, PromptQueries& q);

}  // namespace msm2::launch
