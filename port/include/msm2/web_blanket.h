// WebBlanket (ClassInfo 0xb87ada0, 0x3108 bytes, vtable 0x54b9920): the component of the web blanket actor
// (`enm_webblanket_attachedtowall_rigged.actor`) that lays the model's 6 x 6 grid of joints over a victim and the collision round him
// (docs/re/melee-weblines.md 10.2). Spawned by 0x16cd110 for a downed bot (0x3ee560), a bot stuck to a wall (BotStateWallStuck 0x897d60) and web
// impacts. Spider-Man2.exe v1.131.0.0. The structs name the component's fields at their offsets; pointers and handles are the caller's.
#pragma once
#include <cstdint>
#include <span>

#include "msm2/math.h"

namespace msm2::blanket {

constexpr int kGrid = 6, kJoints = kGrid * kGrid, kMaxHints = 16;

// Component +0x2cc4.
constexpr uint8_t kNeedsSetup = 1, kSetUp = 2;

#pragma pack(push, 4)
// One joint of the grid, 0xd8 bytes at component +0xe48 + 0xd8 * (row * 6 + column).
struct Joint {
  uint32_t state;       // +0x00
  Vec3 ray;             // +0x04 from the eye through the ideal place
  Vec3 ideal;           // +0x10 world
  Vec3 localIdeal;      // +0x1c in the sheet's frame: (along row 0, 0, along row 2)
  Vec3 local;           // +0x28 the same at the setup
  uint32_t f34;         // +0x34
  uint64_t f38;         // +0x38 0 at the setup
  uint32_t f40;         // +0x40
  float nudge;          // +0x44 CenterJointNudge at the middle to OuterJointNudge at the rim
  float maxInitial;     // +0x48 MaxDistFromIdealInitial
  float maxStretch;     // +0x4c MaxDistFromIdealStretch
  float rim;            // +0x50 max(|u|, |v|) before the skew
  uint8_t pad_54[0x3c];
  Mat4 from;            // +0x90 the frame at the spawn point
  uint8_t fd0, fd1;     // +0xd0, +0xd1 0 at the setup
  uint8_t pad_d2[6];
};
static_assert(sizeof(Joint) == 0xd8 && offsetof(Joint, nudge) == 0x44 && offsetof(Joint, from) == 0x90);

// One joint's collision record, 0x58 bytes at component +0x1e8 + 0x58 * (row * 6 + column).
struct Query {
  uint8_t pad_00[0x1c];
  uint32_t entity;      // +0x1c the hit's entity
  Vec3 point;           // +0x20
  Vec3 f2c;             // +0x2c
  Vec3 normal;          // +0x38
  int32_t joint;        // +0x44
  float length;         // +0x48 MaxLineCheckLength
  uint8_t f4c;          // +0x4c 0 at the setup
  uint8_t pad_4d[3];
  uint32_t f50;         // +0x50 0 at the setup
  uint8_t flags;        // +0x54 the setup clears bit 0 and sets bit 1
  uint8_t pad_55[3];
};
static_assert(sizeof(Query) == 0x58 && offsetof(Query, length) == 0x48 && offsetof(Query, flags) == 0x54);

// A joint or locator of the victim the Prius' JointHints name, 0x20 bytes at component +0x2f00 (count +0x3100).
struct Hint {
  uint32_t name;        // +0x00
  uint8_t pad_04[0x14];
  float nudge;          // +0x18 the hint's CollisionNudge
  uint8_t joint;        // +0x1c the victim's model has it as a joint
  uint8_t locator;      // +0x1d as a locator
  uint8_t pad_1e[2];
};
static_assert(sizeof(Hint) == 0x20);
#pragma pack(pop)

// The component's fields the setup reads and writes.
struct Blanket {
  Mat4 surfaceFrame;    // +0x64 the sheet's frame in the surface entity's space (0x16cda80)
  Mat4 frame;           // +0xa4 the sheet's frame at the centre: rows side, direction, across; +0xe4 holds the same
  Vec3 spawn;           // +0x14c
  Vec3 shot;            // +0x158 from the spawn point to the centre
  Vec3 direction;       // +0x164 the blanket's normal, towards the eye
  Vec3 localDirection;  // +0x170 the direction in the frame's space
  Vec3 centre;          // +0x188
  float idealLength;    // +0x1a4 Prius +0xc
  float jointSkew;      // +0x1a8 Prius +0x10
  float centerNudge;    // +0x1ac Prius +0x18 CenterJointNudge
  float outerNudge;     // +0x1b0 Prius +0x14 OuterJointNudge
  float maxLineCheck;   // +0x1c0 Prius +0x38
  float maxInitial;     // +0x1c4 Prius +0x3c
  float maxStretch;     // +0x1c8 Prius +0x40
  Query queries[kJoints];  // +0x1e8
  Joint joints[kJoints];   // +0xe48
  uint8_t flags;        // +0x2cc4
  Hint hints[kMaxHints];   // +0x2f00
  int32_t hintCount;    // +0x3100
};

// What the setup asks of the victim.
struct PriusHint {
  uint32_t name;   // JointAlign... entry +0x14
  float nudge;     // +0x18
  bool joint, locator;  // the victim's model has the name as a joint (0x2b16f20) / as a locator (0x2b16f60)
};
struct SetupIn {
  Vec3 point;                    // 0x39c130 of the victim (of the blanket's own actor without one)
  bool object = false;           // the victim has a model instance of kind 0: the centre joint and the hints are read
  const Mat4* centre = nullptr;  // the centre joint's (0x2b15dc0) or locator's (0x2b15fe0) model matrix when the model has the name +0x194
  Mat4 objectMatrix;             // the victim's object matrix
  std::span<const PriusHint> hints;
  const Mat4* surface = nullptr; // the surface entity's matrix for 0x16cda80 (its joint's times its object's when it names one); null without an entity
};

// 0x16cda80: frame x inverse(surface), the identity without a surface.
Mat4 SurfaceFrame(const Mat4& frame, const Mat4* surface);
// 0x16cdc90 past its flag test (kNeedsSetup): the centre, the shot, the sheet's frame, every joint's ideal place, ray and limits, the hints. The actor's
// own transform, which the original also sets to the frame (0x2cf66b0), is the caller's.
void Setup(Blanket& b, const SetupIn& in);

}  // namespace msm2::blanket
