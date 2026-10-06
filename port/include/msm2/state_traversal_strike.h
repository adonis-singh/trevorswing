// DriverUpdate 0x29ba030(this, cls, idx, dt) runs batch idx of cls's parent class ([cls +0x80]) on this instance:
// TSF's batch A runs the rush's batch A (the flight's motion 0x1293170), TSF's Local batch the rush Local's batch.
//
// HeroStateTraversalStrikeFlight (ClassInfo 0xb258580, 0x490 bytes) and its Local (0xb258680, 0x150 bytes): the air
// web strike. HeroStateWebLineFireLocal's CheckTransitions requests it through TM +0x4f0 (0x1122670) once the line
// has reached the target; it flies the hero to the target on the strike clip and hands over to the melee move
// through TM +0x4f8 (HeroStateMeleeSynced). Both classes subclass HeroStateWebRushToMelee / ...Local (0xb23f8f0 /
// 0xb23fa00, the ground web strike) and run its code:
//   processor: OnEnter 0x13c37d0 = rush OnEnter 0x128f2f0 + the HeroTraversalStrikeStartEvent; OnExit 0x13c38e0 = rush
//     OnExit 0x128fa30 + 0x10f9020 on [cache+0x1a0]; batch A 0x13c39e0: DriverUpdate, then after 0.3 s vf20 0x13c3960
//     (rush vf20 0x128fd80, the clip rate that lands the clip's end on the arrival time); batch B 0x13c3ab0 = rush
//     0x1292ae0 (platforms, target tracking 0x1293f30, the stuck timer, the side sweeps 0x12912e0, the descent sweeps,
//     the whoosh). TSF's DriverUpdate runs the rush's batch A (0x1291670 / 0x1292260 / 0x1291e60 / 0x1293170 /
//     0x12939e0): the flight's motion.
//   Local: OnEnter 0x13c3c00 = rush 0x1294780, CheckTransitions = rush 0x1294950 (TM +0x4f8 when in range), OnExit
//     0x13c3c10 (camera, then rush 0x1294810), vf20 0x13c3d80 empty, batch 0x13c3dd0 DriverUpdate only.
//
// Both keep MSM2's byte layout (the oracle compares it). Engine calls go through TraversalStrikeEngine, one virtual per
// MSM2 call or fixed call group, named where declared.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

#pragma pack(push, 1)
// One of the 12 initial side sweeps (0x12912e0): a 0.3 m sphere from the hero to the destination and back.
struct WebRushSweep {
  Vec3 from;            // +0x00
  Vec3 to;              // +0x0c
  uint8_t pad18[0x18];  // +0x18
  uint16_t done;        // +0x30 (0 when issued)
  uint32_t fwd;         // +0x32 Coll_IssueSweep handle from -> to (0xffff when idle)
  uint32_t back;        // +0x36 to -> from
  uint8_t pad3a[2];     // +0x3a
};
static_assert(sizeof(WebRushSweep) == 0x3c);

