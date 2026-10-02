// MSM2 HeroTransitionManager free-run mount: TransitionFreeRun 0x1112f90 (HTM slot +0x308) takes the
// HeroFreeRunTargeting result and calls the mount 0x1113130 (slot +0x300), which TransitionLedgeGrab also calls.
// The mount checks the button and the TM bits, reads the target entity's markup component, and requests
// HeroStateSprintMountToVault (ClassInfo 0xb24a4e0) or HeroStateSprintMount (0xb24a1f0). The free-run launch
// 0x1114e70 (slot +0x348) requests HeroStateSprintMount on the first listed target with a point launch clip.
// RE notes: docs/re/abilities/free-run.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// A mount target: HeroFreeRunTargeting's result (+0x5b30) and target lists (+0x5d18 / +0x5eec, 0x50 each), or
// the data TransitionLedgeGrab builds in place.
struct MountTarget {
  uint32_t entity;      // +0x00 entity handle (0x28a8970)
  Vec3 normal;          // +0x04
  Vec3 point;           // +0x10
  uint8_t f1c[0xc];
  float t;              // +0x28 ledge parameter
  uint8_t f2c[0xc];
  uint32_t id;          // +0x38
  uint8_t flag;         // +0x3c ledge side: negates the normal
  uint8_t f3d[7];
  uint8_t ready;        // +0x44 0 needs TM +0x802 bit 6 or the caller's alt
  uint8_t needPress;    // +0x45 needs the grab button (consumed)
  uint8_t pressOrAlt;   // +0x46 the grab button (consumed), else bit 6 or alt
  uint8_t f47;
  uint8_t noVault;      // +0x48
  uint8_t f49, f4a;     // copied to the request +0x87 / +0x88
  uint8_t vaultOk;      // +0x4b
  uint8_t f4c[4];
};
static_assert(sizeof(MountTarget) == 0x50);

// The markup component (ClassInfo 0xb1f0c00) of the target entity.
struct MountMarkup {
  bool facing;          // +0x132: rejected when the normal faces along the hero's approach
  bool shape;           // +0x135 and a ledge shape [[c+0x10]] of kind 4 (+0x5f)
  bool vault;           // +0x136
  uint8_t b138, b139;
  uint32_t e8;          // +0xe8 (0xf0f1c0): 0 approaches along the normal
  uint32_t a108, a10c;  // anims (0xf0f1b0 / 0xf0f1d0)
  uint32_t a110, a114;  // without sprint, when set (0xf0f230 / 0xf0f240)
  bool fixedRate;       // +0x12d (0xf0f040: the launch's scaleRate is +0x12d == 0)
  bool blocks;          // +0x134: the free-run launch fails on this target or ledge without the tracker's markup
  uint32_t entity;      // +0x128: the entity the launch clips are for (0xf0f1f0)
  uint32_t lead, exit, turn;  // +0x11c / +0x120 / +0x124 launch clips
};

// HeroStateSprintMount request (0x131a140: the ScaledAnimToLedge data 0x121c460 grown to 0x8c). dir and offset
// are world space; 0x121d180 / 0x121d260 store them in the target entity's ledge frame (0x121cb40).
struct SprintMountRequest {
  uint32_t entity;      // 0x34d2ae0 handle for +0x23
  float t;              // +0x37
  uint8_t flag;         // +0x3b
  Vec3 dir;             // +0x3c
  Vec3 offset;          // +0x48
  uint32_t anim;        // +0x54
  float cfg28;          // +0x5c free-run config +0x28
  Vec3 next;            // +0x6c the next target's point, or 0
  uint8_t markup;       // +0x84
  uint8_t animSet;      // +0x85
  uint8_t a;            // +0x86 caller argument
  uint8_t f49, f4a;     // +0x87 / +0x88
  uint8_t b;            // +0x89 caller argument
  uint8_t markup139;    // +0x8a
  uint8_t scaleRate;    // +0x64 the free-run launch's
  uint32_t lead, exit, turn;  // +0x78 / +0x7c / +0x80 the free-run launch's markup clips
};

// HeroStateSprintMountToVault request (0x131dbb0, 0xa0): the SprintMount request and these.
struct VaultRequest {
  SprintMountRequest base;
  uint8_t b8b;          // +0x8b markup +0x138
  uint32_t animA, animB;  // +0x8c / +0x90
  int32_t variant;      // +0x94 random variant + 0x22
  float f98;            // +0x98 -1, or 1 with a markup and [cache+0x1c0]
  uint8_t markup;       // +0x9c bit 0
};

