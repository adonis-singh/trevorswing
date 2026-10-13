// WebBlanket (ClassInfo 0xb87ada0, 0x3108 bytes, vtable 0x54b9920): the component of the web blanket actor
// (`enm_webblanket_attachedtowall_rigged.actor`) that lays the model's 6 x 6 grid of joints over a victim and the collision round him
// (docs/re/melee-weblines.md 10.2). Spawned by 0x16cd110 for a downed bot (0x3ee560), a bot stuck to a wall (BotStateWallStuck 0x897d60) and web
// impacts. Spider-Man2.exe v1.131.0.0. The structs name the component's fields at their offsets; pointers and handles are the caller's.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "msm2/math.h"

namespace msm2::blanket {

constexpr int kGrid = 6, kJoints = kGrid * kGrid, kMaxHints = 16, kMaxStuck = 5;
// Component +0x1a0: what 0x16d1380 is asked to do at the next late update (0x16cd5d0).
constexpr uint32_t kDissolve = 1, kDissolveAndUnstick = 2;

// Component +0x2cc4.
constexpr uint8_t kNeedsSetup = 1, kSetUp = 2, kReissue = 2, kPending = 4, kCollected = 8, kTimed = 0x10, kSettled = 0x20;
// Query +0x54.
constexpr uint8_t kIssued = 1, kAsked = 2, kHit = 4;
// Joint +0x00: unset, results collected, placed.
constexpr uint32_t kCollectedState = 1, kPlaced = 2;
// Joint +0x54: what the joint lies on.
constexpr uint32_t kOnWorld = 0, kOnEntity = 1, kOnJoint = 2;

struct Hint;
struct Query;

#pragma pack(push, 4)
// One joint of the grid, 0xd8 bytes at component +0xe48 + 0xd8 * (row * 6 + column).
struct Joint {
  uint32_t state;       // +0x00
  Vec3 ray;             // +0x04 from the eye through the ideal place
  Vec3 ideal;           // +0x10 world
  Vec3 localIdeal;      // +0x1c in the sheet's frame: (along row 0, 0, along row 2)
  Vec3 local;           // +0x28 the ideal place in the frame (0x16ced50 rewrites it when the ideal place moves)
  uint32_t f34;         // +0x34
  const Hint* hint;     // +0x38 0 at the setup; 0x16cbd70 gives each hint to the joint nearest to it
  uint32_t f40;         // +0x40
  float nudge;          // +0x44 CenterJointNudge at the middle to OuterJointNudge at the rim
  float maxInitial;     // +0x48 MaxDistFromIdealInitial
  float maxStretch;     // +0x4c MaxDistFromIdealStretch
  float rim;            // +0x50 max(|u|, |v|) before the skew
  uint32_t on;          // +0x54 kOnWorld / kOnEntity / kOnJoint
  uint32_t entity;      // +0x58 the entity it lies on
  int32_t entityJoint;  // +0x5c that entity's joint
  Vec3 point;           // +0x60 where: world, in the entity's space, in its joint's space
  Vec3 pointNormal;     // +0x6c the surface's normal in the same space
  Vec3 target;          // +0x78 world, the point less the nudge along the ray
  Vec3 normal;          // +0x84 world
  Mat4 from;            // +0x90 the joint's matrix: the frame at the spawn point at the setup, then moved to the target
  uint8_t byNeighbours; // +0xd0 the normal comes from the neighbours (a joint on the victim's own joint)
  uint8_t arrived;      // +0xd1 within 0.05 of the target
  uint8_t pad_d2[6];
};
static_assert(sizeof(Joint) == 0xd8 && offsetof(Joint, nudge) == 0x44 && offsetof(Joint, on) == 0x54 && offsetof(Joint, target) == 0x78 &&
              offsetof(Joint, from) == 0x90 && offsetof(Joint, byNeighbours) == 0xd0);

// One joint's collision record, 0x58 bytes at component +0x1e8 + 0x58 * (row * 6 + column).
struct Query {
  uint32_t handle;      // +0x00 the issued query (0x2c006d0 / 0x2c00900)
  Vec3 start;           // +0x04
  Vec3 end;             // +0x10
  uint32_t entity;      // +0x1c the hit's entity
  Vec3 point;           // +0x20
  Vec3 local;           // +0x2c the point in the hit joint's space
  Vec3 normal;          // +0x38
  int32_t joint;        // +0x44 the hit entity's joint, negative without one
  float length;         // +0x48 MaxLineCheckLength
  uint8_t tries;        // +0x4c 0 at the setup; 1 and 2 after 0x16ced50's second and third ray
  uint8_t pad_4d[3];
  float timer;          // +0x50 0 at the setup
  uint8_t flags;        // +0x54 the setup clears kIssued and sets kAsked
  uint8_t pad_55[3];
};
static_assert(sizeof(Query) == 0x58 && offsetof(Query, entity) == 0x1c && offsetof(Query, length) == 0x48 && offsetof(Query, flags) == 0x54);

// A joint or locator of the victim the Prius' JointHints name, 0x20 bytes at component +0x2f00 (count +0x3100).
struct Hint {
  uint32_t name;        // +0x00
  uint8_t pad_04[4];
  Joint* at;            // +0x08 the joint that has the hint (0x16cbd70), 0 without one
  Query* query;         // +0x10 that joint's query
  float nudge;          // +0x18 the hint's CollisionNudge
  uint8_t joint;        // +0x1c the victim's model has it as a joint
  uint8_t locator;      // +0x1d as a locator
  uint8_t pad_1e[2];
};
static_assert(sizeof(Hint) == 0x20 && offsetof(Hint, at) == 8 && offsetof(Hint, nudge) == 0x18);
#pragma pack(pop)

// The component's fields the setup and the update read and write.
struct Blanket {
  uint32_t attacker;    // +0x54
  uint32_t victim;      // +0x58
  uint32_t surface;     // +0x5c the surface entity, set once by the spawners: the victim's moving surface (0x35357e0: his MovingSurfaceRider's surface, else the
                        // MovingSurface on him or one of his eight nearest parents), or the entity 0x16cd010 is given (BotStateWallStuck's wall)
  uint32_t centreEntity;  // +0x60 what the centre's sweep met first (0: the world)
  Mat4 surfaceFrame;    // +0x64 the sheet's frame in the surface entity's space (0x16cda80)
  Mat4 frame;           // +0xa4 the sheet's frame at the centre: rows side, direction, across
  Mat4 actor;           // +0xe4 the blanket actor's matrix as 0x16cbd70 last saw it
  Vec3 scale;           // +0x140 the actor's scale
  Vec3 spawn;           // +0x14c
  Vec3 shot;            // +0x158 from the spawn point to the centre
  Vec3 direction;       // +0x164 the blanket's normal, towards the eye
  Vec3 localDirection;  // +0x170 the direction in the frame's space
  Vec3 surfacePoint;    // +0x17c where the centre's sweep met it: in its joint's space, through its object's inverse rotation, or the world's point
                        // (0x16cd7b0 turns +0x60, +0x19c and this into the place of the centre's effect, message 0x6b24f1f6 of 0x16d1380)
  Vec3 centre;          // +0x188 at the setup the victim's centre; then the mean of the placed joints' targets
  uint32_t surfaceName; // +0x198 the surface entity's joint or locator the frame goes with, 0 for its object
  int32_t surfaceJoint; // +0x19c the joint of it the centre's sweep met, negative without one
  uint32_t request;     // +0x1a0 0, kDissolve or kDissolveAndUnstick: set by 0x16cc990, applied by 0x16d1380
  float idealLength;    // +0x1a4 Prius +0xc
  float jointSkew;      // +0x1a8 Prius +0x10
  float centerNudge;    // +0x1ac Prius +0x18 CenterJointNudge
  float outerNudge;     // +0x1b0 Prius +0x14 OuterJointNudge
  float reissue;        // +0x1b4 0.25 at the start (0x16ca2e0): every query is issued again each update while it runs
  float follow;         // +0x1b8 0.25: 0x16cbd70 moves the frame to the victim's centre while it runs
  float retry;          // +0x1bc 0.175: a joint whose ray hit nothing gets its second and third ray once it has run out
  float maxLineCheck;   // +0x1c0 Prius +0x38
  float maxInitial;     // +0x1c4 Prius +0x3c
  float maxStretch;     // +0x1c8 Prius +0x40
  float radius;         // +0x1cc Prius +0x34 CollisionRadius, 0 at least
  float lead;           // +0x1d0 how far before the ideal place a first ray starts: 1 (0 for Coverage 1, 0.15 for 3 and 4; 0x16ca4b0)
  float dissolve;       // +0x1d4 -1; the time left once the blanket dissolves
  float dissolveTime;   // +0x1d8 Prius +0x30
  double time;          // +0x1e0 the clock at the init 0x16ca2e0: the later of two blankets is the newer
  Query queries[kJoints];  // +0x1e8
  Joint joints[kJoints];   // +0xe48
  uint32_t centreQuery; // +0x2ca8 the centre's sweep, from 0.2 over the frame's place along the direction to MaxLineCheckLength under it
  uint32_t stuck[kMaxStuck];  // +0x2cac the bots this blanket holds besides its victim (0x16cb7c0, 0x16cc990); 0x16cd5d0 frees them when asked to unstick
  uint32_t stuckCount;  // +0x2cc0
  uint8_t flags;        // +0x2cc4
  uint8_t flags2;       // +0x2cc5 bit 0: the surface moved this update (0x16cbd70); bit 1: the centre's sweep is answered (0x16ce770)
  uint32_t coverage;    // +0x2cc8 the spawn's Coverage (0x16cd110)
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

// One result of a joint's query, in the order the engine returns them (0x2bf1620 .. 0x2bf1d80).
struct Hit {
  bool valid = true;     // 0x2bf19d0
  Vec3 normal;           // 0x2bf1980
  uint32_t entity = 0;   // 0x2bf1780, 0 for the world
  bool character = false;  // the entity has component 0xad6ec60 or HeroCharacter 0xb1e7120: taken only when it is the victim
  bool excluded = false;   // the entity has component WeaponBase 0xc25c5e0 or BotWeapon 0xae07bf0: never taken
  Vec3 point;            // 0x2bf1a60
  int32_t joint = -1;    // 0x2bf18e0
  Vec3 local;            // 0x2bf1ae0 the point in that joint's space
};

// The world as the component asks it.
struct Env {
  virtual ~Env() = default;
  // 0x28a8970: the entity's object matrix (the identity for an entity without an object); false when the entity is gone.
  virtual bool entity(uint32_t id, Mat4* object) = 0;
  // 0x2afca60 + 0x2b15e60: the matrix of the entity's joint in its model's space; false without the joint.
  virtual bool joint(uint32_t id, int32_t joint, Mat4* model) = 0;
  // 0x2c006d0 (radius 0) / 0x2c00900 with the blanket's filter (0x2bcdee0 13, the attacker left out): the sweep from `from` to `to` for query `index`
  // (kJoints: the centre's); returns the query's handle.
  virtual uint32_t sweep(int index, const Vec3& from, const Vec3& to, float radius) = 0;
  // 0x2beea10: the results of query `index`.
  virtual std::span<const Hit> hits(int index) = 0;
  // 0x2beea10 of the centre's query and its first hit (0x2bf1720, 0x2bf18c0, 0x2bf1a40, 0x2bf1ac0); false without a result.
  virtual bool centre(Hit* /*first*/) { return false; }
  // 0x3093b20 / 0x3093350: an entity the blanket lies on (0x16d1380 listens to it).
  virtual void touched(uint32_t /*id*/) {}
};

// What 0x16cbd70 asks of the scene.
struct FollowIn {
  Mat4 actor;                     // the blanket's own actor's object matrix (the identity without an object): 0x16d1380 sets it to the frame after each update
  const Vec3* victim = nullptr;   // the victim's centre as the setup finds it (the centre joint's or locator's place, else 0x39c130); null without a victim
  const Mat4* surface = nullptr;  // the surface entity's matrix as SetupIn's; null when +0x5c is 0 or names nothing
  // Each hint's place, by its index in Blanket::hints: its locator's (0x2b15fe0; the locator first when the hint has both) or joint's (0x2b15dc0) model
  // matrix times the victim's object matrix, the translation. Read only when the frame went to the victim.
  std::span<const Vec3> hints;
};
// 0x16cbd70: `retry` and `follow` run down. While `follow` runs and the victim is there the frame goes to his centre (the actor's matrix with that
// translation), its place in the surface's space is taken again (0x16cda80), every joint's ray is turned to the new frame and asked again, and each
// hint is given to the joint nearest to it that has none: that joint's ideal place becomes the hint's. With a surface entity the frame is then its
// place in the surface's space through the surface's matrix (flags2 bit 0: the joints still flying go with it in 0x16ced50), and every joint's ideal
// place moves with the frame; its ray and its query stay unless the frame also went to the victim.
void Follow(Blanket& b, float dt, const FollowIn& in);
// 0x16ced50's end (d0fb0..d1312): the model's pose. out[row * 6 + column] is the matrix of the model's joint named by the table 0xb87acf0 at that index
// ("r%d_c%d" of column + 1, row + 1; 0x16ca510): the joint's matrix in the frame's space.
void Pose(const Blanket& b, std::span<Mat4, kJoints> out);
// One blanket of the list 0xb87ad88 (count 0xb87ad90), in the list's order.
struct Lying {
  Blanket* blanket = nullptr;    // null when the list's handle names nothing
  const Mat4* object = nullptr;  // its actor's object matrix, null without an object
  Vec3 bound;                    // that object's bounds' centre in its own space (object +0x40)
};
// 0x16cc990, the blankets' own limit: 0x16ced50 of the blanket that is first in the list runs it once an update. Of the blankets that are whole (not
// dissolving), have no request and are not of Coverage 2, by their bounds' centres:
//  - the first two in the list's order that lie within 0.5 m of each other become one: when the newer one's direction is steep (|y| >= 0.9, a blanket
//    on the ground) it stays and the older goes, else the older stays and the newer goes; the one that stays takes the other's victim into its stuck
//    list and the other is asked to dissolve, or, when that list is full (5), to dissolve and unstick. Nothing else happens that update;
//  - else the first blanket that has two later ones within 1.5 m of it, or four within 2.5 m, is asked to dissolve and unstick.
void Crowd(std::span<const Lying> list);
// 0x16cb860 (WebBlanket::AsyncIssueCollision): `reissue` runs down; every joint's sweep and the centre's while it runs or the setup is new, afterwards
// the joints' asked for. The filter's set-up (the attacker and the victim, 0x2bd6cd0 .. 0x2bd7490) is the Env's.
void IssueCollision(Blanket& b, float dt, Env& env);
// 0x16ce770: each issued query's first hit that counts (the world, the victim, an entity that is no character and no weapon), its normal turned
// against the joint's ray; then the centre's sweep: what it met, that thing's joint and the point in its space.
void CollectResults(Blanket& b, Env& env);
// 0x16ced50 past its calls of 0x16cbd70 and 0x16cb860: hits within MaxDistFromIdealInitial are taken; a joint without one gets a second ray along the
// sheet towards the middle and a third straight to the centre, or lies where a placed neighbour does; targets, MaxDistFromIdealStretch, the centre; the
// joints' matrices moved to their targets. Returns true when the blanket starts to dissolve (no placed joint lies on the victim). The model's pose: Pose.
bool Update(Blanket& b, float dt, Env& env);

}  // namespace msm2::blanket