struct WebRushProc {
  uint8_t base[0x100];  // State
  uint32_t move;        // +0x100 the strike move (data +0x2b)
  uint64_t target;      // +0x104 EntityHandle (data +0x23)
  Vec3 heroStart;       // +0x10c
  Vec3 anchor;          // +0x118 the target's anchor (its position + the offset in its basis)
  Vec3 aim;             // +0x124 the strike point
  Vec3 offset;          // +0x130 the anchor offset (target basis)
  uint32_t platform;    // +0x13c handle of the target's platform
  Vec3 dest;            // +0x140 where the hero flies
  Vec3 heroPrev;        // +0x14c
  Vec3 vel;             // +0x158
  float speed;          // +0x164
  float rise;           // +0x168
  float duration;       // +0x16c
  float f170;           // +0x170
  float f174;           // +0x174 0.4 * duration
  float f178;           // +0x178
  float f17c;           // +0x17c
  float f180;           // +0x180
  float f184[3];        // +0x184
  float range;          // +0x190 WAM WebStrikeIntro +0x30 (or the sync distance, at most 2.5)
  float rangeY;         // +0x194 +0x34 (or the sync height + 1, at most 1.25)
  float syncDist;       // +0x198
  float arrive;         // +0x19c time in state at arrival
  float stuck;          // +0x1a0
  uint32_t lockHandle;  // +0x1a4 [cache+0xa8] vf+0x50(0x2000)
  uint32_t h1a8;        // +0x1a8 [cache+0x2e8] 0x10ebfb0
  uint32_t h1ac;        // +0x1ac
  float lineStop;       // +0x1b0 the StopWebLineEvent time
  uint8_t flags0;       // +0x1b4 1 on a platform, 2 lost, 8 stuck, 0x20 alt config, 0x40 side sweeps, 0x80 descent
  uint8_t flags1;       // +0x1b5 1 descent sweeps issued, 0x20 whoosh sent
  uint8_t pad1b6[2];
  WebRushSweep sweeps[12];  // +0x1b8
  uint32_t descentA;    // +0x488
  uint32_t descentB;    // +0x48c
};
static_assert(offsetof(WebRushProc, move) == 0x100);
static_assert(offsetof(WebRushProc, dest) == 0x140);
static_assert(offsetof(WebRushProc, range) == 0x190);
static_assert(offsetof(WebRushProc, flags0) == 0x1b4);
static_assert(offsetof(WebRushProc, sweeps) == 0x1b8);
static_assert(sizeof(WebRushProc) == 0x490);

struct WebRushLocal {
  uint8_t base[0x140];  // StateDriverLocal
  uint32_t move;        // +0x140 (data +0x2b)
  uint64_t target;      // +0x144 (data +0x23)
  uint8_t f14c;         // +0x14c kJump during the rush (vf20 0x1295390): TM +0x140
  uint8_t entered;      // +0x14d (rush Local batch 0x12955c0: vf19 ran)
  uint8_t pushOff;      // +0x14e (data +0x2f)
  uint8_t pad14f;
};
static_assert(sizeof(WebRushLocal) == 0x150);
#pragma pack(pop)

// The transition data both OnEnters read (WebLineFireData's bytes): +0x23 target, +0x2b move, +0x2f push flag,
// +0x30 alt-config flag.
struct WebRushData {
  uint8_t bytes[0x31];
};

