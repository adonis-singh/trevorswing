// The hero's AnimImpactEventManager (ClassInfo 0xae905c0, vtable 0x539b738, 0x1728 bytes; docs/log/claude-wam.md):
// the melee manager's AnimDamageStart 0x10b6d60 builds its init data and adds it (0x28a42c0 -> Init 0xaf44e0), the
// kind 0xaf7d50, and the per-frame fire 0xaf8cb0 / target check 0xaf61f0. The component keeps its byte image; the
// words its readers use (the picker's 0xfc9d90 / 0xfc68a0, the MeleeAir checks 0x1244950 / 0x1249e80) are +0x1078
// times[12], +0x1150 count, +0x1164 the hit result, +0x1178.
//
// Ported: the words, the per-frame fire 0xaf8cb0 with its no-target hit, the impact's target hit 0xaf61f0, the synced gate
// 0xaf9be0, the damage request 0xaf55e0 and the nearest-impact search 0xaf7280 (round three of the active finisher;
// docs/re/finisher.md). Not ported (Env throws where a recording reaches them): the target tracking 0xaf8f30, the pending
// hit messages 0xaf8640, the trail message 0xaf8430, the effects of an impact without a sync index (hit pause 0x342a450,
// 0xaf6870 / 0xaf6f70 / 0xaf5510), and the damage request of a special state type (0xb6f463c9, 0xaf55e0's
// 0xaea57d0 branch).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace msm2::animimpact {

constexpr size_t kSize = 0x1728;
constexpr size_t kRequestSize = 0x200;  // the bytes of a DamageRequest 0xaf55e0 writes (+0x1e0 is the last)
constexpr size_t kEventSize = 0x160;    // the AttackFailedEvent: its fields end at +0x158
constexpr uint32_t kImpactEvent = 0x5c8c0ec0;   // the clip's impact events (EntityConfig_Begin 0x7149f2ca entries)
constexpr uint32_t kNoTargetTime = 0x737a70ab;  // the clip's no-target impact time -> +0x1178
constexpr uint32_t kTrailEvent = 0x949cd751;    // >= 0: +0x1189 bit 1 (the batch's trail messages off)

// 0xaf4fc0 then 0x10b6d60: the init data (0x1c bytes) 0xaf44e0 reads.
struct Init {
  uint32_t clip = 0;          // +0x0 the current anim's asset id
  uint32_t targets[2] = {};   // +0x4 the move's targets (move +0x60, at most 2)
  int32_t targetCount = 0;    // +0xc
  float hitPause = 0;         // +0x10 def +0x2bc (move +0x18c): +0x1174
  uint32_t move = 0;          // +0x14 the melee manager's +0x118
  uint8_t b18 = 1;            // def +0x3c4: +0x1188 bit 4
  uint8_t b19 = 1;            // +0x1188 bit 5
  uint8_t b1a = 0;            // the damage application is not 0x3b3c06d8: +0x1188 bit 3 (the kind runs)
  uint8_t b1b = 1;            // the state type IsA Synced (0x65f62a4b) and not def +0x2c5: +0x1188 bit 1
};
static_assert(sizeof(Init) == 0x1c);

// The move the component reads through 0xfbe2c0 (its state type and def bytes; the move's +0x1b8 bit 2 selects the
// move's own copies).
struct Env {
  virtual ~Env() = default;
  virtual bool HasMove(uint32_t move) = 0;
  virtual bool MoveStateIsA(uint32_t move, uint32_t typeHash) = 0;  // [def +0x268 +0x28] vf+0x40 (0xaf4e20 / ...)
  virtual uint32_t MoveF2a4(uint32_t move) = 0;                       // def +0x2a4 (move +0x174): +0x1180
  virtual uint8_t MoveF2c2(uint32_t move) = 0;                        // def +0x2c2 (move +0x192)
  // The clip (+0x1170) in the hero graph (0x29bd7b0(+0x48) then 0x28cc1a0): false when it is not playing.
  virtual bool ClipPlaying(uint32_t clip) = 0;
  // Its clip time with the frame's step: min(dt * rate * clip +0x404, 0.01) + clip +0x400 * +0x3f4; false when the
  // graph or the clip is absent (0xaf8cb0 returns then).
  virtual bool ClipTime(uint32_t clip, float dt, float* t) = 0;
  // EntityConfig_Begin(hero, the clip's asset, 0, 0x7149f2ca): the times of its impact events (in order) and
  // EntityConfig_Float of a hash (-1 without).
  virtual std::vector<float> ImpactTimes(uint32_t clip) = 0;
  virtual float ConfigFloat(uint32_t clip, uint32_t hash) = 0;
  [[noreturn]] virtual void Unhosted(const char* what) = 0;

