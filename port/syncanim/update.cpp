// The update of SyncedAnimManagerGame (0x36a3d60): the order in which the manager applies a pending change, reselects the host,
// updates every participant's transform and locators, selects and solves the anchor and finishes the participants. The
// steps that are not ported yet are SyncedEnv calls (synced_anim.h).
#include "msm2/synced_anim.h"

namespace msm2::syncanim {

void Update(SyncedAnimManager& m, float dt, SyncedEnv& env) {
  ApplyPending(m, true, env);
  for (Participant* p = m.part; p != m.part + m.count; ++p) {
    if ((p->flags & 4) == 0) continue;
    p->flags &= 0xfb;
    if (void* const c = env.Resolve(&p->handle)) env.SetClipRate(c, 1.0f);
  }
  // the owner's component, from its list while its table selector (+0x88) is 0
  const uint8_t* const owner = m.owner;
  uint16_t selector;
  __builtin_memcpy(&selector, owner + 0x88, 2);
  void* const comp = selector == 0 ? env.ComponentFromList(owner + 0x58, kSyncedAnimComponent)
                                   : env.ComponentFromTable(owner + 0x80, kSyncedAnimComponent);
  bool reselect = true;
  if (env.QueryTag(comp, m.c4c)) m.c88 = -1.0f;
  else reselect = (m.flags & 2) != 0;
  if (reselect) {
    HostPick(m, false, env);
    for (int i = 1; i < m.count; ++i)
      if ((m.part[i].flags & 2) != 0) ClipRanges(m, m.part[i], 0, false, env);
    m.flags &= 0xfd;
  }
  for (Participant* p = m.part; p != m.part + m.count; ++p) {
    UpdateParticipant(m, *p, env);
    UpdateLocators(m, *p, nullptr, false, env);
  }
  SelectAnchor(m, env);
  SolveAnchor(m, dt, env);
  for (Participant* p = m.part; p != m.part + m.count; ++p) PlaceGuest(m, *p, env);
  for (Participant* p = m.part; p != m.part + m.count; ++p) env.FinishParticipant(m, *p);
  for (Participant* p = m.part; p != m.part + m.count; ++p) {
    env.OnParticipant(m, *p);
    if ((p->flags & 2) != 0) p->flags |= 0x40;
  }
}

}  // namespace msm2::syncanim