struct MountInput {
  Vec3 pos;             // TM +0x710
  Vec3 f700;            // TM +0x700: the free-run launch compares the joints along it
  uint32_t f7c0;        // bit 18 blocks
  uint32_t f7c4;        // bit 4 blocks, bit 8 blocks without a markup
  float f7d4;
  float f7e8;           // with f7ff bit 0, the free-run launch's clip is 0xdb318ed2 when 0 < f7e8
  uint8_t f7ff;
  uint8_t f802;         // bit 6: the alternate entry
  double fa0;           // TM +0xa0
  double now;           // .data 0xc10e6e0
  float g181c;          // .data 0x99c181c (0.04)
  float cfg28;          // free-run config (0x10a06c0) +0x28
  bool hunter;          // [cache+0x240]
  bool f1c0;            // [cache+0x1c0]
};

// TM +0xb14 / +0xb18: vault variant counts, -1 until counted.
struct MountState {
  int32_t sprintVariants = -1, walkVariants = -1;
};

struct MountWorld {
  virtual bool LowMode() = 0;               // [cache+0x78] && 0x1069280 in {0, 1}
  virtual bool Pressed() = 0;               // HeroButtonCache_Pressed 0x1056720(cache, 0xd69724b0, 0.3, 0, 0)
  virtual bool KeepButton() = 0;            // [tm+0x50] +0xe38
  virtual void Consume() = 0;               // HeroButtonCache_Consume 0x1056b90(cache, 0xd69724b0, 0, 0, 0)
  virtual const MountMarkup* Markup(uint32_t entity) = 0;  // 0x28a8970, component 0xb1f0c00
  virtual Vec3 MarkupShape(float t) = 0;    // 0x429df0(shape, &out, t)
  // 0x29e1050 / 0x29decf0 on [[tm+0x48]+0x50] with key 0x83646ce7 and (0, 0.4, 0, 0.2, 0.2).
  virtual bool SprintTag() = 0;
  virtual bool Option59() = 0;              // 0x3603cd0(.data 0xb6c9270, 0x59) == 1
  virtual bool AnimAvailable(uint32_t anim) = 0;  // 0x28cd810([cache+0x50], anim)
  // HeroFreeRunTargeting queries (each first runs the result update 0x109ff00): the result 0x10a0730, the
  // first valid target 0x10a0920(withFlag42, 1), the first next target 0x10a1260(0) and the run launch target
  // 0x10a11c0.
  virtual const MountTarget* HunterResult() = 0;
  virtual const MountTarget* HunterTarget(bool withFlag42) = 0;
  virtual const MountTarget* HunterNext() = 0;
  virtual const MountTarget* HunterLaunch() = 0;
  // The free-run launch's calls.
  virtual const MountMarkup* TrackerMarkup() = 0;  // 0xf2fde0([cache+0x250]): the entity of tracker +0x50
  virtual bool MarkupHas(const MountMarkup& m, uint32_t entity) = 0;        // 0xf0f250
  virtual uint32_t MarkupAnim(const MountMarkup& m, uint32_t entity) = 0;   // 0xf0f0b0
  virtual Mat4 ActorMatrix() = 0;                  // [[tm+0x10]]
  virtual Mat4 JointMatrix(uint32_t hash) = 0;     // Anim_JointMatrix 0x2b15fe0([[tm+0x10]], &m, hash)
  virtual bool DropEdge() = 0;                     // 0xf0c660([tm+0x10], &dist, &h, 1, 0.5): drop_edge
  // 0x32574a0([tm+0x10], hash, out, 0x14): the number of variant bytes written.
  virtual int Variants(uint32_t hash, uint8_t out[0x14]) = 0;
  virtual uint32_t Random() = 0;            // Xorshift128 0x307ec20
  virtual bool RequestVault(const VaultRequest& r) = 0;              // [tm+0x50] vf+0x50(0xb24a4e0, &data)
  virtual bool RequestSprintMount(const SprintMountRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb24a1f0, &data)
};

// 0x1113130(tm, &d, a, b, alt).
bool Mount(const MountTarget& d, bool a, bool b, bool alt, const MountInput& in, MountState& st, MountWorld& w);

// 0x1112f90(tm, a, dir, maxAngle, b, apex): dir may be null.
bool TransitionFreeRun(bool a, const Vec3* dir, float maxAngle, bool b, bool apex, const MountInput& in,
                       MountState& st, MountWorld& w);

// 0x1114e70(tm, forced, trackerForced, needFlagB, timed, ledge, withFlag42): ledgeMarkup is the markup component
// of the caller's ledge entity (null without either). a98: TM +0xa98, raised to 0.1 after a request unless SSM
// +0xe38. Callers: JumpDown (0, 0, 0, b, null, c), SprintMount (0, a, b, 1, ledge, 0), ScaledAnimToLedge
// (1, 0, 0, 0, null, 0).
bool FreeRunLaunch(bool forced, bool trackerForced, bool needFlagB, bool timed, const MountMarkup* ledgeMarkup,
                   bool withFlag42, const MountInput& in, float& a98, MountWorld& w);

}  // namespace msm2::state