  // ---- the target hit (round three). Every virtual is one engine callee of 0xaf8cb0 / 0xaf61f0 / 0xaf9be0 / 0xaf55e0 /
  // 0xaf7280 (RVA in the comment), answered from the world; the oracle compares each call's arguments. "Obj" is an
  // engine object's byte image (an actor, a component, a state type object); pointers inside it are read by the port
  // the way the exe reads them.
  using Obj = const uint8_t*;
  // The record i of the impacts (mgr +0x58 + i * 0x158, 0x16eded0): its SyncedAnimImpactDataHero payload (docs/re/finisher.md:
  // +0x28 DamageDuration, +0x38 HitPauseDuration, +0x40 ImpactJoint, +0xe8 DamageAmountWeight) or null; and the record's
  // +0x138 (mgr +0x190 + i * 0x158), the participant index in the synced manager (0: no sync).
  virtual Obj ImpactData(uint32_t i) = 0;
  virtual uint32_t SyncIndex(uint32_t i) = 0;
  // The move's state type object when it IsA the type (0xaf4e20 0xb6f463c9, 0xaf4f20 0x2a103e96, 0xaf4ea0 0xc3823366,
  // 0x699ec0 0x65f62a4b: [def +0x268 +0x28], the move's own copy with +0x1b8 bit 2), else null.
  virtual Obj MoveState(uint32_t move, uint32_t typeHash) = 0;
  // 0x29bd860 / 0x29bea20 on the hero actor (mgr +0x10): its component of the class at that .data RVA (0xc24eb60 the
  // SyncedAnimManagerGame, 0xb223f20, 0xb216130 the melee damage component), or null.
  virtual Obj HeroComponent(uint32_t classRva) = 0;
  virtual Obj HeroActor() = 0;            // [mgr +0x10]
  virtual uint32_t HeroHandle() = 0;      // *0x29ba730(mgr): the hero actor's handle
  virtual const float* HeroPosition() = 0;  // 0x29ba760 Driver_ActorPosition(mgr)
  virtual Obj Resolve(uint32_t handle) = 0;  // 0x28a8970: the actor of a handle (null for the null handle)
  virtual const float* ActorPosition(Obj actor) = 0;  // 0x378800: [[actor]+0x30] or the engine's default
  virtual float StateDt() = 0;                        // 0x29ba820(mgr)
  // 0x29bd7b0(mgr +0x48) then 0x28cc1a0 (the clip +0x1170): the clip's rate (+0x404) and time (+0x400 * +0x3f4).
  virtual bool ClipFields(uint32_t clip, float* rate, float* time) = 0;
  // 0x29bd7b0(mgr +0x50), then 0x351f100(that, &handle): false without the object.
  virtual bool GraphHandle(uint32_t handle) = 0;
  // 0x29bd7b0(mgr +0x48), then 0x28cc750(that, 0): the graph's time; false without the graph.
  virtual bool GraphTime(float* t) = 0;
  // The SyncedAnimManagerGame's callees (0xc24eb60 component image).
  virtual bool SyncedA(Obj sm) = 0;                                // 0x36a0d30
  virtual bool SyncedB(Obj sm, uint32_t handle, uint32_t arg) = 0;  // 0x36a0db0(sm, handle, 4)
  virtual uint32_t SyncedParticipant(Obj sm, uint32_t index) = 0;   // 0x36a0940(sm, &out, index): out
  virtual void SyncedPoint(Obj sm, uint32_t handle, float out[3]) = 0;  // 0x36a0c00(sm, tmp, handle, 0) +0x30
  // 0x36a09c0(sm, out, handle, pos, &actorPos): the anchor offset of the participant; pos is the impact position slot
  // (mgr +0x10a8 + 12 i) or null.
  virtual void SyncedOffset(Obj sm, uint32_t handle, const float* pos, const float actorPos[3], float out[3]) = 0;
  virtual float SyncedWeight(Obj sm, uint32_t heroHandle) = 0;      // 0x36a0970(sm, heroHandle, 0): xmm0
  // 0xaf61f0's failure path: the AttackFailedEvent (0x240f990, 0x2412170, fields, 0x29ba890 to the hero and the target).
  virtual void SendAttackFailed(const uint8_t* event, uint32_t hero, uint32_t target) = 0;
  // ---- 0xaf55e0's damage request (the DDLScoped<DamageRequest> 0x39ec8b0 + vf10 0x39ef690 .. vf12 0x39eee10 + 0x39ec9d0)
  virtual void NewRequest(uint8_t* req) = 0;  // constructs it (kRequestSize bytes)
  virtual void SetProperty(uint8_t* req, uint32_t hash, const void* data, uint32_t size) = 0;  // 0x3425e70
  virtual void MoveDamage(Obj comp, uint8_t* req, uint32_t move, int32_t code) = 0;            // 0xfb8d00
  // 0x3409b40(0xa053210, &target, dir, pos, negDir, -1, req): the hit effect.
  virtual void HitEffect(uint32_t target, const float dir[3], const float pos[3], const float negDir[3], uint8_t* req) = 0;
  // 0x39eee10 (vf12, sends the request) and the destructor 0x39ec9d0. impact: the impact index being hit (-1: none), host context.
  virtual void SendRequest(uint8_t* req, int32_t code, int32_t impact, Obj target) = 0;
  virtual uint32_t JointHash(int32_t joint) = 0;                      // [[0x9ac4838] +0x20][joint]
  // The hero skeleton's world position of a joint: 0x2b16f60 / 0x2b15fe0 + 0x31151c0 or 0x2b16f20 / 0x2b15dc0 + 0x31151c0.
  virtual bool JointPosition(uint32_t jointHash, float out[3]) = 0;
  virtual void Special1157e70(Obj comp, uint32_t move) = 0;           // 0xaf55e0's 0x2a103e96 branch (comp 0xb223f20)
  // The target actor's hit reaction nudges, each a component lookup and a call: 0x42dee0 / 0x5ea5b0 (vf+0x20(c, 0.0f)),
  // the BehaviorHost 0xc1e3820's 0x3276d90 + 0x3277300 (clock, [0xc10e6f4]), the 0xc248be0 component's 0x367f680.
  virtual bool TargetVf20A(Obj actor) = 0;
  virtual bool TargetVf20B(Obj actor) = 0;
  virtual bool TargetBehavior(Obj actor) = 0;
  virtual void TargetImpact(Obj actor) = 0;
};

