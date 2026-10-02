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
  if (const GraphStateEntity* e = c.Entity()) rate = GraphStateRate(*e, c.FrameValue());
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