struct TraversalStrikeEngine {
  virtual ~TraversalStrikeEngine() = default;
  // ---- the state machine
  virtual void StateOnEnter() = 0;          // State_OnEnter 0x3673ab0
  virtual void ProcessorBaseOnExit() = 0;   // 0x3674a80
  virtual void LocalOnEnter() = 0;          // 0x3678b70
  virtual void LocalOnExit() = 0;           // HeroStateBaseLocal_OnExit 0x119f330
  virtual void SetProcFlags(uint32_t f) = 0;  // HeroState_SetProcFlags 0x119e120
  virtual void DriverUpdate(uint32_t cls, float dt) = 0;  // 0x29ba030(this, cls, 0, dt)
  virtual float TimeInState() = 0;          // State_TimeInState 0x3673d70
  virtual float TimeInPhase() = 0;          // State_TimeInPhase(this, 0)
  virtual float StateDt() = 0;              // State_Dt 0x29ba820
  virtual uint32_t Base1c() = 0;            // the state's +0x1c
  virtual float TimeScale() = 0;            // the state's +0x18 (batch dt scale)
  virtual uint8_t BaseFlags25() = 0;        // the state's +0x25 (batches skip on bit 1, run on bit 0)
  virtual WebRushProc* Processor() = 0;     // the Local's processor (0x119f3f0)
  virtual bool NextIs(uint32_t classInfo) = 0;  // ClassInfo_IsA(next, cls); false without a next state
  virtual bool HasNext() = 0;
  // ---- actors
  virtual uint64_t ResolveHandle(uint64_t h) = 0;   // EntityHandle_Resolve 0x34d2d20
  virtual uint32_t IdOfHandle(uint64_t h) = 0;      // 0x34d2e50
  virtual uint32_t ActorId(uint64_t actor) = 0;     // (actor+8 & 0x7ff) << 20 | (actor+0xc & 0xfffff), no call
  virtual Vec3 HeroPosition() = 0;                  // Driver_ActorPosition 0x29ba760
  virtual Vec3 ActorPosition(uint64_t actor) = 0;   // 0x378800
  virtual const uint8_t* HeroXform() = 0;               // [[this+0x10]]: matrix, +0x78 scale (null without)
  virtual const uint8_t* ActorXform(uint64_t actor) = 0;  // [actor] (null: the port uses the identity 0xa019980)
  // ---- moves and the melee config
  virtual bool MoveExists(uint32_t move) = 0;       // 0xfbe2c0
  virtual uint32_t MoveFlags(uint32_t move) = 0;    // the move found: +0xd0
  virtual uint32_t MoveVariety(uint32_t move) = 0;  // the move found: [+0x98] +0x14
  // [[move+0x90]+0x258] vf+0x40(type) ? that record : null (the move found)
  virtual const uint8_t* MoveWamData(uint32_t move, uint32_t type) = 0;
  virtual uint32_t FollowMove(uint32_t move) = 0;   // 0xfc8c70([cache+0x208], &out, move)
  virtual void MoveFbd600(uint32_t move) = 0;       // 0xfbd600 on the move found
  virtual const uint8_t* MeleeConfig() = 0;         // 0x10b7370([cache+0x178])
  virtual void MeleeMoveStart(uint32_t move) = 0;   // 0x10b87a0([cache+0x178], move, 5)
  virtual bool MeleeManager() = 0;                  // [cache+0x178] != 0
  virtual void MeleeMoveEnd() = 0;                  // 0x10b81f0
  // ---- events (each takes the hero's id, 0x29ba730, first): 0x2a3eea0(0xbb51c20, hash, hero, &hero, 1, ...) /
  // 0x2a3f080(.., hash, hero, &to, 1, ...); the port writes the payload (+0x138, +0x140) and the flags (+8, +0x18)
  virtual uint8_t* HeroEvent(uint32_t hash) = 0;
  virtual uint8_t* TargetEvent(uint32_t hash, uint32_t to) = 0;
  virtual void EventVec(uint8_t* field, const Vec3& v) = 0;  // 0x2ffddb0
  // ---- the strike's damage (rush OnEnter): DamagePacket 0x39ec800 / 0x39ef460, 0xfb8d00([cache+0x1f0], move, 1,
  // &p, 0), the target id at +0x1e0, 0x69bdc0(comp, hero, &p); the impulse 0xbe0e90(target, 0x1f, hero, &dir, 0, 0);
  // the packet's destructors 0x39eed40 / 0x39ec9b0
  // (each takes the hero's id, 0x29ba730, where MSM2 does: before 0x69bdc0 / 0xbe0e90 / 0x69bd40)
  virtual void StrikeDamage(const uint8_t* comp, uint32_t move, uint32_t targetId) = 0;
  virtual uint8_t* StrikeImpulse(uint32_t targetId, const Vec3& dir) = 0;
  virtual void StrikeDamageEnd() = 0;
  virtual void StrikeEnd(const uint8_t* comp, uint32_t move) = 0;  // 0x69bd40(comp, hero, move)
  virtual const uint8_t* ActorComp(uint64_t actor, uint32_t cls) = 0;  // Actor_FindComponent / 0x29bea20
  virtual const uint8_t* HeroComp(uint32_t cls) = 0;                   // the same on [this+0x10]
  virtual uint8_t* HeroCompMut(uint32_t cls) = 0;
  // ---- the hero's systems (cache)
  virtual void Combat228Start(uint32_t targetId, uint32_t base1c) = 0;  // 0x1053810([cache+0x228], 5, id, b, 0)
  virtual void Combat228End() = 0;          // [cache+0x228] && 0x10537b0
  virtual void Cache1f0Flag(uint32_t f) = 0;  // 0xfb8c80([cache+0x1f0], f)
  virtual void AdjustDir(uint64_t target, Vec3* dir, uint32_t move) = 0;  // 0xfbb590([cache+0x1f0], t, &d, move, 1)
  virtual bool Cache1f0() = 0;              // [cache+0x1f0] != 0
  virtual void Cache1f0Dist(float d) = 0;   // [cache+0x1f0] +0x108
  virtual void Cache2e8Begin(uint32_t* a, uint32_t* b) = 0;  // 0x10ebfb0([cache+0x2e8], &+0x1ac, &+0x1a8)
  virtual bool Cache2e8() = 0;
  virtual void Cache2e8End(uint32_t* h) = 0;  // 0xab25e0([cache+0x2e8], h, 0, 0)
  virtual void Cache230(uint32_t v) = 0;    // [cache+0x230] && 0xb633e0(c, v)
  virtual uint8_t* Mover() = 0;             // [cache+0xf8] (null without)
  virtual void ActorSet3520520(float v) = 0;  // 0x3520520(actor, v)
  virtual void Actor351fd90() = 0;          // 0x351fd90(actor)
  virtual void ActorFbb030(uint32_t f) = 0;   // 0xfbb030(actor, f)
  virtual void Comp1013280(const uint8_t* comp) = 0;  // 0x1013280
  virtual void Cache160(uint8_t v) = 0;     // [cache+0x160] +0x94 (skipped when null on exit; the enter writes it)
  virtual bool Cache160Exists() = 0;
  virtual uint32_t CacheA8Lock(uint32_t v) = 0;  // [cache+0xa8] vf+0x50(v)
  virtual bool CacheA8() = 0;
  virtual void CacheA8Unlock(uint32_t h) = 0;    // vf+0x58(h)
  virtual void CacheF0End() = 0;            // [cache+0xf0] && 0x10ba7e0 + 0x10ba8e0
  virtual bool Cache1a0() = 0;              // [cache+0x1a0] != 0
  virtual void Cache1a0Target(uint64_t t) = 0;   // 0x10f8ca0(c, t, 2)
  virtual uint8_t Cache1a0Byte() = 0;       // 0x10f8170(c)
  virtual void Cache1a0End() = 0;           // 0x10f9020(c)
  // ---- the clip
  virtual void GraphTag(uint32_t tag, uint32_t value) = 0;   // 0x28ce990([cache+0x50], ..)
  virtual void GraphRequest(uint32_t cls, float blend) = 0;  // AnimGraph_Request(g, &h, cls, 0, blend, 0)
  virtual float ClipEvent(uint32_t key) = 0;      // 0x3256ed0(actor, key, 0)
  virtual float GraphDuration() = 0;              // 0x28cc330(g, 0)
  virtual float GraphTime() = 0;                  // 0x28cc750(g, 0)
  virtual void GraphRate(float r) = 0;            // 0x28ce590(g, r, 0)
  // the follow move's clip sync offset: 0x28ce180(g, &h, cls, 1), 0x28b6720, 0x28f3b50(clip, kRange, kRangeLong),
  // 0x2af4760, 0x28da300(entry, &out, skel, 0, 'sync', ..): 0 no entry, 1 entry without sync, 2 sync (out +0x30)
  virtual int FollowSync(uint32_t cls, Vec3* out) = 0;
  // ---- the target
  virtual uint32_t PlatformId(const uint8_t* comp) = 0;   // 0x29bd7b0(comp+0x8c): +0x1c (0 without)
  virtual Vec3 StrikePoint(const uint8_t* comp) = 0;                // 0x62e3e0
  // 0xfddcd0(comp, hero, follow) (false when null) then 0x2afa600 / 0x2afa210 on the target's bone: out
  virtual bool AnchorBone(const uint8_t* comp, uint64_t target, uint32_t follow, Vec3* out) = 0;
  virtual bool AnchorAdds(const uint8_t* comp) = 0;                 // 0xfdde50
  virtual Vec3 AnchorOffset(const uint8_t* comp) = 0;               // comp +0x120
  virtual bool OnPlatform(uint64_t target) = 0;                     // 0xf19e40(t, 1)
  virtual Vec3 PlatformPoint(const uint8_t* comp, const Vec3& p) = 0;  // Platform_TransformPoint 0x3533c10
  virtual Vec3 PlatformVector(const uint8_t* comp, const Vec3& at, const Vec3& v) = 0;  // 0x3533ae0
  virtual uint8_t* Handle(uint32_t h) = 0;                          // 0x29bd7b0
  virtual Vec3 HandlePoint(uint8_t* obj, const Vec3& p) = 0;        // obj vf+0x50(&out, &p, -1)
  virtual const uint8_t* HeroPlatform() = 0;                        // [cache+0x100]
  virtual Vec3 MoverVelocity(const uint8_t* m) = 0;                 // 0x4b0540(m + 0x2bc)
  // ---- collision sweeps: 0x2bcdee0(q, 3), the hero (0x2be4170 / 0x2bd6cd0 / 0x2bd6bc0), q +0x14 &= 0xfe, the
  // target's (0x2bd6bc0 / 0x2be4170 / 0x2bd6cd0), Coll_IssueSweep([0x9f57530], &h, q, a, b, r, 2, site), 0x2bd6b90
  virtual void SweepFilterHero() = 0;
  virtual void SweepFilterTarget(uint64_t t) = 0;
  virtual uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r, uint32_t site) = 0;  // site 0 initial, 1 descent
  virtual void SweepFilterEnd() = 0;
  // ---- the Local
  virtual void LockTarget(uint64_t t) = 0;      // 0xf272a0([cache+0x1a8], t, 0x10000, -1, -1, 4)
  virtual void Unlock() = 0;                    // [cache+0x1a8] && 0xf26f10(c, 0)
  virtual bool InputAllows(uint32_t ctx) = 0;   // [cache+0x60] vf+0x70(ctx)
  virtual bool Cache1c0() = 0;                  // [cache+0x1c0] != 0
  virtual bool Global99e7880() = 0;
  virtual bool Global99e7881() = 0;
  virtual bool Fn108ac00() = 0;
  virtual void HeroPush(const uint8_t* comp, uint64_t t, const Vec3& p) = 0;  // 0x15a1a40
  virtual void DilationEnd() = 0;               // 0x2daf240(0x9f97420, 0)
  virtual void CameraExit() = 0;                // [cache+0x108]: 0xf7bfc0(+0x3a8, 1), 0xf79850(+0xfa0)
  virtual void CameraRelease() = 0;             // [cache+0x108]: 0x1060870(c, 1, 1, 0), 0x105c660(c, -1)
  virtual void Focus9d8() = 0;                  // 0x9d89b0(actor) && 0x9d87e0
  virtual void Cache110End() = 0;               // [cache+0x110]: 0x10390a0, 0x1039690 && 0x9d6ce0(o, 0)
  virtual void Cache250End() = 0;               // [cache+0x250] && 0xf2edc0
  virtual void Rumble300() = 0;                 // [cache+0x300] vf+0x58(0xb, -1)
  // ---- TM (the HeroTransitionManager [this+0x110])
  virtual bool TmVf6f8(uint32_t a, uint32_t b) = 0;
  virtual bool TmVf700() = 0;                   // (0, 0, &{0,0,0, 0,0,0, 0, 0})
  virtual bool TmVf668() = 0;                   // (-1, 1, -0.9, 0)
  virtual bool TmVfC8() = 0;                    // (0.2, 0, 0x800)
  virtual bool TmVf140(uint64_t t) = 0;         // (t, 1, 0)
  virtual bool TmVf788(uint64_t t) = 0;
  virtual bool TmVfF8() = 0;                    // (0)
  virtual bool TmVf4f8(uint32_t follow, const Vec3& aim, float range) = 0;
  virtual void FallRequestCtor() = 0;           // FallRequest_Ctor 0x1134e30 (the request's +0x58 = 0x12)
  virtual bool TmVfB0() = 0;                    // (&0, 1, &request)
  virtual bool TmVf68() = 0;                    // (1, 0, 0, 0, -1, 0, 1, 0, 0, 0, 0, 0, 0)
  // ---- HeroStateWebRushToMelee's own (the ground strike): batch A's sweeps, timing and motion
  virtual const uint8_t* CollResult(const uint32_t* h) = 0;  // Coll_GetResult 0x2beea10 (null: none; u16 +0xa hits)
  virtual Vec3 CollHitPosition(const uint8_t* r) = 0;        // CollResult_HitPosition 0x2bf1a40(r, 0)
  virtual float FrameRate() = 0;                             // 0x2c82a80(0xc0b28b0)
  virtual float G99e8088() = 0;                              // .data 0x99e8088 (0.1)
  virtual float G99e808c() = 0;                              // .data 0x99e808c (50)
  virtual void MoverMove(const Vec3& disp, const Vec3& face) = 0;  // MoverStandard_Move 0x35145b0(mover, &d, &f, 0, 0)
  virtual uint8_t* MoverPlatform() = 0;                      // 0x29bd7b0(0x35139d0(mover) + 0x8c)
  virtual Vec3 MoverVf78() = 0;                              // mover vf+0x78(&out)
  virtual Vec3 PlatformPointVf68(uint8_t* obj, const Vec3& p) = 0;  // obj vf+0x68(&out, &p, -1)
  // the hit's warning: the hero's TargetSpaceChecker (0xae97840) and [cache+0xf0]
  virtual const uint8_t* SpaceEntry(const uint8_t* checker, uint32_t id) = 0;  // 0xb582f0(c, id, -1)
  virtual void SpaceMark(const uint8_t* checker, uint32_t id) = 0;             // 0xb59070(c, id, 5, -1)
  virtual void F0Clear() = 0;                                // 0x10ba8e0([cache+0xf0])
  virtual void F0Begin() = 0;                                // 0x10baf30([cache+0xf0], 1)
  virtual void F0Point(const Vec3& p) = 0;                   // 0x10bb320([cache+0xf0], &p)
  // the Local's camera (vf19 / vf21) and its kJump check (vf20)
  virtual bool G99e8080() = 0;                               // .data 0x99e8080
  // [cache+0x108]: +0x80 = 1, +0x84 = 2, 0x1060870(c, 0, 1, 0), c vf+0xc0(&tmp, [0x107dad0([cache+0x80]) + 0x194],
  // "Web Rush Fly", 1, 0)
  virtual void RushCamera() = 0;
  virtual uint32_t MoveDef34(uint32_t move) = 0;             // [move+0x90] +0x34 (the move found)
  virtual void Rumble300Start(uint32_t a, uint32_t id) = 0;  // 0xaa1c30([cache+0x300], 0xb, a, id)
  virtual bool Cache110Obj() = 0;                            // 0x1039690([cache+0x110]) != 0
  virtual void Cache110ObjTarget(uint32_t id) = 0;           // 0x9d6d70(that, id, -1)
  virtual void Cache250Start(const uint8_t* p) = 0;          // 0xf32e40([cache+0x250], p)
  virtual bool CameraFovActive() = 0;                        // 0x105e100([cache+0x108], 0)
  virtual void CameraFov(float v) = 0;                       // 0x103b7d0([cache+0x110], v, v, 1)
  virtual bool ButtonPressed(uint32_t h, float window) = 0;  // HeroButtonCache_Pressed([cache+0x68], h, w, 0, 0)
  virtual bool ButtonHeld(uint32_t h, float minHold, float maxAge, bool ev, bool ih) = 0;  // 0x1056430
  // TSF Local vf19 0x13c3c90: 0x36743a0([this+0x48], 0) when it IsA HeroStateTraversalStrikeFlight (else null);
  // [cache+0x108] (unchecked): 0xf7df50(+0x3a8, 0xb, 1), 0xf79810(+0xfa0, id), the shake cm vf+0xc0(&tmp,
  // [0x107dad0([cache+0x80])+0x20c], "Traversal Strike", 1, 0), 0xf797b0(+0xfa0, the processor's +0x19c)
  virtual const WebRushProc* TsfProcessor() = 0;
  virtual void StrikeCameraMode() = 0;
  virtual void StrikeCameraTarget(uint32_t id) = 0;
  virtual void StrikeShake() = 0;
  virtual void StrikeTimer(float t) = 0;
};

