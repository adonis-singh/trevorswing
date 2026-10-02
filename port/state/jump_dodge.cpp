// HeroStateJumpDodge: the HeroStateJumpDodgeLocal driver overrides outside the air motion (docs/re/abilities/dodge.md).
#include "msm2/state_jump_dodge.h"

#include <cstring>

namespace msm2::state {

void JumpDodgeOnEnter(AirMotionDriver& d, JumpDodgeTail& t, const uint8_t* request, JumpDodgeEnterCalls& c) {
  const uint8_t rf = request[0xa4];
  t.data = c.DataOf(request[0x91]);
  c.JumpOnEnter();
  t.align = {0.0f, 0.0f, 0.0f, 1.0f};
  t.alignPending = 1;
  t.early = rf & 1;
  t.f3c1 = rf >> 1 & 1;
  t.f3c2 = rf >> 2 & 1;
  Vec3 dir;
  std::memcpy(&dir, request + 0x34, sizeof dir);
  d.stickDir = dir;
  d.f198 = dir;
  t.rootMotion = 1;
  t.f3dd = 0;
  t.f3de = 0;
  t.f3df = rf >> 6 & 1;
  t.lift = 1e30f;
  t.stickTime = 0.0f;
  c.AddCushion();
  const Vec3 p = c.Params128();
  std::memcpy(&t.target, request + 0x9c, sizeof t.target);
  t.f3c8 = p;
  if (!t.data->faceDodgeDirection) d.facing = c.Forward();
  c.Cache1e8Enter();
  c.Cache208Enter();
  c.Cache138Mark();
  d.f274 = -1.0f;
}

void JumpDodgeOnExit(const JumpDodgeTail& t, bool toLand, JumpDodgeExitCalls& c) {
  c.Cache1e8Exit();
  if (!toLand) {
    c.Cache208Exit();
    c.Cache138Unmark();
  }
  c.Cache1a8Release();
  if (const uint64_t e = c.Entity(t.target)) c.TargetRelease(e);
  c.TimescaleEnd();
  c.Cache178Exit();
  c.RemoveCushion();
  c.JumpOnExit();
}

bool JumpDodgeVf12(const JumpDodgeTail& t, JumpDodgeCheckCalls& c) {
  return sf(c.AnimTime()) >= sf(t.animEnd) && c.TmVf26();
}

bool JumpDodgeVf25(JumpDodgeTail& t, JumpDodgeTimeCalls& c) {
  if (t.data->requireJumpAnimToFinish) return true;
  if (!c.Cache178Busy() && t.early && !(sf(c.TimeInState()) >= sf(0.35f))) return true;
  t.early = 0;
  return false;
}

void JumpDodgeVf39(JumpDodgeTail& t, uint8_t f360, JumpDodgeVf39Calls& c) {
  if (f360) return;
  c.LoadEntityConfig();
  t.animEnd = c.ActorValue(0xf7b9026f);
}

bool JumpDodgeVf64(JumpDodgeTimeCalls& c) { return c.Cache178Busy() || sf(c.TimeInState()) >= sf(0.4f); }

bool JumpDodgeVf67(float minTime, JumpDodgeTimeCalls& c) {
  if (!c.TypeTimed()) return true;
  const sf limit = fmax_sse(sf(minTime) + sf(0.1f), sf(0.5f));
  return sf(c.TimeInState()) > limit;
}

}  // namespace msm2::state
