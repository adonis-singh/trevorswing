// HeroRangedTargetProcessor (ClassInfo 0xb222560, 0x10040 bytes, [HeroPointerCache+0x138]): the per-frame candidate
// gather, filters, scoring and per-type picks that the web strike, web yank, gadgets and zips read their target from
// (docs/re/ranged-target.md). The object stays a raw 0x10040-byte image here: the layout is the executable's, the oracles
// compare it byte for byte, and `rt::off` names every offset a ported function touches. Engine objects (actors, components,
// handles, rays) are behind `Engine`, one virtual per MSM2 call.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "msm2/math.h"

namespace msm2::rt {

constexpr size_t kProcessorSize = 0x10040;

template <class T> inline T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> inline void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
inline sf rdf(const uint8_t* p, size_t off) { return sf(rd<float>(p, off)); }
inline void wrf(uint8_t* p, size_t off, sf v) { wr<float>(p, off, v.v); }

// Offsets in the processor image.
namespace off {
constexpr size_t kCandidateCount = 0x7c;       // u8, at most 0x80
constexpr size_t kCandidates = 0x5b0;          // 0x80 records of 0x38 bytes (struct Candidate)
constexpr size_t kOcclusionAmounts = 0x9ab0;   // per candidate {movement, projectile} floats, 0x400 bytes
constexpr size_t kSelection = 0x9eb0;          // pointer to the HeroRangedTargetSelection config (user config +0xd0)
constexpr size_t kHeroPosition = 0x9ef0;       // Vec3
constexpr size_t kQueryCount = 0xa1f0;         // u8
constexpr size_t kQueries = 0xa1f4;            // records of 0x38 bytes (struct Query)
constexpr size_t kOccluders = 0xe5bc;          // 0x80 records of 0x34 bytes (struct Occluder)
constexpr size_t kOccluderCount = 0xffbc;      // u8
constexpr size_t kTargetMask = 0xa198;         // u32: the TargetData bits the current pick accepts
}  // namespace off

constexpr size_t kCandidateStride = 0x38;
constexpr size_t kQueryStride = 0x38;
constexpr size_t kOccluderStride = 0x34;

// Candidate record (0x5b0 + 0x38 i). The type mask +0x2a has one bit per pick type; 0x1106 / 0xc88 are the movement-like
// and projectile-like types the occlusion pass separates.
namespace cand {
constexpr size_t kHandle18 = 0x18, kHandle1c = 0x1c, kActorHandle = 0x24, kTypeMask = 0x2a, kFlags30 = 0x30;
}

struct ScoreOut;

// A TargetData component (ClassInfo 0xc24ffc0) as the candidate gathering reads it: the actor ([+0x10]), the TargetData bits ([+0x4c]), its own handle
// ([+0x1c]), whether it has a body ([+0x178] nonzero) and whether 0x36a8ae0 (some bit in its visibility byte array) says it is valid.
struct TargetDataView {
  uint64_t actor;
  uint32_t flags;
  uint32_t handle;
  bool hasBody;
  bool valid;
};
struct ActorFront {  // [actor] is a transform pointer; present = it is nonzero
  bool present;
  float x, y, z, scale;
};
struct PoseEntry {  // the 12 bytes 0x2ce9b60 gives for table entry 40
  uint64_t a;
  uint32_t b;
};
struct MeleeBits {
  bool a, b;  // 0xafda10 ([+0x80] <= 1 and byte [+0x84]), 0xafda30 (byte [+0x85])
};

// The four floats at 0x99e78f0..0x99e78fc (the view cone limits 0x10e1f90 copies into the record).
struct ViewConeGlobals {
  float f[4];
};

// The executable's mutable globals the pick code reads (the host owns them: they are debug / tuning switches, no game state). Initial values
// are the image's.
struct PickGlobals {
  ViewConeGlobals viewCone{{-0.95f, 0.95f, -0.95f, 0.95f}};  // 0x99e78f0 (low / high of the view cone's two axes)
  uint8_t aimViewBlend = 1;        // 0x99e7970: the blended aim-view score (ScoreAimView)
  uint32_t overrideType = 1;       // 0x99e7974: the pick type the two mode overrides apply to
  int32_t overrideModeA = 0;       // 0xb223088: replaces the pick mode +0xd7f8 + 4 type of that type when nonzero
  int32_t overrideModeB = 0;       // 0xb22308c: replaces +0xd82c + 4 type
  uint8_t stickTurnEnabled = 0;    // 0xb222651: the class flag of the stick turn 0x10d9780 (0 in the image)
  float reachGate = 0.1f;          // 0x99e7900: the collider slot's +0x55c is compared with it by stage 5
  uint32_t holdGate = 0;           // 0xae9ac90: a counter stage 1b tests above zero (0 in the image)
};

// The score callbacks as the pick records hold them: their addresses in the executable image (the first word of a pick record). The
// port stores these same values so that records compare byte for byte with the original's.
namespace callback {
constexpr uint64_t kGeneral = 0x1410e0190, kAimMode = 0x1410e0c40, kAimView = 0x1410dfbc0;
}

// Every MSM2 call the ported functions make. Handles are the 4-byte values in the image (generation << 20 | index);
// actors and components are opaque nonzero ids, 0 for none.
struct Engine {
  virtual ~Engine() = default;
  // A call the user of the port did not answer (an oracle stubs only the calls its function makes).
  [[noreturn]] static void Unanswered() { std::abort(); }
  virtual uint64_t ActorFromHandle(uint32_t /*handle*/) { Unanswered(); }                  // 0x28a8970
  virtual uint64_t ComponentFromHandle(uint32_t /*handle*/) { Unanswered(); }              // 0x29bd7b0
  virtual bool ComponentFlags(uint64_t /*component*/, uint32_t /*mask*/) { Unanswered(); }     // 0xf6cb90: [component + 0x98] & mask
  virtual Vec3 ActorPosition(uint64_t /*actor*/) { Unanswered(); }                         // 0x378800: [[actor] + 0x30]
  virtual float ComponentRadius(uint64_t /*component*/) { Unanswered(); }                  // [component + 0x78]
  // The actor's component of a class (0x29bea20 / 0x29bd860, by the ClassInfo RVA): 0 without.
  virtual uint64_t FindComponent(uint64_t /*actor*/, uint32_t /*classInfo*/) { Unanswered(); }
  virtual bool InvestigateGate(uint64_t /*component*/) { Unanswered(); }            // 0x6e82d0(component, 0)
  virtual bool RangedModifierEnabled(uint64_t /*component*/) { Unanswered(); }      // [[[component+8] & ~1] +0x10] +0x18
  virtual bool HitReactAccepts(uint64_t /*component*/) { Unanswered(); }            // 0x69a2d0
  virtual uint64_t ActorAttached(uint64_t /*actor*/) { Unanswered(); }              // 0x2dbbde0: the actor it is attached to
  virtual uint32_t ActorHandle(uint64_t /*actor*/) { Unanswered(); }                // (u16 [+8] & 0x7ff) << 20 | [+0xc] & 0xfffff
  virtual uint32_t ComponentWord1c(uint64_t /*component*/) { Unanswered(); }        // [component + 0x1c]
  virtual int32_t SlotAllocate(uint8_t* /*allocator*/) { Unanswered(); }            // 0x312af80(collider + 0x2bac0): a free slot or < 0
  virtual uint8_t* HandleMapInsert(uint8_t* /*map*/, uint32_t /*key*/) { Unanswered(); }  // 0x3093350: the new value slot or null
  // The handle map (0x3093b20): the value slot of `key` in the map at `map`, null when absent. Values are bytes (indices).
  virtual const uint8_t* HandleMapFind(const uint8_t* /*map*/, uint32_t /*key*/) { Unanswered(); }
  // A pick's score callback, the function pointer in the pick record's first word (0x10e0190, 0x10e0c40, ...): sets out.score
  // and may set out.flags bit 0. The default runs the ported callback of that address (RunScoreCallback); a test may override it.
  virtual void Score(uint64_t callback, uint8_t* processor, ScoreOut* out, const uint8_t* query, uint8_t* record);
  virtual const PickGlobals& Globals() { Unanswered(); }
  virtual uint32_t ComponentFlagWords(uint64_t /*component*/) { Unanswered(); }  // [component + 0x10c] | [component + 0x108]
  virtual Vec3 ActorBonePosition(uint64_t /*actor*/, int32_t /*joint*/) { Unanswered(); }  // 0x36b0b70(out, actor, joint): the world position of a bone
  // 0x14144e4f0(out, object, base, angle, 1, 0, 0): the stick direction `angle` radians off `base` (the hero's stick source, [processor + 0x10] is `object`).
  virtual Vec3 StickAtAngle(uint64_t /*object*/, float /*base*/, float /*angle*/) { Unanswered(); }
  // ---- candidate gathering (0x10d8de0, 0x10e72b0)
  virtual TargetDataView TargetDataOf(uint64_t /*component*/) { Unanswered(); }              // the TargetData component's fields, see TargetDataView
  virtual bool AwarenessVisible(uint64_t /*manager*/, uint64_t /*awareness*/) { Unanswered(); }  // 0xa3a0c0(manager, AwarenessTargetability, 0)
  virtual ActorFront ActorFrontOf(uint64_t /*actor*/) { Unanswered(); }                      // the actor's transform ([actor]): +0x20 .. +0x28 and the scale +0x78
  virtual const uint8_t* ActorTransform(uint64_t /*actor*/) { Unanswered(); }              // [actor]: the transform (3x4 matrix at +0, local point at +0x40), null without
  virtual bool ActorCarried(uint64_t /*actor*/) { Unanswered(); }                            // [actor]: byte +0x5f == 2, or == 0 with bit 21 of u32 [[actor]+0x80]+0x40
  virtual bool ActorFlagged(uint64_t /*actor*/) { Unanswered(); }                            // 0x28a6d00: the actor's id in the table at 0x14c0b50e0
  virtual bool SkinFlagged(uint64_t /*skin*/) { Unanswered(); }                              // 0x3662010: a SkinManager's body resolves to such an id
  virtual uint32_t ComponentWord(uint64_t /*component*/, uint32_t /*offset*/) { Unanswered(); }  // the u32 at component + offset (WAMTarget +0x54, +0x114)
  virtual bool HealthVf50(uint64_t /*health*/) { Unanswered(); }                             // Health vtable slot 0x50
  virtual MeleeBits MeleeBitsOf(uint64_t /*melee*/) { Unanswered(); }                        // MeleeInteractable 0xafda10 / 0xafda30
  // 0x36ac620(handle, &count): the result entries (8 bytes each, the first four a TargetData handle) of the halo query `handle`.
  virtual const uint8_t* HaloQueryResults(uint32_t /*handle*/, int32_t* /*count*/) { Unanswered(); }
  virtual uint32_t AimTargetHandle() { Unanswered(); }                                        // 0x1047d40: *[aim manager]'s target handle
  virtual const uint8_t* AimTargetList(int64_t* /*count*/) { Unanswered(); }                // 0x1047e00: entries of 8 bytes {actor handle, u8}
  virtual void HandleMapRemove(uint8_t* /*map*/, uint32_t /*key*/) { Unanswered(); }          // 0x30959d0
  virtual void HandleMapSetValue(uint8_t* /*map*/, uint32_t /*key*/, uint8_t /*value*/) { Unanswered(); }  // 0x3096a20: no effect without the key
  // ---- hero gather (0x10d99a0): the HeroPointerCache at processor +0x48 is read as raw memory (its fields are the opaque ids below)
  virtual const uint8_t* UserConfigOf(uint64_t /*source*/) { Unanswered(); }          // 0x107df10([cache+0x80]): the user config object (selection at +0xd0), null for none
  virtual const uint8_t* DefaultUserConfig() { Unanswered(); }                        // the image's 0xb222660 (the config when there is no source)
  virtual uint64_t CurrentState(uint64_t /*transition*/) { Unanswered(); }            // 0x3674340([HeroTransitionManager+0x50]): the hero's current state, 0 for none
  virtual uint64_t AimSet(uint64_t /*aim*/) { Unanswered(); }                         // 0x1045390: the aim manager's data set (a pointer; +0xd0 / +0xe8 are read)
  virtual uint64_t AimCurrent(uint64_t /*aim*/) { Unanswered(); }                     // 0x1047c70: a pointer into the aim data set, stored at processor +0x9fd0
  virtual uint64_t AimActor(uint64_t /*aim*/) { Unanswered(); }                       // 0x1048650(aim, 0): an actor or 0
  virtual uint64_t AbilityLockOf(uint64_t /*transition*/) { Unanswered(); }           // 0x1137b90: [[transition+0x658]+0x60], the hero's HeroAbilityLock
  virtual uint32_t HeroQueryCount(uint64_t /*queries*/) { Unanswered(); }             // 0x1069280([cache+0x78])
  virtual bool AbilityLocked(uint64_t /*lock*/, uint32_t /*id*/) { Unanswered(); }    // HeroAbilityLock vf14 0x33cf2b0: the ability (enum 0x41032d7a) is locked
  virtual bool MacroBits(uint64_t /*macro*/, uint32_t /*mask*/) { Unanswered(); }     // vf 0x60 of the HeroMacroState (+0xa8)
  virtual bool CameraFlag(uint64_t /*camera*/) { Unanswered(); }                      // 0x105e100(HeroCameraManager, 0)
  virtual float CameraFloat(uint64_t /*camera*/) { Unanswered(); }                    // vf 0xb8
  virtual const uint8_t* CameraMatrix(uint64_t /*camera*/) { Unanswered(); }          // vf 0x80: 0x40 bytes, the rows of the camera's frame
  virtual uint32_t CameraId(uint64_t /*camera*/) { Unanswered(); }                    // vf 0xf0
  virtual const uint8_t* CameraObject(uint32_t /*id*/) { Unanswered(); }              // 0x2c97530(0x14c0b50e0, id): the camera object processor +0x9eb8 points to
  virtual bool StateIsA(uint64_t /*state*/, uint32_t /*classInfo*/) { Unanswered(); } // ClassInfo_IsA(state->vf 0x48, class)
  virtual float StateTime(uint64_t /*state*/) { Unanswered(); }                       // 0x3673d70
  virtual double GameClock() { Unanswered(); }                                        // the global double at 0x14c10e6e0
  virtual const uint8_t* DefaultTransform() { Unanswered(); }                         // 0x40 bytes at 0x14a019980: the transform used for an actor without one
  virtual uint32_t InputProbe(uint64_t /*input*/, bool /*second*/) { Unanswered(); }  // 0xf27050([cache+0x1a8], out, second): a handle or 0
  virtual float MoverVelocity(uint64_t /*mover*/, Vec3* /*out*/) { Unanswered(); }    // HeroMoverManager vf 0xd8(out, 0.13333, true, false): the vector and its speed
  virtual bool TransitionFlag(uint64_t /*transition*/) { Unanswered(); }              // 0x11389b0: bit 2 of byte +0x7ff
  virtual bool IgnoreViewCollision() { Unanswered(); }                                // 0x160d3e0(0x1499eeec0)
  virtual bool ActorActive(uint64_t /*actor*/) { Unanswered(); }                      // 0x3362cb0(actor, 0)
  virtual bool GameManagerFlag() { Unanswered(); }                                    // vf 0xa8 of the object at 0x14c241380 (false when that global is null)
  // ---- the move stick (0x10e3bd0)
  // 0x144e060(out, actor, &magnitude, &angle, 1, 0, 0.1, null, 0x4453c00, 0x73420c96, 1, flag, 0): the stick as a world direction for the hero, its magnitude and angle
  // written through the pointers. `flag` is the camera-relative switch (+0x9fd8 bit 5).
  virtual Vec3 StickWorldDirection(uint64_t /*actor*/, float* /*magnitude*/, float* /*angle*/, bool /*flag*/) { Unanswered(); }
  virtual double ButtonHoldTime(uint64_t /*buttonCache*/, uint32_t /*hash*/) { Unanswered(); }  // 0x1056340: seconds since the button of that name was pressed (0 when not held)
  virtual float UnscaledClock() { Unanswered(); }                                         // 0x34588b0
  virtual double ClockB() { Unanswered(); }                                               // the global double at 0x14c10e6f8
  virtual double ActorClock(uint64_t /*actor*/) { Unanswered(); }                         // 0x28a5340: the actor's own clock
  // ---- the view (0x10e5140)
  virtual float NamedFloat(uint64_t /*holder*/, uint32_t /*hash*/) { Unanswered(); }  // 0x348a6b0's two lookups (0x1429e1050 / 0x1429de7d0) in [[holder + 0x50]]: the value of that name, 0 without
  // ---- stage 5 (0x10e6730 / 0x10e8cf0)
  virtual void TargetingTick(uint64_t /*object*/) { Unanswered(); }                        // 0x115c120(object, 0), then vf 0x210 of what it returns (when nonzero)
  virtual bool ComponentReadyA(uint64_t /*component*/, uint32_t /*count*/) { Unanswered(); }  // 0xc37c20
  virtual bool ComponentActive(uint64_t /*component*/, bool /*flag*/) { Unanswered(); }    // 0xc370a0(component, flag) != 0
  virtual bool ComponentReadyB(uint64_t /*component*/, uint32_t /*count*/) { Unanswered(); }  // 0xafe070
  virtual bool ComponentReach(uint64_t /*component*/, const Vec3& /*from*/, float /*radius*/) { Unanswered(); }  // 0x160b270(component, &from, radius)
  virtual bool JointValid(uint64_t /*targetData*/, uint32_t /*index*/) { Unanswered(); }   // 0x36a8b30
  virtual uint64_t LocationOf(uint64_t /*body*/, uint32_t /*index*/) { Unanswered(); }     // [0x3964480(body, index) + 8]: the location object (vf 8 is its kind)
  virtual uint64_t ComponentQword(uint64_t /*component*/, uint32_t /*offset*/) { Unanswered(); }  // the u64 at component + offset
  virtual const uint8_t* ComponentData(uint64_t /*component*/, uint32_t /*offset*/) { Unanswered(); }  // component + offset (0xd0 bytes are copied from it)
  virtual uint32_t LocationKind(uint64_t /*location*/) { Unanswered(); }                   // vf 8: the hash of the location's kind
  virtual int32_t JointOfSlot(uint64_t /*targetData*/, int32_t /*slot*/) { Unanswered(); } // 0x36a8880
  virtual const uint8_t* JointRecord(uint64_t /*targetData*/, uint8_t /*index*/) { Unanswered(); }  // 0x36a8730(targetData, index, 1): the joint record or null
  virtual const uint8_t* JointMatrix(const uint8_t* /*transform*/, uint32_t /*joint*/) { Unanswered(); }  // 0x2b15fe0: 0x40 bytes
  // ---- the collider's direct checks (0x10d4340, 0x10d6a70)
  // *Coll_IssueSweep 0x2c00900([0x149f57530], &out, request, &from, &to, radius, 2, name): the handle of the sweep job between the two points.
  virtual uint32_t IssueSweep(uint64_t /*request*/, const Vec3& /*from*/, const Vec3& /*to*/, float /*radius*/) { Unanswered(); }
  virtual uint64_t CollResult(const uint8_t* /*check*/) { Unanswered(); }              // Coll_GetResult 0x2beea10(check): the result of the job whose handle is the check's first word, 0 without
  virtual uint64_t CollHitActor(uint64_t /*result*/, uint32_t /*hit*/) { Unanswered(); }  // 0x2bf1720(result, hit): the actor the hit is on, 0 for none
  virtual Vec3 CollHitPosition(uint64_t /*result*/, uint32_t /*hit*/) { Unanswered(); }   // CollResult_HitPosition 0x2bf1a40(result, hit)
  // ---- the collider's issue passes (0x10d2f80, 0x10d3d60). A request is the pass's CollRequest object: (its place in the pass's construction order) << 8 | its preset.
  // *Coll_IssueRay 0x2c006d0([0x149f57530], &out, request, &from, &to, 0, 2, name): the handle of the ray job.
  virtual uint32_t IssueRay(uint64_t /*request*/, const Vec3& /*from*/, const Vec3& /*to*/) { Unanswered(); }
  virtual bool RequestIgnores(uint64_t /*request*/, uint32_t /*entity*/) { Unanswered(); }  // 0x2bd7240
  virtual void RequestIgnore(uint64_t /*request*/, uint32_t /*entity*/) { Unanswered(); }   // 0x2bd6dd0
  virtual void RequestUnignore(uint64_t /*request*/, uint32_t /*entity*/) { Unanswered(); } // 0x2bd7490
  virtual uint32_t ActorEntityId(uint64_t /*actor*/) { Unanswered(); }                      // [actor + 0x14]
  virtual int32_t JointOfKind(uint64_t /*targetData*/, int32_t /*kind*/) { Unanswered(); }  // 0x36a8830
  virtual Vec3 JointPosition(const uint8_t* /*record*/) { Unanswered(); }                   // *0x5b4cf0(record, out): a joint record's world position
  virtual bool QueueVisibility(const uint8_t* /*view*/, const uint8_t* /*transform*/) { Unanswered(); }  // 0x2c86430(camera object + 0x1c78, transform): the count was asked for
  // ---- the collider's cached frame (0x10d7950)
  virtual const uint8_t* MoverConfigOf(uint64_t /*source*/) { Unanswered(); }   // 0x107dbf0([cache+0x80]): [[source +0x48] +0x3c0], the hero's HeroMoverConfig (DefaultBodySize at +0x60)
  // [cache+0x140]: its vf 0x58 (0xf2ad20: the hero's transform, or the aim manager's override actor's, moved in three modes), then the 0x40 bytes at +0x2dcc.
  virtual const uint8_t* SwingFrame(uint64_t /*object*/) { Unanswered(); }
  virtual uint64_t ResolveEntity(uint64_t /*handle*/) { Unanswered(); }          // EntityHandle_Resolve 0x34d2d20 of the 8-byte handle
  virtual const uint8_t* PerchPoint(uint64_t /*object*/) { Unanswered(); }       // 0x11486a0([cache+0x258]): a record (+0x5c a point) or null
  // ---- the collider's resolver (0x10d26e0, 0x10d6bd0)
  virtual uint32_t FrameCounter() { Unanswered(); }                                        // the global u32 at 0x14c10e6f4
  virtual int32_t CollHitCount(uint64_t /*result*/) { Unanswered(); }                      // 0x2bf18b0
  virtual bool JointLive(uint64_t /*targetData*/, uint32_t /*joint*/) { Unanswered(); }    // 0x36a8c30
  // 0x2c847c0(camera object + 0x1c78, out, transform, 0): the camera's count of the actor's visible samples (out +0x10) of its samples (out +0x14); false without an answer.
  virtual bool VisibleSamples(const uint8_t* /*view*/, const uint8_t* /*transform*/, uint32_t* /*visible*/, uint32_t* /*total*/) { Unanswered(); }
  // ---- the pipeline driver (0x10e5a40)
  virtual void ReleaseTarget(uint64_t /*actor*/) { Unanswered(); }                        // 0xa96b90(actor, 6): the pipeline lets go of the suggested target
  virtual uint32_t AimSlotHandle(uint64_t /*aim*/, int32_t /*slot*/) { Unanswered(); }    // *0x1048510(aim, out, slot, 0): the actor handle in the aim manager's slot
  virtual PoseEntry TableEntry40() { Unanswered(); }                                  // 0x2ce9b60(0x14c0bd340, out, 40): 12 bytes
  // ---- the aim manager's update (0x1049290) and its pick (0x10481a0)
  virtual bool EnviroListsActor(uint64_t /*component*/, uint64_t /*actor*/) { Unanswered(); }  // 0xc378c0: the EnviroInteractBase lists the actor among its participants
  virtual void FinisherUpdate(uint64_t /*object*/) { Unanswered(); }                    // 0x10fc750([cache+0x1a0])
  virtual void AimSlotsUpdate(uint8_t* /*aim*/, float /*dt*/) { Unanswered(); }          // 0x104eaa0: the aim manager's own targets (the slots at +0xba88)
  virtual bool AimSlowStartAllowed(uint8_t* /*aim*/) { Unanswered(); }                   // 0x1047340
  virtual void AimSlowEnd(uint8_t* /*aim*/) { Unanswered(); }                            // 0x104b360
  virtual void AimSlowBegin(uint8_t* /*aim*/, bool /*now*/) { Unanswered(); }            // 0x104b180(aim, now)
  virtual void AimTailA(uint8_t* /*aim*/) { Unanswered(); }                              // 0x104e400
  virtual void AimTailB(uint8_t* /*aim*/) { Unanswered(); }                              // 0x104d250
  virtual void AimTailC(uint8_t* /*aim*/, float /*dt*/) { Unanswered(); }                // 0x104b8f0(aim, dt): the update's tail call
  virtual float AimTimeScale() { Unanswered(); }                                         // the float at 0x149f97430 (the slow motion's time scale)
  virtual double RealFrameDt() { Unanswered(); }                                         // the double at 0x14c10e6e8
};

// What a score callback writes through its float* argument: the score and (in the byte after it) a flag, bit 0.
struct ScoreOut {
  float score;
  uint8_t flags;
};

// Dynamic array of the native config layout (0x3098730): the u64 at the array is a pointer, or, when negative, a 32-bit offset
// from the array object itself.
inline const uint8_t* DynArrayData(const uint8_t* array) {
  const int64_t v = rd<int64_t>(array, 0);
  return v >= 0 ? reinterpret_cast<const uint8_t*>(v) : array + int32_t(v);
}

// Pick record fields (the record 0x10e1020 / 0x10e11a0 take: a stack object of 0x10da470 and the setups): +0x00 score
// callback, +0x1c actor handle of the hero's own target, +0x20 its sub-location (-1 any), +0x28 the PerActionData entry
// (0x10e11a0), +0x78 pick type, +0x7b stick instance-type index.
namespace rec {
constexpr size_t kCallback = 0x00, kOwnHandle = 0x1c, kOwnSub = 0x20, kPerAction = 0x28, kType = 0x78, kInstanceType = 0x7b;
}

// 0x10e3380: the camera's projection (4x4 at +0x100) of a point: x, y, z divided by w, and w.
Vec4 Project(const uint8_t* camera, const Vec3& point);

// 0x10d2f20: the collider slot (0x568 bytes at +0x58) of target `handle`: from `index`, or from the handle map at +0x2b590 when
// it is -1; null when the slot's handle (+0x64) is another one or the map has none.
const uint8_t* ColliderSlot(const uint8_t* collider, uint32_t handle, int32_t index, Engine& engine);

// 0x10e11a0: finds the PerActionData entry (selection +0x4c8, 0x20 bytes each, Actions at +8) whose Actions has the record's pick
// type, stores it in record +0x28 (0 without) and, with `adoptStickType`, takes its null-stick (+0x10, enabled +0xd) or stick
// (+0x14 / +0x18) instance-type index for record +0x7b when it is below the instance-type count (+0x4c0).
void FindPerAction(const uint8_t* processor, uint8_t* record, bool adoptStickType);

// 0x10e1020: runs the record's score callback over the query list (+0xa1f4, +0xa1f0 entries) and writes the best entry's
// {handle, candidate index, sub-location} into out[3] (handle 0 when the winning score set the callback's flag bit).
void BestPick(uint8_t* processor, uint8_t* record, uint8_t* out, Engine& engine);

// Pick record fields the score callbacks read, beyond those above (all in the record 0x10da470 builds on its stack): +0x08 / +0x0c
// the forced target handle and sub-location, +0x30 pointer to the occlusion thresholds ({+8 relax, +0xc reject}), +0x38 hero point,
// +0x44 aim point, +0x50 / +0x5c line directions, +0x64, +0x7c / +0x80 aim yaw / pitch, +0x84 / +0x88 angle limits, +0x8c .. +0xb0
// distance limits, +0xb8 the stick confidence, +0xbd occlusion kind, +0xd8 / +0xd9 flag bytes.

// The candidate score 0x10e0190 (the general scorer of the move-stick picks): the score (or one of the processor's constants
// +0x10010 .. +0x1003c for a rejected candidate) into out->score, out->flags bit 0 set for a candidate beyond the soft limits.
void ScoreGeneral(uint8_t* processor, ScoreOut* out, const uint8_t* query, const uint8_t* record);
// 0x10e0c40: the aim-mode callback: the view-cone and pitch limits (+0xe578 / +0xe588), then ScoreGeneral.
void ScoreAimMode(uint8_t* processor, ScoreOut* out, const uint8_t* query, const uint8_t* record);
// 0x10dfbc0: the aim-view callback (installed by SetupAimView): the candidate's view-cone test, then ViewLine (which rewrites the record's
// view line +0x38 .. +0x64), the angle and distance against the view line and the blended score. `blendMode` is the byte at 0x99e7970.
void ScoreAimView(uint8_t* processor, ScoreOut* out, const uint8_t* query, uint8_t* record, bool blendMode);
// Runs the ported callback `callback` (rt::callback::k*) of a pick record: false (nothing run) for an address that is not ported yet.
bool RunScoreCallback(uint64_t callback, uint8_t* processor, ScoreOut* out, const uint8_t* query, uint8_t* record, const PickGlobals& globals);

// 0x10d2330: the collider slot of a target (0x568 bytes at collider +0x58): the one at `slot` when its handle (+0x64 of the slot offset) matches,
// else the one the handle map (+0x2b590) knows, else a newly allocated one (zeroed, handle, TargetData's +0x1c, 1.0 at +0xac, the attached
// actor's handle at +0x5b8, bit 0 / 1 of +0x5bc: TurretBot / the attached actor's MultiTurretBot, entered in the map). Stamps the slot with the
// collider's frame (+0x2b54c) and ORs `flags` into +0x5c. Returns the index or 0xffffffff.
uint64_t OpenColliderSlot(uint8_t* collider, uint32_t handle, uint32_t flags, int32_t slot, Engine& engine);
// 0x10e38c0: stage 6: for every candidate the collider request flags from its valid pick types (+0x21b0) and TargetData bits, opened through
// OpenColliderSlot; the slot index (low 16 bits) goes to the candidate's +0x28.
void RequestColliderSlots(uint8_t* processor, uint8_t* collider, Engine& engine);
// 0x10d7950: the collider's cached frame for this update: +0x2b458 the hero's transform, +0x2b498 the swing collider's frame (Engine::SwingFrame) with its position moved by
// the mover's offset (unless macro bit 0x4000), +0x2b4d8 the camera's matrix, +0x2b518 the hero's forward (macro bit 0x10000) or mover +0x60c, +0x2b524 the lean direction,
// +0x2b530 the perch point, +0x2b544 the default sweep radius (HeroMoverConfig DefaultBodySize.BodyRadius x 0.75) and the flags +0x2b548 (bit 0 a perch point, 1 / 2 / 3 from
// the held entity of macro bits 0x180000, 4 macro bit 0x40000, 5 the wall mode, 6 the lean).
void UpdateColliderFrame(uint8_t* collider, Engine& engine);
// 0x10d4340 HeroRangedTargetCollider::IssueDirectPath(request, entry, check, flags, radius, startUp, endUp): the sweep of one direct check (0x20 bytes: +0 the job's handle,
// +4 / +0x10 its two points, +0x1c bit 0 pending, +0x1d the result) from the hero's side to the slot's target, issued through Engine::IssueSweep. The collider's cached frame
// (0x10d7950 fills it) is read: +0x2b4a8 the up axis and +0x2b4c8 the position of the swing collider's matrix, +0x2b524 the camera's forward, +0x2b544 the default radius,
// +0x2b548 bit 6 "lean toward the target along the camera"; the slot's target transform copy (+0x14: position +0x44) and scale (+0x54). The uint argument is not read.
void IssueDirectPath(const uint8_t* collider, uint64_t request, const uint8_t* slot, uint8_t* check, float radius, float startUp, float endUp, Engine& engine);
// 0x10d2f80 (the collider's first issue pass) for slots whose request bits (slot +4) have none of 0x100 .. 0x1000 and 0x4000: every slot stamped with this frame (+0 against collider
// +0x2b54c) whose target resolves gets its target's transform (+0x14); bits 1 / 2 / 4 / 8: one IssueDirectPath each into the checks at +0x78 / +0x98 / +0xb8 / +0xd8, from 0.6 /
// 1.2 / 1.7 / 2.2 m up the swing collider's axis with an elevation-dependent add (0 .. 0.5 m: on the start for a target below the hero at +0x2b488, on the end for one above), the
// radius the collider's default, on the pass's first CollRequest (preset 3 of 0x2bcdee0 with the collider's filter and actor); bit 0x10: the check +0xf8, radius and start 0.2 m,
// on the second request (preset 1); bit 0x20: the line check +0x118, a ray on the fourth request (preset 10). The bits 0x40, 0x80, 0x2000, 0x8000 are the second pass's. 0x100 .. 0x1000 and 0x4000 (other
// requesters' checks, and the target-agnostic sweeps after the loop that 0x100 / 0x4000 / 0xa00 start) are NotPorted.
constexpr uint64_t kDirectPathRequest = 0x003, kLowPathRequest = 0x101, kDirectLineRequest = 0x30a;
void IssueDirectPaths(uint8_t* collider, Engine& engine);
// 0x10d3d60 (the second issue pass) for request bits 0x2000 and 0x8000: the ray from the camera's position (+0x2b508) to the target's head joint into the line check +0x58 on
// the pass's second request (preset 10), and the camera's visibility count of the target asked for (pending bit of +0x558). A turret slot (+0x564) takes its actor and the actor
// it is attached to out of both requests for its checks. Bits 0x40 / 0x80 (the joint groups, 0x10d46a0) are NotPorted.
constexpr uint64_t kJointRequest = 0x001, kCameraLineRequest = 0x10a;
void IssueCameraChecks(uint8_t* collider, Engine& engine);
// 0x10d26e0 (HeroRangedTargetColliderResolver's batch): stamps the collider with the frame counter (+0x2b54c), resolves the target-agnostic checks (+0x2b550 .. +0x2b580)
// and every used slot (the allocator's bitmap at +0x2bad0, last index +0x2bae0): the request flags move from +4 to +8, the result bytes and masks are zeroed, and with the
// slot's target alive each pending check gives its result (+0x75 / +0x135 the line checks, +0x95 .. +0x115 the direct checks through ResolveDirectCheck, +0x140 / +0x250 the
// joint groups, +0x525, +0x533, +0x53b, +0x547, +0x555, the visible fraction +0x55c), then the pending bits clear. The group of +0x358 (0x10d7000) is NotPorted.
void ResolveColliderSlots(uint8_t* collider, Engine& engine);
// 0x10d6bd0(collider, slot, group): a joint group (+0 bit 0 pending, +1 the count, +8 the mask, +0x10 + 8 i {joint, job handle}): the mask gets the bit of each live joint
// (0x36a8c30 of the slot's TargetData, +0x10) whose job has no result or hit the slot's target first.
void ResolveJointGroup(const uint8_t* slot, uint8_t* group, Engine& engine);
// 0x10d6a70(collider, slot, check): the direct check's result byte +0x1d is set when its job has no result, when the first hit is on the slot's target (+0xc its handle) or
// lies beyond the target along the check's line; returns the last of the three tests.
bool ResolveDirectCheck(const uint8_t* slot, uint8_t* check, Engine& engine);

// 0x10dd420: the pick types (one bit per HeroRangedTargetAction, 0x1fdf for most) a target qualifies for from its TargetData bits
// (+0x4c, `flags`); `candidate` (the candidate record, or null for a target not yet a candidate: then its components are looked up
// on `actor`) supplies the component handles +4 (InvestigateStimulus) and +0x14 (RangedTargetModifier). 0 when none.
uint32_t CandidateTypes(const uint8_t* processor, const uint8_t* candidate, uint32_t flags, uint64_t actor, Engine& engine);

// 0x10dd170: the angle confidence of a stick direction against a reference direction (both flattened to XZ): the angle between them
// in degrees picks the neighbouring AngleConfidenceRegions (selection +0xf0, count +0xf8, 0x10 bytes: angle +8, confidence +0xc),
// whose confidences are interpolated (1 without regions), and the result is blended toward 1 by the stick magnitude
// (processor +0x9f14 * 1.1111112, clamped).
float AngleConfidence(const uint8_t* processor, const Vec3& stick, const Vec3& reference);
// 0x10dd840: the inner and outer angles for that angle, interpolated from the AngleRegions (selection +0xe0, count +0xe8, 0x18
// bytes: inner +8, outer +0xc, relative angle +0x10); (0, 45) without regions.
void AngleRegionAt(const uint8_t* processor, const Vec3& stick, const Vec3& reference, float* inner, float* outer);

// The pick setups: each fills a pick record (the object 0x10e1020 / the score callbacks read: ScoreGeneral as callback id, the pick
// type, the aim direction and its facing, the hero point, the range limits of the type from processor +0xa0f8 / +0xa160, the
// PerActionData entry and the instance type, the yaw / pitch, the confidence and region angles) and returns whether the type has a
// direction to pick along. Direction sources and the flag bits differ: 0x10e2110 (kind 3: the stick, processor +0xa034),
// 0x10e24e0 (kind 6: a given direction, flag bit 0x10), 0x10e28a0 (kind 0: the latched stick +0xa1e4, none when zero) and 0x10e2c10
// (kind 0x100: a given direction, none when zero). The record carries callback::kGeneral.
bool SetupStick(uint8_t* processor, uint8_t* record, uint16_t type, bool flag);
bool SetupDirected(uint8_t* processor, uint8_t* record, uint16_t type, const Vec3& direction, bool flag);
bool SetupLatchedStick(uint8_t* processor, uint8_t* record, uint16_t type, bool flag);
bool SetupDirectedNarrow(uint8_t* processor, uint8_t* record, uint16_t type, const Vec3& direction, bool extraAngle);

// 0x10e34c0: the aim view line of a query point for the aim-mode callback 0x10dfbc0: the point rotated into the hero's frame
// (quaternion +0x9f40) and projected on the view plane (+0xa074 .. +0xa098) gives the record's view origin / direction (+0x38 .. +0x64).
// `force` keeps a point behind the view. False when the point is not in front of the view.
bool ViewLine(uint8_t* processor, const uint8_t* query, uint8_t* record, bool force);

// 0x10e1f90: the pick setup of the aim-view callback (kind 1): limits of the type, view cone, hero point, stick-dependent weight.
bool SetupAimView(uint8_t* processor, uint8_t* record, uint16_t type, const ViewConeGlobals& globals);

// 0x10e2f40: the setup toward a target (kind 5): the record's direction is the unit vector from the hero position (+0x9ef0) to the position of the
// actor of the handle at processor +0x9fa0 + 4 * handleSlot (0x28a8970 / 0x378800), its forced target (+8) that actor's handle, both
// angle limits 180 degrees and confidence 1. False (record untouched) when the handle has no actor.
bool SetupTowardTarget(uint8_t* processor, uint8_t* record, uint16_t type, uint8_t handleSlot, Engine& engine);

// 0x10d8bf0: the pick of one type by the setup of `kind` (the pick mode: 1 / 2 stick, 3 none, 4 toward the target handle +0x9fa4, 5 / 7 the
// given `direction`, 6 the direction then the stick direction +0xa040 when the first found nothing), then BestPick into out[3]. The
// record's flag bit 0 becomes `flagByte`'s. Returns 1 when the setup of kind 1, 2, 5, 6 or 7 said yes, else 0 (kind 4 picks too but returns 0).
uint8_t PickBySetup(uint8_t* processor, uint16_t type, uint32_t kind, const Vec3* direction, uint8_t* record, uint8_t flagByte,
                    uint8_t* out, Engine& engine);

// 0x10da470: the pick of one type (the stage 9 call): gated by 1 << type & u16 +0xa194; the pick modes +0xd7f8 / +0xd82c (+4 type; globals may override),
// the stick-held state (+0x9fe0 / +0xa064 / +0x9fec), the narrow stick picks (+0xa028 / +0xa04c) and PickBySetup over the pick directions +0xa040 /
// +0xa058, then, for `mode` 1, the aim-view pick (SetupAimView + BestPick) into a second record; the latched stick pick (+0xd860); and the better of
// the records and results is stored at +0xd898 + 0xe0 type and +0xe3f8 + 0xc type. `a` is the flag byte that goes into record bit 0, `b` the stage's
// gadget-vs-melee byte (both are 0 / 1 in the one caller). `mode` 2 (the aim-mode setup 0x10e1bd0) is not ported: NotPorted aborts.
void PickType(uint8_t* processor, uint16_t type, uint8_t a, uint8_t b, uint8_t mode, Engine& engine);
[[noreturn]] void NotPorted(const char* what);
// 0x10dce10: the traversal strike pick (type 2): the web strike's record and, when its pick is still alive (an actor and a component without the flag
// bits +0x108 / +0x10c 0x200000 unless 0x800000), its result.
void PickTraversalStrike(uint8_t* processor, Engine& engine);
// 0x10dc620: the takedown pick (type 6): SetupAimView + BestPick into +0xe440. (Aim mode 1 would use 0x10e1bd0: not ported.)
void PickTakedown(uint8_t* processor, Engine& engine);
// 0x10dc6d0: the thrown-object pick (type 4): the aim-mode scorer around the held target / previous / stick direction, record +0xdc18, result +0xe428
// (copied to the held target handle +0xe568 and joint +0xe56c).
void PickThrownObject(uint8_t* processor, Engine& engine);
// 0x10e4e90: stage 9: slides the result slots, clears the records and runs the picks of the types in the original's order. Aim modes 1 and 2 (the
// picks 0x10daec0 / 0x10dba30) are not ported: NotPorted.
void PickAll(uint8_t* processor, Engine& engine);

// 0x10d9780: the move stick turn: with the processor class flag `enabled` (the byte at 0xb222651, 0 in the image) and a nonzero
// MaxCameraPitchOnMoveStick (selection +0xc8), the stick direction `in` turns about the camera-relative axis by up to that many
// degrees, scaled by how far (45..90 deg) the stick is from the hero's facing; otherwise `in` unchanged.
Vec3 StickTurn(const uint8_t* processor, const Vec3& in, bool enabled);

// 0x10d8de0: adds or refreshes the candidates of one halo result list (`count` entries of 8 bytes whose first four are TargetData handles): drops the
// targets that are not valid, not visible to the awareness manager `awareness` (0 for none, 0xa3a0c0), behind the hero's ignore list (+0x9fa8 / +0x9fb0,
// flag bit 1 only), dead (Health) or without a candidate type; a known candidate (handle map +0x80) refreshes its type mask and MeleeInteractable handle, a
// new one (fewer than 0x80) is created with its component handles, type mask, screen data (+0x8ab0 + 0x20 i, 10000.0 and the offscreen value of the
// selection +0x110) and flags (+0x2e); both then get the "seen" bit and the 0x20 / 0x100 / 0x200 bits.
void AddCandidates(uint8_t* processor, uint64_t awareness, const uint8_t* entries, int32_t count, Engine& engine);
// 0x10e72b0: stage 2: clears the query count and the seen bits, adds the 8 halo queries' results (handles +0x58 .. +0x74), the aim target (aim mode 2) and
// the aim manager's target list, then drops every candidate not seen (swap with the last one, fixing the handle map and the per-candidate arrays).
void GatherCandidates(uint8_t* processor, Engine& engine);

// 0x10e7760: stage 7 (`dt` is the float argument the pipeline passes on): projects every query's point (+0x14) through the camera (processor +0x9eb8, matrix at
// +0x100) into the query's screen fields (+0x20 .. +0x30), and per candidate (when the next query is another candidate's) its world point (the actor's transform of its
// local point) and visibility: counts per pick type (+0xffc0), the candidate flags +0x2e (bit 2 on screen, 3, 4, 7, 11), the screen data +0x8ab0 + 0x20 i and the
// hero-relative weight accumulated into +0x8ac0 + 0x20 i. Null camera: nothing.
void ScreenStage(uint8_t* processor, float dt, Engine& engine);

// 0x10e43e0: stage 8: clears the 0x80 per-query bias records (+0xcbf8, 0x18 bytes each from +0xcc00) and adds to each query that an enabled PerActionData entry
// accepts the three floats of the selection's HeightData entry (selection +0x178, 0xf8 bytes; chosen by the hero's mode flags +0x9fd8 / +0x9fd9): the off-screen
// values, or the blended height and screen-band ramps, by the hero's elevation (+0x9f50). Reads the candidate's bias component (flag 0x8000).
void BiasStage(uint8_t* processor, Engine& engine);

// 0x10d99a0: stage 1: the hero's frame: decides whether the pipeline runs (+0x9fda bit 3: the hero has two or more halo queries and not all eight targeting
// buttons held), then the camera's matrix / quaternion / elevation / forward (+0x9f00 .. +0x9f5c), the hero's transform (+0x9ec0) and bounds (+0x9f64), the macro-state
// and button bits (+0x9fd8 .. +0x9fda), the mover's velocity and height, the aim manager's handles and the user config's selection (+0x9eb0).
void GatherHero(uint8_t* processor, Engine& engine);
// 0x10e3bd0: stage 3: the move stick: magnitude / angle -> hold timer (+0x9fe0) -> held direction (+0xa008), recent-press bits (+0xa064), the direction to the held target
// (+0xa04c), the turned directions (+0xa028 stick, +0xa034 hero forward, +0xa040 velocity) and the latched velocity direction (+0xa000 .. +0xa060).
void StickStage(uint8_t* processor, Engine& engine);
// 0x10e6730: stage 5 (with 0x10e8cf0): clears the rating tables (+0x22b0), then per candidate the pick types it is valid for (+0x21b0 and candidate +0x2c: the
// types the hero's mode accepts, filtered by the collider slot, the awareness components, the hero's mode flags, the candidate's TargetData bits and its ranged
// modifier), then per usable location of its body one query record (+0xa1f4, at most 0xc0) with the location's point, joint, types and score bias, and finally the
// bias component's rating table for candidates that got records. No collider (cache +0x130): nothing but the clears.
void QueryStage(uint8_t* processor, Engine& engine);
// 0x10e5140: stage 4: the camera view (see view.cpp): the tilted up vector (+0xa0e8), the screen-point look direction and its aim point (+0xa0b8 .. +0xa0cc), the hero-side
// points (+0xa0dc ..), the smoothed view basis (+0xa074 .. +0xa098) and the head clearance (+0xa0b4). Null camera (+0x9eb8): nothing.
void ViewStage(uint8_t* processor, Engine& engine);
// 0x30d4650: the closest approach of the segment p0 -> p1 to the line through `q` along `d`: writes the point and returns the parameter (clamped to 0 .. 1).
float ClosestOnSegment(Vec3* out, const Vec3& p0, const Vec3& p1, const Vec3& q, const Vec3& d);
// 0x55a600: the unit vector of `v` (robustly scaled) and its length; a vector without length comes back as it is with length 0.
Vec3 NormalizeLength(const Vec3& v, float* length);
// 0x10e80e0: stage 1b (`dt` is the pipeline's float): the pick types' range limits (+0xa0f8 .. +0xa190, from the selection config, or the processor's debug copies with
// +0xa1e0), their aim-mode widening, and the countdown timers (+0xfff8 .. +0x10008) with the bits they set in the word at +0xa194.
void LimitStage(uint8_t* processor, float dt, Engine& engine);
// 0x39c130: the world bounding sphere of an actor's transform block (null: (0, -1048576, 0, 0)).
Vec4 ActorBounds(const uint8_t* transform);

// The pipeline's stages as the driver calls them (processor, dt, engine): the real ones by default; a test may stub them.
using PipelineStage = void (*)(uint8_t*, float, Engine&);
struct PipelineStages {
  PipelineStage hero, limits, candidates, stick, view, query, requests, screen, biases, picks;
};
const PipelineStages& DefaultStages();
// 0x10e5a40: the per-frame pipeline (see pipeline.cpp). The collider is the object at cache +0x130; the aim manager at cache +0x128.
void RunPipeline(uint8_t* processor, float dt, Engine& engine, const PipelineStages& stages = DefaultStages());

// The processor's results (docs/re/ranged-target.md): 0x10ddba0, the handle of the pick of `type` (+0xe3f8 + 0xc type); 0x10ddbd0, the record the web strike's line takes (the held
// stick direction out[0..2] (zero unless the stick is held), the stick magnitude out[3], the held amount out[4] and angle out[5], both zero in the neutral state when the type's
// bit is latched at +0xa064); 0x10ddde0, the pick types that rated the candidate of the actor handle (candidate +0x2c; 0 for an unknown handle); 0x10dd760, the actor handles of
// the first candidates (at most `max`) whose collider slot has both clear-line bytes +0xd5 and +0xf5 set.
uint32_t ResultHandle(const uint8_t* processor, uint32_t type);
void ProcessorRecord(const uint8_t* processor, float out[6], uint32_t type);
uint32_t RatedTypes(const uint8_t* processor, uint32_t handle, Engine& engine);
uint32_t VisibleCandidates(const uint8_t* processor, uint32_t* out, uint32_t max, Engine& engine);
// 0x10ddb10: the movement occlusion amount (+0x9ab0 + 8 index, the occlusion pass's) of the candidate of an actor handle; 0 for an unknown handle.
float RatedValue(const uint8_t* processor, uint32_t handle, Engine& engine);
// 0x10481a0: the aim manager's target of a pick type: the actor of the processor's pick (or, for types 0 and 3 with the manager's own target, that one); with `check` and an aim
// mode, none that another aim slot (+0xba88, 25 x 0x34, flag byte +0x30 bit 1) holds, and type 5's needs its EnviroInteractBase to list the slot's actor. The aim manager image is
// 0xcab0 bytes (msm2/aim_manager.h): the aim mode +0x68, the processor through the HeroPointerCache at +0x48, the selected slot +0xc9e4 and its types +0xc9e8.
uint64_t AimTarget(const uint8_t* aim, uint32_t type, bool check, Engine& engine);
// 0x1049290: the aim manager's update: the pipeline (RunPipeline) on its processor, the finisher object and the aim slots, the selection of the first of slots 10, 2, 3 that holds
// an actor (without an aim mode), then the slow motion's countdowns (+0xc99c cooldown, +0xc998 start delay, +0xc9a0 duration by +0xc9a8 state) and the three tail steps.
// `run` replaces the pipeline call (a test's stub); null runs RunPipeline.
using PipelineRun = void (*)(uint8_t* processor, float dt, Engine& engine);
void AimUpdate(uint8_t* aim, float dt, Engine& engine, PipelineRun run = nullptr);

// 0x10d8490 + 0x10d7e90 (+ 0x10dcfc0): the processor as the engine constructs and activates it, on an image of 0x10040 bytes (see init.cpp for what is left out). `cache` is the
// HeroPointerCache the activation looks up (0xf230a0): the processor stores itself in it (+0x138) and keeps it at +0x48. The hold timer reads the clocks from `engine`.
void InitProcessor(uint8_t* processor, uint8_t* cache, Engine& engine);
// 0x10dcfc0 without the handle map's clear: every candidate's component handles and slot are cleared (`full`), or only its "seen" bit.
void ResetCandidates(uint8_t* processor, bool full);

// 0x10e5eb0: the occlusion pass (batch A through 0x10d83b0, after the update's 0x10e72b0 / 0x10e3bd0 / ... stages).
void Occlusion(uint8_t* processor, Engine& engine);

}  // namespace msm2::rt
