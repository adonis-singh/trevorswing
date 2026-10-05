// HeroStateParkourPivotToDismountJump: the processor and driver overrides (docs/re/swing-state-machine.md).
#include "msm2/state_pivot_dismount.h"

namespace msm2::state {

void PivotDismountProcOnEnter(PivotDismountProcTail& t, const PivotDismountRequest& r, PivotDismountProcCalls& c) {
  c.StateOnEnter();
  t.dir = r.dir;
  t.pivot = r.pivot;
  t.anim = r.anim;
  c.MoverFlagsOn();
  float rate = 1.0f;
  if (const GraphStateEntity* e = c.Entity()) rate = GraphStateRate(*e, c.FrameDt());
  c.SetVar(0x995ee29c, t.pivot);
  t.entity = c.HasEntity(c.RequestClip(t.anim));
  c.SetRate(rate);
  c.SetProcFlags();
  c.Cache1f0Enter();
}

void PivotDismountProcOnExit(PivotDismountProcCalls& c) {
  c.BaseOnExit();
  if (c.HasMover()) c.MoverFlagsOff();
  if (c.HasCache1f0()) c.Cache1f0Exit();
}

void PivotDismountProcUpdate(PivotDismountProcCalls& c) { c.SetRate(1.0f); }

void PivotDismountOnEnter(PivotDismountTail& t, const PivotDismountRequest& r, PivotDismountDriverCalls& c) {
  c.BaseOnEnter();
  t.start = c.ActorTransform();
  t.dir = r.dir;
  t.animEnd = -1.0f;
  t.dist = r.dist;
  t.run = r.run;
  t.mount = r.mount;
  c.Motion();
  c.Cache108Modes();
  c.CacheD8Flags();
  c.FreeRunEnter();
}

void PivotDismountMotion(PivotDismountTail& t, PivotDismountMotionCalls& c) {
  if (0.0f > t.animEnd) {
    const float e = c.EventTime(0x3bff28c9);
    t.animEnd = e < 0.0f ? 1e30f : e;
  }
  const Vec3 d = c.PlatformDelta();
  Vec4& o = t.start.r[3];
  o.x = float(sf(d.x) + o.x);
  o.y = float(sf(d.y) + o.y);
  o.z = float(sf(d.z) + o.z);
  o.w = 1.0f;
  const Vec3 p = c.GraphRootPos();
  const Vec3 at = c.ActorPosition();
  const Vec4* r = t.start.r;
  Vec3 disp;
  disp.x = float((sf(p.x) * r[0].x + sf(p.y) * r[1].x) + (sf(p.z) * r[2].x + o.x) - at.x);
  disp.y = float((sf(p.y) * r[1].y + sf(p.x) * r[0].y) + (sf(p.z) * r[2].y + o.y) - at.y);
  disp.z = float((sf(p.y) * r[1].z + sf(p.x) * r[0].z) + (sf(p.z) * r[2].z + o.z) - at.z);
  Vec3 facing = t.dir;
  const wallrun::FacingRequest req{t.dir, 100000.0f, 0.0f, 1e30f, 0, 1, 1};
  const bool turned = c.RequestFacing(&facing, req);
  c.Send(disp, facing, turned);
}

bool PivotDismountCheck(const PivotDismountTail& t, PivotDismountCheckCalls& c) {
  const bool done = !c.ClipPlaying() || sf(c.AnimTime()) >= sf(t.animEnd);
  if (c.TmVf47()) return true;
  if (!done) return false;
  if (c.TmVf223() || c.TmVf224()) return true;
  JumpDownParams p{};
  p.dir = t.dir;
  p.dist = t.dist;
  p.mount = t.mount;
  p.force = 1;
  p.run = t.run;
  return c.JumpDown(p);
}

}  // namespace msm2::state