// ---- the TM transitions around it (HeroTransitionManager): +0x4f0 0x1122670 requests the state for the line's target
// (HeroStateWebLineFireLocal's CheckTransitions), +0x4f8 0x11227d0 hands the hero to the follow move (TM +0x168).
struct TraversalStrikeTmEnv {
  virtual ~TraversalStrikeTmEnv() = default;
  virtual void QueryInit(uint8_t q[0x90]) = 0;                // 0xfc5590
  virtual bool WamQuery(uint8_t q[0x90], uint64_t target) = 0;  // 0xfc7740([cache+0x208], q, 1, 2, target, 0x20, 0)
  virtual uint64_t TargetHandle(uint32_t actorId) = 0;        // 0x34d2ae0
  virtual uint32_t ActorId(uint64_t actor) = 0;               // (actor+8 & 0x7ff) << 20 | (actor+0xc & 0xfffff)
  virtual const uint8_t* HeroComp(uint32_t cls) = 0;          // Actor_FindComponent / 0x29bea20 on [tm+0x10]
  virtual const uint8_t* ActorComp(uint64_t actor, uint32_t cls) = 0;
  virtual bool RequestState(uint32_t classInfo, const uint8_t* data) = 0;  // [tm+0x50] vf+0x50(cls, data)
  virtual uint32_t TmF7c0() = 0;                              // tm +0x7c0
  virtual Vec3 HeroPosition() = 0;                            // Driver_ActorPosition 0x29ba760
  virtual bool MoveExists(uint32_t move) = 0;                 // 0xfbe2c0
  virtual int32_t MoveTargetCount(uint32_t move) = 0;         // the move found: +0x68
  virtual uint32_t MoveTarget0(uint32_t move) = 0;            // the move found: +0x60
  virtual uint64_t Resolve(uint32_t id) = 0;                  // 0x28a8970
  virtual const uint8_t* Coll140(uint32_t actorId) = 0;       // 0x33d9820([cache+0x140], id, -1)
  virtual bool Coll140Flag(const uint8_t* o) = 0;             // 0x33d9950
  virtual const uint8_t* CollEntry(uint32_t actorId) = 0;     // 0x10d2f20([cache+0x130], id, -1)
  virtual bool TmVf168(const uint8_t q[0x90]) = 0;            // TM +0x168 (HeroStateMeleeSynced and the other WAM states)
  // TM +0x198 0x110a0c0
  virtual const uint8_t* MoveWamData(uint32_t move, uint32_t type) = 0;  // [[move+0x90]+0x258] vf+0x40(type) ? it : null
  virtual uint32_t FollowMove(uint32_t move) = 0;             // 0xfc8c70([cache+0x208], &out, move)
  virtual float Mover6dc() = 0;                               // [cache+0xf8] +0x6dc
  virtual Vec3 ActorPosition(uint64_t actor) = 0;             // 0x378800
  virtual Vec3 TmHeroPosition() = 0;                          // tm +0x710
  virtual bool TmVf4f8(uint32_t follow, const Vec3& aim, float range) = 0;
  virtual bool Cache1c0() = 0;                                // [cache+0x1c0] != 0
};
// The transition data classes' ids (.data 0xb23f96c HeroStateWebRushToMelee, 0xb2585fc HeroStateTraversalStrikeFlight).
struct TraversalStrikeIds {
  uint32_t rushId, tsfId;
};
bool TransitionTraversalStrike(uint64_t target, const TraversalStrikeIds& ids, TraversalStrikeTmEnv& e);  // 0x1122670
bool TransitionStrikeMelee(uint32_t follow, const Vec3& aim, float range, TraversalStrikeTmEnv& e);       // 0x11227d0
// TM +0x198 0x110a0c0 TransitionWebRushToMelee (from TM +0x168 for a WAMHeroStateType_WebStrikeIntro move): the
// follow move straight through TM +0x4f8 when the target is already within the move's StartAttackDistanceXZ and
// height, else HeroStateWebRushToMelee.
bool TransitionWebRushToMelee(const uint8_t q[0x90], const TraversalStrikeIds& ids, TraversalStrikeTmEnv& e);