class Component {
public:
  uint8_t* data() { return b_.data(); }
  const uint8_t* data() const { return b_.data(); }
  // 0xaf44e0 (with 0xaf7d50(c, 0) at its end).
  void Init(const Init& in, Env& e);
  // 0xaf7d50(c, synced): the kind (+0x1168) from the move's state type and the targets.
  void Kind(bool skipSynced, Env& e);
  // The batch update 0xaf4b70 for this component: 0xaf8f30, the fire 0xaf8cb0(c, dt * +0x18) and 0xaf8640.
  void Update(float dt, Env& e);
  // 0xaf8cb0(c, dt): the no-target hit and the impacts whose time the clip reached fire.
  void Fire(float dt, Env& e);
  // 0xaf61f0(c, i, &pending): impact i hits its target; *pending is set when the clip has not yet reached the impact
  // (the caller tries again next frame).
  void HitImpact(uint32_t i, bool* pending, Env& e);
  // 0xaf9be0(c, syncIndex, flag, pos): the synced hit's range gate.
  bool Gate(int32_t syncIndex, bool flag, const float* pos, Env& e);
  // 0xaf55e0(c, code, impact, target): the damage request to the target (code 1 the no-target hit, 2 an impact).
  void Hit(int32_t code, uint32_t impact, Env::Obj target, Env& e);
  // 0xaf7280(c): the impact whose time is nearest the graph's time (-1: none).
  int32_t Nearest(Env& e);

private:
  template <class T> T get(size_t o) const { T v; std::memcpy(&v, b_.data() + o, sizeof v); return v; }
  template <class T> void put(size_t o, T v) { std::memcpy(b_.data() + o, &v, sizeof v); }
  std::vector<uint8_t> b_ = std::vector<uint8_t>(kSize, 0);
};

// 0x10b6d60's init data: clip, the move's targets (its +0x60 list), def bytes, the damage application's type.
struct MoveFacts {
  bool present = false;        // 0xfbe2c0(mgr +0x118) found the move
  const uint32_t* targets = nullptr;  // move +0x60 (count +0x68)
  int32_t targetCount = 0;
  float hitPause = 0;          // def +0x2bc / move +0x18c
  uint8_t defF3c4 = 0;
  uint32_t applicationType = 0;  // [def +0x290 / move +0x160] vf+0x8
  bool synced = false;         // state type IsA 0x65f62a4b (and the object present)
  uint8_t syncedOff = 0;       // def +0x2c5 / move +0x195
};
Init AnimDamageInit(uint32_t clip, uint32_t move, const MoveFacts& m);

}  // namespace msm2::animimpact
