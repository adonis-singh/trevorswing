// SwingProc_InitAnim 0x132b040: the HeroStateSwing processor's animset choice at swing entry (start, rise,
// swing, release, loop classes, hand side, release timings) from HeroSwingAnimConfig's SwingAnimList.
#pragma once
#include <cstring>
#include <vector>

#include "msm2/anim.h"

namespace msm2::anim {

struct SwingAnimName {  // reflected string, 0x10
  uint8_t pad0[0xc];
  uint32_t hash;  // +0xc class hash, 0 for ""
};

struct SwingAnimHand {  // HeroSwingAnimHandData, 0x50
  uint8_t pad0[8];
  SwingAnimName main;   // +0x08 MainAnim
  SwingAnimName intro;  // +0x18 IntroAnim
  SwingAnimName kick;   // +0x28 KickAnim
  SwingAnimName flop;   // +0x38 FlopAnim
  uint8_t pad48[8];
};

struct SwingAnimItem {  // HeroSwingAnimItem, 0xf8
  uint8_t pad0[0x18];
  SwingAnimHand right;  // +0x18 RightHandData
  SwingAnimHand left;   // +0x68 LeftHandData
  uint8_t twoHanded;           // +0xb8 AnimIsTwoHanded
  uint8_t reverseHandedness;   // +0xb9
  uint8_t bypassJerkFall;      // +0xba
  uint8_t forceKickFromIntro;  // +0xbb
  uint8_t forceKickAtFlopTime; // +0xbc
  uint8_t lockRopeHand;        // +0xbd
  uint8_t allowInChase;        // +0xbe
  uint8_t allowIndoors;        // +0xbf
  uint8_t allowReverseFall;    // +0xc0
  uint8_t padc1[7];
  int64_t conditions;      // +0xc8 array reference (0x3098730), 0x20 per entry, object pointer at +8
  uint32_t conditionCount; // +0xd0
  uint8_t padd4[4];
  uint32_t lockCount;      // +0xd8 SelectionLockCount
  float weightBase;        // +0xdc SelectionWeightBase
  int64_t modifiers;       // +0xe0 WeightModifiers
  uint32_t modifierCount;  // +0xe8
  uint8_t padec[0xc];
};
static_assert(sizeof(SwingAnimItem) == 0xf8 && offsetof(SwingAnimItem, left) == 0x68 &&
              offsetof(SwingAnimItem, twoHanded) == 0xb8 && offsetof(SwingAnimItem, conditionCount) == 0xd0 &&
              offsetof(SwingAnimItem, weightBase) == 0xdc && offsetof(SwingAnimItem, modifierCount) == 0xe8);

// Condition or weight modifier object: type = vf+8 (class hash), obj = the object's first `size` bytes.
struct SwingAnimRule {
  uint32_t type;
  uint32_t size;
  uint8_t obj[0x28];
  float f(size_t off) const { float v; std::memcpy(&v, obj + off, 4); return v; }
  uint32_t u(size_t off) const { uint32_t v; std::memcpy(&v, obj + off, 4); return v; }
};

struct SwingAnimEntry {
  SwingAnimItem item;
  std::vector<SwingAnimRule> conditions;  // item.conditionCount entries
  std::vector<SwingAnimRule> modifiers;   // item.modifierCount entries
};

// Globals the selection reads and writes.
struct SwingAnimSelectState {
  uint32_t frame;         // 0xb24b668: InitAnim call counter
  uint32_t lastPick[32];  // 0xb24b670: frame of each item's last selection
  uint32_t rng[4];        // 0xc149df8: Xorshift128 0x307ec20 state
};

struct SwingInitAnimIn {
  const SwingAnimIn* anim;   // actor matrix and clocks (SwingSpeedRatio 0x1329fe0, SetPhase 0x3676910)
  uint32_t trackerState;     // [cache+0x250] +0x130 (Tracker_JumpState 0xf2fcd0)
  uint8_t tracker700;        // [cache+0x250] +0x700
  bool component;            // [cache+0xb8] is set
  bool input;                // [cache+0xa0] is set
  bool character;            // [cache+0x78] is set
  uint8_t g631;              // 0xb24b631
  const std::vector<SwingAnimEntry>* list;  // GetHeroSwingAnimConfig 0x107dca0([cache+0x80]) +0x30
};

struct SwingInitAnimEnv {
  virtual bool Chase() = 0;                // 0x1138450([cache+0xb8])
  virtual bool Indoors() = 0;              // 0x11389b0([cache+0xb8])
  virtual float InputAxis() = 0;           // Input_Axis 0x348aad0([[cache+0xa0]+0x50], 0x4453c00, 0.01)
  virtual uint32_t Character() = 0;        // 0x1069260([cache+0x78])
  // 0x28ce180([cache+0x50], &h, cls, 0) + EntityRegistry_Lookup 0x28b6720: a fresh instance of the class.
  // False when the graph makes none; else its duration (+0x400).
  virtual bool Instance(uint32_t cls, float* duration) = 0;
  // EntityConfig_Range 0x3257000(actor, instance, hash): the instance's first event time, -1 without one.
  virtual float EventTime(uint32_t cls, uint32_t hash) = 0;
  // EntityConfig_FindWingsuit 0x3256dd0(actor, instance, 0x875e46a8): event time and the payload's
  // +0x138 / +0x13c floats (object 0x23cd870, defaults when the event has no payload).
  virtual bool KickEvent(uint32_t cls, float* time, float* f138, float* f13c) = 0;
  // FindWingsuit(0xa5e6644e): event time and the payload's +0x144 class hash (object 0x23cd820).
  virtual bool LoopEvent(uint32_t cls, float* time, uint32_t* loopClass) = 0;
  virtual bool HasClass(uint32_t cls) = 0;  // 0x28cd810([cache+0x50], cls)
};

// 0x132b040(proc).
void SwingInitAnim(SwingAnimProc& p, const SwingInitAnimIn& in, SwingAnimSelectState& g, SwingInitAnimEnv& env);
// 0x1329a90(proc, cls): release clip info (+0x230..+0x240, +0x119, loop class +0x20c). False without an instance.
bool SwingKickInfo(SwingAnimProc& p, uint32_t cls, SwingInitAnimEnv& env);
// 0x307ec20.
uint32_t Xorshift128(uint32_t s[4]);
// 0x307eba0: initializes all four private state words, including unaligned storage.
void ResetXorshift128(void* state);

// anim/swing_anim_list.py output: "TSAL", u32 count, per item the 0xf8-byte image (array references 0), u32
// condition count, u32 modifier count, then per rule u32 type, u32 size, 0x28 object bytes.
std::vector<SwingAnimEntry> LoadSwingAnimList(const char* path);

}  // namespace msm2::anim
