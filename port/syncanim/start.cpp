// Start, add and join of SyncedAnimManagerGame (0x369cc80, 0x369cf80, 0x369d2e0).
#include "msm2/synced_anim.h"

namespace msm2::syncanim {

// 0x369cc80
void Start(SyncedAnimManager& m, uint32_t id, SyncedEnv& env) {
  Participant* rec = nullptr;
  for (Participant* p = m.part; p != m.part + m.count; ++p)
    if (p->id == id) {
      rec = p;
      break;
    }
  if (rec == nullptr || (rec->flags & 2) != 0) return;
  rec->flags |= 2;
  Participant& first = m.part[0];
  if (rec->kind != 0) {
    if ((first.flags & 1) == 0) ClipRanges(m, first, first.layer, true, env);
    ClipRanges(m, *rec, 0, false, env);
    if ((first.flags & 2) != 0) {
      ClampGuestTime(m, *rec, first, env);
      CopyRates(m, env);
    }
    return;
  }
  HostPick(m, true, env);
  Participant* started = nullptr;  // the first guest whose clip ranges were already filled
  for (int i = 1; i < m.count; ++i) {
    Participant& g = m.part[i];
    if ((g.flags & 1) == 0) ClipRanges(m, g, g.layer, true, env);
    else if (started == nullptr) started = &g;
  }
  if (started != nullptr) ClampGuestTime(m, *rec, *started, env);
  Update(m, 0.0f, env);
}

// 0x369cf80
void AddGuest(void* prius, uint32_t a, uint32_t b, uint32_t c, SyncedEnv& env) {
  uint8_t* const e = env.AppendEntry(prius);
  __builtin_memcpy(e + 8, &a, 4);
  __builtin_memcpy(e + 0xc, &b, 4);
  __builtin_memcpy(e + 0x10, &c, 4);
}

// 0x369d2e0
void Join(SyncedAnimManager& m, const uint8_t* ent, void* comp, SyncedEnv& env) {
  if (ent == nullptr) return;
  if (comp == nullptr) {
    uint16_t selector;
    __builtin_memcpy(&selector, ent + 0x88, 2);
    comp = selector > 0 ? env.ComponentFromTable(ent + 0x80, kSyncedAnimComponent)
                        : env.ComponentFromList(ent + 0x58, kSyncedAnimComponent);
    if (comp == nullptr) return;
  }
  for (int i = 0; i < m.tagCount; ++i) {
    const GraphTag& t = m.tags[i];
    if (t.mode != 0) {
      if (ent == m.owner) {
        if (t.mode != 1) continue;
      } else if (t.mode != 2) {
        continue;
      }
    }
    env.SetComponentTag(comp, t.hash, t.value);
  }
  const uint32_t id = EntityView{ent}.ParticipantId();
  for (const Participant* r = m.part; r != m.part + m.count; ++r) {
    if (r->id != id) continue;
    const uint32_t v = r->kind == 0 ? 0x7ad14d6du : r->kind == 1 ? 0x6988cdeeu : r->kind == 2 ? 0xf0819c54u : 0u;
    env.SetComponentTag(comp, 0x93c5124a, v);
    return;
  }
}

}  // namespace msm2::syncanim
