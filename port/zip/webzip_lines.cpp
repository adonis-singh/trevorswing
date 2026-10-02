// HeroStateWebZip's web lines: vf27 0x1392010 (docs/re/webzip-pointlaunch.md, batch A), OnEnter's line events and
// OnExit's releases.
#include "msm2/math.h"
#include "msm2/zip.h"

namespace msm2::zip {
namespace {

void Line(WebZipProc& p, int side, uint64_t cfg, bool onTarget, webline::StateLineCalls& c) {
  const uint32_t user = onTarget ? 1 : 3;
  if (!c.Acquire(&p.lines[side], 3, side, cfg, user, onTarget)) return;
  const Vec3& at = side == 0 ? p.p168 : p.p174;
  if (onTarget) {
    if (p.td_2b != 0) c.FarJoint(p.lines[side], p.target_entity, p.td_2b);
    else c.FarEntity(p.lines[side], p.target_entity, at, false);
    return;
  }
  const uint32_t attach = side == 0 ? p.left_entity : p.right_entity;
  if (c.Entity(attach)) c.FarEntity(p.lines[side], attach, at, true);
  else c.FarPoint(p.lines[side], at);
}

}  // namespace

void ZipLines(WebZipProc& p, float timeInPhase, webline::StateLineCalls& c) {
  if (!p.b1bb) return;
  if (!(timeInPhase >= p.anim_time)) return;
  if (p.b1ba) return;
  p.b1ba = 1;
  const bool onTarget = c.Entity(p.target_entity);
  const uint64_t cfg = int32_t(p.rope_ref >> 32) < 0 ? c.RopeAsset(p.rope_ref) : 0;
  const uint32_t k = p.line_hands;
  if (k - 2 <= 1 && !p.has168 && p.has174) {
    p.left_entity = p.right_entity;
    p.p168 = p.p174;
    p.has168 = 1;
  }
  if (((k - 1) & ~2u) == 0 && !p.has174 && p.has168) {
    p.right_entity = p.left_entity;
    p.p174 = p.p168;
    p.has174 = 1;
  }
  if (p.has168 && k != 1) Line(p, 0, cfg, onTarget, c);
  if (p.has174 && k != 2) Line(p, 1, cfg, onTarget, c);
}

void LineEvent(WebZipProc& p, const ZipLineEvent& e) {
  p.anim_time = -1.0f;
  if (e.start) {
    p.anim_time = e.time;
    if (int32_t(p.rope_ref >> 32) >= 0) p.rope_ref = e.rope;
    p.line_hands = e.hands;
  } else if (e.stop) {
    p.b1bb = 0;
  }
  p.anim_time = fmax_sse(p.anim_time, 0.0f);
}

void ExitLines(WebZipProc& p, bool stopLater, webline::StateLineCalls& c) {
  if (stopLater) {
    c.DropTogether(p.lines[0], p.lines[1], 0.25f);
    return;
  }
  c.Release(&p.lines[0]);
  c.Release(&p.lines[1]);
}

}  // namespace msm2::zip
