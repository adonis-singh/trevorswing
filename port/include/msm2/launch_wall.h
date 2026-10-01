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
// 0x13b2630: the surface frame. planted = vf+0xc0 0x139b230 (Mul(PlantedWorld, PlantWorld)); a surface that
// resolves to a LedgePath curve is not ported (aborts; the engine says whether it does).
struct WallFrameEngine {
  virtual bool SurfaceCurve(uint32_t handle) = 0;  // 0x28a8970(+0x540) with [ent] byte +0x5f == 4
};
Mat4 WallFrame(const ZipToWall& w, WallFrameEngine& e);
// vf27 0x13b2360 after WorldRefresh (0x139b4d0).
void WallWorldRefresh(ZipToWall& w);
// vf11 0x13b1fb0: ProcOnEnter, the td fields, the frame, vf27, +0x50b = 0, +0x50c = 1, +0x503 = 1.
void WallOnEnter(ZipToWall& w, const ZipToWallTD& td, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e,
                 WallFrameEngine& fe);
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

}  // namespace msm2::launch
