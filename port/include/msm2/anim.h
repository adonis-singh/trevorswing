// Animation graph drivers: the MSM2 code that turns traversal state into graph variables, animset requests and
// clip rates. The graph itself (blend tree evaluation) is engine code; the drivers talk to it through
// AnimGraph. RVAs and derivations: docs/re/anim.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"

namespace msm2::anim {

// ---- graph variables ------------------------------------------------------------------------------------

// Graph variable hashes (Initial_Phase_Value etc. in data/re/hashnames.tsv).
enum : uint32_t {
  kVarSwingAngle = 0x14049a0b,
  kVarSwingAngle2 = 0x5f118c92,
  kVarSwingTime = 0xe47da57f,
  kVarTurnAngle = 0xb26c1350,
  kVarPitchOffset = 0x14330330,
  kVarDirectionPitch = 0x9d1aea3d,
  kVarDirectionYaw = 0x14c28d6c,
  kVarLean = 0xf8d44865,
  kVarLeanInverted = 0x46434591,
  kVarTwist = 0x31b78a49,
  kVarBend = 0x7f46ca87,
  kVarFlop = 0xfc348363,
  kVarSwingRate = 0x2ae17432,
};

// Graph variable table entry (16 bytes, table sorted by hash).
struct VarEntry {
  uint32_t hash;
  uint8_t type;   // 0 int, 1 float, 2 two words
  uint8_t flags;  // bit 0 changed, bit 1 written
  uint8_t b6, b7;
  uint32_t v[2];
};
static_assert(sizeof(VarEntry) == 16);

// Graph variable table (graph+0x70). The port keeps the entries in its own buffer.
struct VarTable {
  uint32_t flags;  // +0x04 bit 2: a value changed
  VarEntry* entries;  // +0x20
  uint16_t count;     // +0x28
  uint16_t cap;       // +0x2a
};

// 0x28d4340 VarWrite(table, &value, hash, type): update the entry (type must match) or insert it and re-sort.
// Returns true when the stored words changed (or on insert).
bool VarWrite(VarTable& t, const uint32_t* value, uint32_t hash, uint8_t type);

// Graph state read or written by SetVar.
struct GraphVars {
  uint32_t ctrlFlags;  // [[graph+0x10]+0x10]; bit 10 disables variable writes
  VarTable table;      // graph+0x70
  int32_t dirty;       // graph+0x6a0; set to -1 when a value changed
  uint32_t subMask;    // graph+0xcd0; sub-graphs that receive the same write (vf 0x70)
};

// Sub-graph fan-out of SetVar, called for each bit of subMask, lowest first. The original resolves the handle at
// graph+0xcd4+4*slot (0x29bd7b0) and calls the sub-graph's vf 0x70 only when it resolves.
struct SubGraphs {
  virtual void SetVar(int slot, uint32_t hash, float v) = 0;
};

// 0x28cebc0 SetVar(graph, hash, value). Returns VarWrite's result (false when writes are disabled).
bool SetVar(GraphVars& g, SubGraphs& sub, uint32_t hash, float v);

// ---- graph and engine queries used by the drivers ---------------------------------------------------------

// Calls a driver makes on the hero graph (graph = [cache+0x50]) and the engine. Layer 0 is the base layer.
struct AnimGraph {
  virtual void SetVar(uint32_t hash, float v) = 0;        // 0x28cebc0
  virtual float LayerTime(int layer) = 0;                 // 0x28cc750 phase*duration
  virtual float LayerDuration(int layer) = 0;             // 0x28cc330
  virtual float LayerPhase(int layer) = 0;                // 0x28cc7a0
  virtual bool NearEnd(float thr, int layer) = 0;         // 0x28cb900
  virtual void Restart(int layer) = 0;                    // 0x28cb150
  virtual void SetRate(float rate, int layer) = 0;        // 0x28ce590
  virtual uint32_t Request(uint32_t anim, float blend) = 0;  // 0x28c7080(graph, &h, anim, 0, blend, 0) -> h
  // 0x28b6720(registry, handle) != 0 for Handle_Get(graph+0x70, layer) (LayerInstance) or a request handle.
  virtual bool LayerInstance(int layer) = 0;
  virtual bool HandleInstance(uint32_t handle) = 0;
  virtual void SetInstanceFlag(uint32_t hash) = 0;  // 0x28db0d0(last instance found, hash, 1)
  virtual void TrackerReset() = 0;                  // 0xf32640([cache+0x250], 1)
};

// ---- HeroStateSwing processor animation update (0x132daf0) ----------------------------------------------

// State object at processor+0x100 (0x3676910 SetState).
struct PhaseState {
  int8_t cur;     // swing phase 1..8
  uint8_t prev;
  uint8_t flags;  // bit 0 entered; bits 1..3 time source
  uint8_t pad;
  float time;     // clock at the last change
};

// HeroStateSwing animation processor (0x2f0 bytes, ClassInfo 0xb24b740). Only fields the drivers use are named.
struct SwingAnimProc {
  uint8_t pad0[0x10];
  uint64_t actor;  // +0x10
  uint8_t pad18[0xe0 - 0x18];
  double enterTime;  // +0xe0 actor time at state entry
  uint8_t pade8[0xf0 - 0xe8];
  uint64_t cache;  // +0xf0
  uint8_t padf8[0x100 - 0xf8];
  PhaseState phase;  // +0x100
  uint32_t phaseActorHandle;  // +0x108 entity handle (gen << 20 | slot) of the phase time source, flag 8
  uint32_t webLine;   // +0x10c web line handle
  float webTimer;     // +0x110 countdown to the web-line attach, < 0 idle
  uint32_t hand;      // +0x114 1 selects the right-hand grip overlay
  uint8_t twoHand;    // +0x118
  uint8_t handSwap;   // +0x119
  uint8_t pad11a[2];
  Mat4 xf;            // +0x11c actor world matrix copy (hero position at +0x14c)
  uint32_t attach;    // +0x15c attach entity handle
  Mat4 attachXf;      // +0x160 attach object normalised matrix
  uint8_t pad1a0[4];
  float attachVelY;   // +0x1a4
  uint8_t pad1a8[4];
  Vec3 handLocal;     // +0x1ac web point in attach space
  Vec3 pointA;        // +0x1b8 attach-space web point candidates
  Vec3 pointB;        // +0x1c4
  float handBlend;    // +0x1d0 blend A -> B, never decreases
  // +0x1d4 entry overrides read by InitAnim 0x132b040: start classes [1H, 2H] for handReset set, then clear
  uint32_t entryStart[4];
  uint32_t entrySwing, entrySwingSide;      // +0x1e4, +0x1e8 (side: handReset set)
  uint32_t entryRelease, entryReleaseSide;  // +0x1ec, +0x1f0
  uint8_t entryNoRise;    // +0x1f4
  uint8_t entryLockHand;  // +0x1f5
  uint8_t pad1f6[2];
  uint32_t anim;         // +0x1f8 animset currently requested
  uint32_t animStart;    // +0x1fc phase 1
  uint32_t animRise;     // +0x200 phase 2
  uint32_t animSwing;    // +0x204 phases 3, 5, 7
  uint32_t animRelease;  // +0x208 phase 4
  uint32_t animLoop;     // +0x20c phase 6
  float arc;             // +0x210 degrees on the swing arc (1e30 before the first update)
  float tilt;            // +0x214 degrees
  uint8_t pad218[4];
  float riseTime;        // +0x21c
  float riseEnd;         // +0x220
  float riseBlend;       // +0x224
  float swingStart;      // +0x228
  float releaseStart;    // +0x22c
  float kickDur;         // +0x230 release class duration
  float releaseDist;     // +0x234
  float rateArc;         // +0x238 rate ramp end arc
  float rateTime;        // +0x23c release clip time target
  float loopTime;        // +0x240
  uint8_t released;      // +0x244
  uint8_t rising;        // +0x245
  uint8_t pad246[2];
  float flop;            // +0x248
  float flopTarget;      // +0x24c
  uint32_t flop250;      // +0x250
  uint8_t flopSign;      // +0x254
  uint8_t needFlop;      // +0x255 InitAnim: only items with a flop class
  uint8_t pad256[2];
  uint32_t animLand;     // +0x258 phase 8
  float rate;            // +0x25c
  float rateBase;        // +0x260
  float rateBaseArc;     // +0x264
  uint8_t rateOn;        // +0x268
  uint8_t noRise;        // +0x269
  uint8_t earlyRelease;  // +0x26a
  uint8_t pad26b;
  Vec3 vel;              // +0x26c hero velocity
  Vec3 arcVel;           // +0x278 velocity used for the arc angles
  float speedRef;        // +0x284
  float yaw;             // +0x288 turn rate, degrees
  float yawPrev;         // +0x28c
  float lean;            // +0x290
  float leanBase;        // +0x294
  float leanVel;         // +0x298
  float leanWeight;      // +0x29c
  float slerpT;          // +0x2a0
  float twist;           // +0x2a4
  float twistVel;        // +0x2a8
  float pitch;           // +0x2ac
  uint8_t pad2b0[0x2c4 - 0x2b0];
  float bend;            // +0x2c4
  float bendVel;         // +0x2c8
  uint32_t grip;         // +0x2cc grip overlay animset
  uint8_t gripForce;     // +0x2d0
  uint8_t pad2d1[7];
  float swingAngle;      // +0x2d8 (1e30 before the first update)
  float swingTime;       // +0x2dc
  uint8_t active;        // +0x2e0
  uint8_t handReset;     // +0x2e1
  uint8_t gripSwap;      // +0x2e2
  uint8_t noHandSwap;    // +0x2e3
  uint8_t phaseMode3;    // +0x2e4 InitAnim enters phase 3 instead of 1
  uint8_t restartBase;   // +0x2e5
  uint8_t flag2e6;       // +0x2e6
  uint8_t leanInstance;  // +0x2e7
  uint8_t pad2e8;
  uint8_t riseInstance;  // +0x2e9
  uint8_t jerkFall;      // +0x2ea InitAnim: jerk-fall set even when the item bypasses it
  uint8_t stats;         // +0x2eb
  uint8_t special;       // +0x2ec InitAnim: fixed classes 0x90335b1f / 0xed96f926 / 0x82413d57
  uint8_t loop;          // +0x2ed
  uint8_t loopEnd;       // +0x2ee
  uint8_t loopHand;      // +0x2ef
};
static_assert(offsetof(SwingAnimProc, phase) == 0x100 && offsetof(SwingAnimProc, xf) == 0x11c &&
              offsetof(SwingAnimProc, attachXf) == 0x160 && offsetof(SwingAnimProc, handLocal) == 0x1ac &&
              offsetof(SwingAnimProc, anim) == 0x1f8 && offsetof(SwingAnimProc, riseTime) == 0x21c &&
              offsetof(SwingAnimProc, flop) == 0x248 && offsetof(SwingAnimProc, vel) == 0x26c &&
              offsetof(SwingAnimProc, twist) == 0x2a4 && offsetof(SwingAnimProc, bend) == 0x2c4 &&
              offsetof(SwingAnimProc, swingAngle) == 0x2d8 && offsetof(SwingAnimProc, loopHand) == 0x2ef &&
              sizeof(SwingAnimProc) == 0x2f0);

// Engine state read by the swing drivers during one update.
struct SwingAnimIn {
  const Mat4* actorXf;      // [actor+0] world matrix; nullptr selects the identity at 0xa019980
  state::ActorClock clock;  // actor+0x90
  double gameTime;          // 0xc10e6e0
  double gameTime2;         // 0xc10e6f8
  uint8_t graphA0, graphA8; // [graph+0xa0], [graph+0xa8]
  bool webObj;              // [cache+0x2e8] != 0
  bool phaseActor;          // the actor handle at proc+0x108 resolves (0x28a8970)
  uint8_t leanDirect;       // 0x99e81d8: the lean follows its target directly in phases 1-2
  float leanPow;            // 0x99e81dc
  float leanRampA;          // 0x99e81e0
};

// Engine calls of the swing drivers besides the graph.
struct SwingAnimEngine {
  // 0x34d2ae0 + 0x3535fd0: world point to the attach entity's local space.
  virtual Vec3 ToLocal(uint32_t attach, const Vec3& world) = 0;
  // Joint world matrices: 0x2b15dc0(entity, &m, hash) (chest), 0x2b15fe0(entity, &m, hash), and in phase 1
  // 0x28da620(instance of the last LayerInstance, &m, entity, 0, hash, 0x2af4760()).
  virtual Mat4 JointA(uint32_t hash) = 0;
  virtual Mat4 JointB(uint32_t hash) = 0;
  virtual Mat4 JointAnim(uint32_t hash) = 0;
  // 0x1461840(0x28a42c0(actor, 0xb262790, 0), &m, 4.0, 0): chest offset while looping.
  virtual void ChestOffset(const Mat4& m) = 0;
  // Web line object [cache+0x2e8] (visual): 0xaac7a0(web, &line, 2, hand, 0, 0, 0) attaches the line.
  virtual bool WebAttach(uint32_t& line, uint32_t hand) = 0;
  virtual void WebSetEnd(uint32_t line, uint32_t attach, const Vec3& p) = 0;  // 0xab5290
  virtual void WebSetHand(uint32_t line, uint32_t hand) = 0;                  // 0xab5170
  virtual void WebHandChanged(uint32_t line) = 0;                             // 0x10ebd00
  virtual void WebTwoHand(uint32_t line) = 0;                                 // 0x10ebae0
  virtual void WebGrip(uint32_t line, float t) = 0;                           // 0x10ebb40
  // 0x132ef5e: 0x2a3eea0 HeroWebSwingFireEvent 0x21bbe6e8, then HeroWebFireEvent 0x7507304a (fire type +0x13c
  // kWebSwing 0x1d974ef7), from the hero, when the swing line's timer fires (whether or not the line attached).
  virtual void WebFired() = 0;
  // 0x132dd80: with +0x2eb set after SwingWeb, the hero's SoundSource parameter "Player_Swing_Time" (0x2d38870) to
  // SwingSpeedRatio.
  virtual void SwingTimeParameter(float v) = 0;
};

// 0x132daf0 per-frame animation update (stats calls omitted).
void SwingAnimUpdate(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e);
// Parts, in call order.
void SwingHand(SwingAnimProc& p, const SwingAnimIn& in, SwingAnimEngine& e);                  // 0x132ea40
void SwingPhase(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g);              // 0x132d2f0
void SwingRequest(SwingAnimProc& p, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e);  // 0x132e260
void SwingVars(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e);  // 0x132c290
void SwingFlop(SwingAnimProc& p, float dt, AnimGraph& g);                                      // 0x132dfb0
void SwingBend(SwingAnimProc& p, float dt, AnimGraph& g);                                      // 0x132d7d0
void SwingRate(SwingAnimProc& p, float dt, AnimGraph& g);                                      // 0x132e5f0
void SwingWeb(SwingAnimProc& p, float dt, const SwingAnimIn& in, SwingAnimEngine& e);          // 0x132ee00
// 0x132aaf0 rope hand for the loop animset (event kind = loopHand != 0).
void SwingRopeHand(SwingAnimProc& p, const SwingAnimIn& in, SwingAnimEngine& e);

// Helpers.
float SwingSpeedRatio(const SwingAnimProc& p, const SwingAnimIn& in);  // 0x1329fe0
void SetPhase(PhaseState& s, int8_t mode, const SwingAnimIn& in);      // 0x3676910 SetState(state, mode)
// 0x30d4560 ClosestOnSegment(out, a, b, p): returns the clamped parameter.
float ClosestOnSegment(Vec3* out, const Vec3& a, const Vec3& b, const Vec3& p);

}  // namespace msm2::anim