constexpr uint32_t kWebRushToMelee = 0xb23f8f0;
constexpr uint32_t kWebRushToMeleeLocal = 0xb23fa00;
constexpr uint32_t kTraversalStrikeFlight = 0xb258580;
constexpr uint32_t kTraversalStrikeFlightLocal = 0xb258680;

// Processor entries.
void TsfOnEnter(WebRushProc& p, const WebRushData& d, TraversalStrikeEngine& e);  // 0x13c37d0
void TsfOnExit(WebRushProc& p, TraversalStrikeEngine& e);                         // 0x13c38e0
void TsfBatchA(WebRushProc& p, float dt, TraversalStrikeEngine& e);               // 0x13c39e0 (one instance)
void TsfBatchB(WebRushProc& p, float dt, TraversalStrikeEngine& e);               // 0x13c3ab0 (one instance)
// Local entries.
void TsflOnEnter(WebRushLocal& l, const WebRushData& d, TraversalStrikeEngine& e);  // 0x13c3c00 = 0x1294780
bool TsflCheckTransitions(WebRushLocal& l, TraversalStrikeEngine& e);               // 0x1294950
void TsflOnExit(WebRushLocal& l, TraversalStrikeEngine& e);                         // 0x13c3c10
void TsflBatch(WebRushLocal& l, float dt, TraversalStrikeEngine& e);                // 0x13c3dd0 (one instance)

