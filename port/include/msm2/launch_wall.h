// HeroStateZipToWall (processor vtable 0x5464f68, 0x5f0 bytes) and HeroStateZipToWallLocal (driver vtable
// 0x54650f0, 0x410 bytes): the point launch zip onto a wall, floor or ceiling spot, requested by HTM vf130
// 0x111de10 (floor/ceiling) and vf131 0x111e330 (walls). It derives from HeroStateZipToPointLaunch and only
// overrides the functions below. docs/re/pointlaunch.md section 6b.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/launch_proc_enter.h"
#include "msm2/launch_tm.h"
#include "msm2/ledge.h"

namespace msm2::launch {

// Transition data (init 0x13b25a0: the point launch init 0x139e3a0, then these fields zeroed).
struct ZipToWallTD {  // 0xb4
  PointLaunchTD Base;  // Size 0xb4
  Vec3 Normal;         // +0x88 surface normal in target space (0x13b2c00: world direction to entity space)
  Vec3 Ref;            // +0x94 reference direction in target space (0x13b2bc0), zero for none
  EntHandle Surface;   // +0xa0 surface entity (a LedgePath for curves)
  EntHandle Line;      // +0xa8 web line entity
  uint8_t LineAlways;  // +0xb0 driver +0x3e5 without the line entity
  uint8_t padb1[3];
};
static_assert(sizeof(ZipToWallTD) == 0xb4 && offsetof(ZipToWallTD, Normal) == 0x88 &&
              offsetof(ZipToWallTD, Surface) == 0xa0 && offsetof(ZipToWallTD, LineAlways) == 0xb0);

struct ZipToWall {
  ZipToPointLaunch P;
  uint32_t Surface;         // +0x540 handle of td +0xa0
  float Frame[4][4];        // +0x544 surface frame in target space (0x13b2630)
  float FrameWorld[4][4];   // +0x584 Frame * TargetWorld (vf27)
  Vec3 NormalLocal;         // +0x5c4 td +0x88
  Vec3 Normal;              // +0x5d0 NormalLocal through the TargetWorld rows (vf27)
  Vec3 RefLocal;            // +0x5dc td +0x94
  float LeaveT;             // +0x5e8 layer time of range 0x669c4718 in the planted clip (1e30 at vf10)
  uint8_t Done;             // +0x5ec planted clip over: the driver goes to the wall crawl
  uint8_t Leave;            // +0x5ed past LeaveT (or Done): the driver tries the wall run first
  uint8_t pad5ee[2];
};
static_assert(sizeof(ZipToWall) == 0x5f0 && offsetof(ZipToWall, Frame) == 0x544 &&
              offsetof(ZipToWall, NormalLocal) == 0x5c4 && offsetof(ZipToWall, LeaveT) == 0x5e8);

struct ZipToWallLocal {
  ZipToPointLaunchLocal D;
  uint32_t Entity;          // +0x3b0 handle of td +0xa0
  Vec3 Wall;                // +0x3b4 td +0x88 (the aim offset 0x13b39b0 and the wall run direction read it)
  uint32_t Anim;            // +0x3c0 td +0x74, the wall crawl clip
  uint8_t Hands[0x3e0 - 0x3c4];  // +0x3c4 hand placement (vf24 0x13b4050, vf25 0x13b3bf0; not ported)
  int32_t HandState;        // +0x3e0 -2 at vf10
  uint8_t Entered;          // +0x3e4 1 at OnEnter
  uint8_t WebLine;          // +0x3e5 web line effect (vf21)
  uint8_t F3e6, F3e7;       // +0x3e6 1, +0x3e7 0 at vf10
  uint32_t LineEntity;      // +0x3e8 handle of td +0xa8
  uint8_t pad3ec[0x410 - 0x3ec];
};
static_assert(sizeof(ZipToWallLocal) == 0x410 && offsetof(ZipToWallLocal, Wall) == 0x3b4 &&
              offsetof(ZipToWallLocal, HandState) == 0x3e0 && offsetof(ZipToWallLocal, LineEntity) == 0x3e8);

// 0x311dec0(out, pos, n, f): rows Norm(n x f) taken in the plane of n through a SmallestAxis basis, Norm(n), their
// cross product; translation pos.
Mat4 BasisFromUpRef(const Vec3& pos, const Vec3& n, const Vec3& f);

// ---- processor ------------------------------------------------------------------------------------
// vf10 0x13b1f70 after the base reset 0x1399c10.
void WallReset(ZipToWall& w);
// 0x13b2630: the surface frame. planted = vf+0xc0 0x139b230 (Mul(PlantedWorld, PlantWorld)); a LedgePath
// surface supplies its closest tangent, flipped toward RefLocal or the target-minus-planted displacement.
struct WallFrameEngine {
  // 0x28a8970(+0x540): [ent] when its type byte +0x5f == 4, null for another type or an unresolved handle.
  virtual const ledge::CurveXform* SurfaceCurve(uint32_t handle) = 0;
};
Mat4 WallFrame(const ZipToWall& w, WallFrameEngine& e);
// vf27 0x13b2360 after WorldRefresh (0x139b4d0).
void WallWorldRefresh(ZipToWall& w);
// vf11 0x13b1fb0: ProcOnEnter, the td fields, the frame, vf27, +0x50b = 0, +0x50c = 1, +0x503 = 1.
void WallOnEnter(ZipToWall& w, const ZipToWallTD& td, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e,
                 WallFrameEngine& fe);
// vf21 0x13b20a0: zero while the launch window is open, otherwise vf20 0x139ab60.
float WallTimeToTarget(const ZipToPointLaunch& p, QueryEngine& e);
// vf31 0x13b2310(p, inst, clip): the planted clip started; range = EntityConfig_Range(actor, inst, 0x669c4718).
void WallClipStarted(ZipToWall& w, uint32_t clip, float range);
// vf34 0x13b2160 in PhasePlanted (other phases: the base PhaseChange).
void WallPhaseChange(ZipToWall& w, float timeInPhase, bool layerDone);
// vf40 0x13b21f0: the world normal for a query object of class 0xb259ed0 (ClassInfo_IsA), (0, 1, 0) otherwise.
Vec3 WallNormal(const ZipToWall& w, bool classMatch);

// 0x13a32d0(p, dt, frame, end): moves the hero onto `frame` while the planted clip plays to `end`: the
// rotation as Align 0x13a3e40 with the whole-clip root rotation (0x28cbcf0) and basis = frame, blended over
// LayerTime / min(duration, end); the step is the frame's offset from the hero scaled by this frame's root
// displacement over the clip's remaining root translation. From min(duration, end) on: LateRoot.
HoldStep WarpToFrame(const ZipToPointLaunch& p, const Mat4& hero, float dt, const Mat4& frame, float end,
                     anim::AnimGraph& g, ProcEngine& e);
// vf32 0x13b20d0: in PhasePlanted, WallNormalSet(frame row 2), then WarpToFrame(FrameWorld, F4d0) or LateRoot.
void WallMotion(ZipToWall& w, const Mat4& hero, float dt, anim::AnimGraph& g, ProcEngine& e);

// ---- driver ---------------------------------------------------------------------------------------
// vf10 0x13b2c70 after the base reset 0x13a5200.
void WallDriverReset(ZipToWallLocal& d);
struct WallDriverEngine {
  virtual uint32_t HandleId(const EntHandle& h) = 0;  // 0x34d2e50
  virtual bool Resolves(uint32_t handle) = 0;         // 0x28a8970 != 0
  // Hero component C = [[d+0x128]+0x108]. OnEnter with the surface entity: C+0x308 = 1, 0x1060870(C, 0, 1, 0),
  // C+0x866 = 1.
  virtual void HeroAttach() = 0;
  // OnExit when C exists: C+0x308 = 0, 0x1060870(C, 1, 1, 0), C+0x866 = 0, 0x105c530(C); with `hands`
  // (Flags3a8 bit 2) 0xf7e040(C+0x3a8).
  virtual void HeroDetach(bool hands) = 0;
  // CheckTransitions: TransitionWallRun 0x1127070(flags 0x200, &dir, 0, 0.0) (HTM +0x5c8).
  virtual bool WallRun(const Vec3& dir) = 0;
  virtual bool CrawlOnEntity(uint32_t entity, uint32_t anim) = 0;  // HTM +0x540 0x1123dc0(entity, anim, 1)
  virtual bool CrawlIdle(uint32_t anim) = 0;  // HTM +0x530 0x1123360(-1.0, 0, 0, anim, 1, 0)
  virtual void LayerDone() = 0;               // 0x3673dc0(d, 0); its result is unused
};
// vf11 0x13b2cc0: WallDriverEnterPre, the base OnEnter 0x13a5300, WallDriverEnterPost.
void WallDriverEnterPre(ZipToWallLocal& d, const ZipToWallTD& td, WallDriverEngine& e);
void WallDriverEnterPost(ZipToWallLocal& d, const ZipToWallTD& td, WallDriverEngine& e);
// vf13 0x13b2f90 after the base OnExit 0x13a6ba0.
void WallDriverOnExit(ZipToWallLocal& d, WallDriverEngine& e);
// vf12 0x13b2dc0: does not run the base checks; leaves only when the processor sets Done or Leave.
bool WallCheckTransitions(ZipToWallLocal& d, const ZipToWall& w, WallDriverEngine& e);

// ---- request: HeroTransitionManager vf131 0x111e330 -------------------------------------------------
// HeroTraversalTargeting wall target (0x11490d0: targeting +0x143a0 after the update 0x114f3c0, when +0x143e0
// and +0x143e2 are set and the handle resolves).
struct WallTargetEntry {
  uint8_t pad00[8];
  EntHandle Handle;  // +0x08 wall entity
  uint8_t pad10[0x18];
  Vec3 Normal;       // +0x28 world surface normal
  Vec3 Pos;          // +0x34 world point
  uint8_t pad40[3];
  uint8_t Pressed;   // +0x43 input from the button cache press 0x775e96e1 (0.2 s) instead of the chord gate
  uint8_t NoInput;   // +0x44 neither the ability bit nor an input is needed
  uint8_t Reuse;     // +0x45 td +0x85 bit 0
};
static_assert(offsetof(WallTargetEntry, Normal) == 0x28 && offsetof(WallTargetEntry, Pos) == 0x34 &&
              offsetof(WallTargetEntry, Pressed) == 0x43 && offsetof(WallTargetEntry, Reuse) == 0x45);
// The wall entity's component 0xae9ec10 (Actor_FindComponent / 0x29bea20) as vf131 reads it.
struct WallEntity {
  bool Comp;           // the component exists
  uint8_t UseForward;  // +0x68: the reference is the entity's forward (world row 2) in the wall plane
  Mat4 World;          // [entity] (identity 0xa019980 without one)
  bool LineLive;       // the entity of handle +0x4c resolves (0x28a8970)
  EntHandle Line;      // its handle (0x34d2ea0), td +0xa8
  uint8_t LineAlways;  // +0x69 when the line entity does not resolve, td +0xb0
  // vf+0x48 is class 0xae9ed10 and 0xbbbf10(comp) is a LedgePath curve (byte +0x5f == 4): vf131 hands the
  // target to vf132 (TM vf+0x420).
  bool Curve;
  const ledge::CurveXform* CurvePath;  // [0xbbbf10(comp)]
  EntHandle CurveActor;               // entity returned by 0xbbbf10(comp)
  uint32_t Id;                        // markup owner id, 0x29ba730
  uint32_t LineId;                    // component +0x4c, resolved again in vf132
};
// HeroStateZipToGround transition data (init 0x1399340: TdInit, size 0x8c, +0x88 = 0).
struct ZipToGroundTD {
  PointLaunchTD Base;
  uint32_t Anim88;  // +0x88 0xa3d840c8 for Character 0x3634a525, else 0x8720d319
};
static_assert(sizeof(ZipToGroundTD) == 0x8c);
// Queries of vf131 beyond TmQueries (Trigger = 0x1056720(TM+0x60, 0x775e96e1, 0.2), Gate = 0x1139300(TM, 0),
// ToLocal = 0x3535fd0, ToWorld for TdAnims / TdAnim70), in call order.
struct WallTmQueries : TmQueries {
  virtual const WallTargetEntry* WallTarget() = 0;  // 0x11490d0([cache+0x258]), null without a target
  virtual bool Ability13() = 0;                     // 0x1048c30([cache+0x128], 0x13): +0xbab8 + 0x13*0x34 bit 1
  virtual uint32_t Binding() = 0;                   // 0x381260(0xac3d400, 0xc), 0 when unbound
  virtual bool ActionDown(uint32_t action) = 0;     // Input_ActionDown 0x1056910(TM+0x60, action, 1)
  virtual bool TargetEntity(const EntHandle& h, WallEntity* out) = 0;  // false: the entity does not resolve
  // vf132 with the curve actor, the target point, its tangent, nearCurve=1 and this markup.
  virtual bool CurveCrawl(const TmFields& tm, uint32_t flags, const WallTargetEntry& target,
                          const WallEntity& markup, const Vec3& axis) = 0;
  virtual uint32_t HandleId(const EntHandle& h) = 0;  // 0x34d2e50
  virtual uint32_t ZipTargetId() = 0;                // 0x11486d0: targeting +0x2fc
  virtual void ZipTargetClear() = 0;                 // 0x1142550: targeting +0x2fc..+0x303 = 0
  virtual EntHandle EntityOf(uint32_t id) = 0;       // 0x13a0d40: 0x34d2ea0(0x28a8970(&id))
  virtual Vec3 DirToLocal(const EntHandle& entity, const Vec3& dir) = 0;  // 0x3535910
  virtual const LedgePathComponent* Ledge(const EntHandle& entity) = 0;  // 0x13a0740's component 0xb1f8b70
  // State machine [TM+0x50] vf+0x50(0xb2564b0, &td); the class word td +0 (runtime 0xb25652c) is the engine's.
  virtual bool RequestWall(const ZipToWallTD& td) = 0;
  virtual void Consume(uint32_t hash) = 0;  // HeroButtonCache_Consume 0x1056b90(TM+0x60, hash, 0.0, 0, 0)
  // vf130 (also Gate, Sound, EntityOf, ToLocal, DirToLocal, Ledge, RequestWall):
  virtual const PerchRecord* FloorTarget() = 0;  // 0x11488b0([cache+0x258], 0)
  virtual bool FloorBlocked() = 0;               // 0x11490c0([cache+0x258]) non-null with type 0x10
  virtual bool HeroInState() = 0;  // [cache+0x128] non-null and 0x1049190 true for 6, 8, 0xe or 0x13
  virtual void SetZipSurface(uint32_t kind) = 0;  // TM +0xa5c
  virtual bool FloorRegion(const Vec3& pos) = 0;  // 0x14541d0: 0x14544d0(pos, 0x14509d0) non-null
  virtual uint32_t Character() = 0;               // 0x1069260([cache+0x78]), 0 without the component
  // State machine [TM+0x50] vf+0x50(0xb2559b0, &td) (HeroStateZipToGround, not ported); class word td +0 (runtime
  // 0xb255a2c) is the engine's.
  virtual bool RequestGround(const ZipToGroundTD& td) = 0;
};
// 0x13b25a0: TdInit, size 0xb4, Normal / Ref / handles / LineAlways zero (the class word is the engine's).
ZipToWallTD WallTdInit();
// vf131 0x111e330(TM, flags): ZipToWall onto the targeting's wall target on the chord (or the button cache press,
// or the binding 0xc held); ceiling (normal.y < -0.7) anims 0x3255674c / 0x45f0577d, else +0x74 = 0xba600e21;
// td +0x80 = 2 when flags bit 11 or 12 is set and the target is more than 35 degrees below the hero.
bool TransitionZipToWall(const TmFields& tm, uint32_t flags, WallTmQueries& q);

ZipToGroundTD GroundTdInit();
// vf130 0x111de10(TM, flags): zip onto the floor target of the traversal targeting. floor = normal.y > 0.71
// (> 0.85, or 0.9 with flags bit 11, when +0x125); ceiling = normal.y < -0.8. Without floor and +0x125 sets the
// zip surface 0 and returns false; otherwise the surface 0x28 / 0x29 / 0x27 unless HeroInState. On the chord (or
// flags bit 0, not bit 20): ZipToWall (anim +0x74 0xff52b934 on a floor in a region or without +0x126), and
// ZipToGround for the other floors or when the ZipToWall request is refused.
bool TransitionZipToFloor(const TmFields& tm, uint32_t flags, WallTmQueries& q);

// LedgePathCylinderCrawl 0xb1f8d50, as HTM vf132 reads it. The host resolves the actor/component.
struct CrawlSplineTarget {
  uint32_t Id;                 // actor +0x08 low 11 bits and +0x0c low 20 bits
  EntHandle Surface;           // 0x34d2ea0(actor)
  const ledge::CurveXform* Path;  // [actor], type 4, or null
  uint32_t Region;             // component +0x90 entity id
  uint32_t Reference;          // component +0x9c: 1 axis, 2 -axis, 3 nearest tangent
  float Radius;               // component +0xa0 ray length
  bool Invert;                // component +0xb0 bit 1: reverse point-minus-curve direction
};
// Region transform of type 2; shape/half extents from +0x86/+0x50. 0xf9c190 tests the closest
// curve point against it with capsule height 0.5, then returns world row 1 as the crawl up.
struct CrawlRegion {
  Mat4 World;
  Vec3 Half;
  uint8_t Shape;  // 1 box, 2 ellipsoid, 3 cylinder, 4 capsule
};
bool CrawlRegionContains(const CrawlRegion& region, const Vec3& point, float capsuleHeight);
struct SplineCrawlQueries : WallTmQueries {
  virtual const CrawlSplineTarget* CrawlSpline(const EntHandle& actor) = 0;
  virtual const CrawlRegion* CrawlUpRegion(uint32_t id) = 0;  // null unless actor/transform type 2 resolves
  // CollQuery shape 0x10, hero physics and actor filters, flags +0x14 bit 0 cleared; lifetime spans vf132.
  virtual void CrawlRayBegin() = 0;
  virtual bool CrawlRay(const Vec3& from, const Vec3& to, Vec3* hit) = 0;  // 0x2c00720 + hit position
  virtual void CrawlRayEnd() = 0;
  // vf132 resolves markup +0x4c again; a missing line yields a zero handle.
  virtual EntHandle CrawlLine(const WallEntity& markup) = 0;
};
bool CrawlSplineUp(const CrawlSplineTarget& target, const Vec3& point, Vec3* up, SplineCrawlQueries& q);
// HTM vf132 0x111ea60: probe around the spline, build ZipToWall TD, pick the crawl clips/reference,
// request the state. Axis is the spline tangent for vf131; markup may be absent on other callers.
bool TransitionZipToSplineCrawl(const TmFields& tm, uint32_t flags, const EntHandle& actor,
                                const Vec3& point, const Vec3& axis, bool nearCurve,
                                const WallEntity* markup, SplineCrawlQueries& q);

}  // namespace msm2::launch