// HeroStateWebRushToMelee (vtable 0x544ec70) and its Local (0x544ee00): the ground web strike. The processor runs its
// motion itself (batch A: the side sweeps' vault 0x1291670, Steer, the replan 0x1291e60, the move 0x1293170, the
// target's warning 0x12939e0); the Local's OnEnter is TSF's (0x1294780), its CheckTransitions the same 0x1294950 with
// vf20 0x1295390 (kJump -> +0x14c), its batch runs the camera (vf19 once, vf21).
void RushEnter(WebRushProc& p, const WebRushData& d, TraversalStrikeEngine& e);     // vf11 0x128f2f0
void RushExit(WebRushProc& p, TraversalStrikeEngine& e);                            // vf13 0x128fa30
// 0x128fee0 (one instance). tsf: a HeroStateTraversalStrikeFlight instance (its batch A's DriverUpdate runs this, the
// parent class's batch 0 (0x29ba030 calls [ClassInfo +0x80] batch idx), with TSF's vf20 0x13c3960).
void RushBatchAOne(WebRushProc& p, float dt, TraversalStrikeEngine& e, bool tsf);
void RushBatchBOne(WebRushProc& p, float dt, TraversalStrikeEngine& e);             // 0x1290030 (one instance)
bool RushLocalCheckTransitions(WebRushLocal& l, TraversalStrikeEngine& e);          // 0x1294950
void RushLocalOnExit(WebRushLocal& l, TraversalStrikeEngine& e);                    // vf13 0x1294810
// 0x12955c0 (one instance); tsf: a HeroStateTraversalStrikeFlightLocal instance (its DriverUpdate's), whose vf19 is
// 0x13c3c90 (the strike camera).
void RushLocalBatch(WebRushLocal& l, float dt, TraversalStrikeEngine& e, bool tsf);

}  // namespace msm2::state
