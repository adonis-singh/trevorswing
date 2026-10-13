// The clip-event side of SyncedAnimManagerGame: the engine's event list helpers (0x3257200, 0x32577b0, 0x3256da0, 0x3257960),
// the participants' clip ranges (0x369e430), the host pick (0x369ee00) and the anchor change an event queues (0x36a1ef0).
// Float compares are the disassembly's branches (a NaN takes the branch the instruction takes).
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

constexpr float kHuge = 1e30f;           // .rdata 0x52f96c0
constexpr float kNegOne = -1.0f;         // .rdata 0x52f5cbc
constexpr float kLead = 0.05f;           // .rdata 0x52f9954
constexpr float kQueueSlack = 0.01f;     // .rdata 0x5301270
constexpr float kFloatMax = 3.40282347e38f;  // .rdata 0x53059c0

constexpr uint32_t kImpactEvent = 0x5c8c0ec0;       // SyncedAnimImpactEvent
constexpr uint32_t kSetAnchorEvent = 0xc5c71e93;    // SyncedAnimSetAnchorTypeEvent

template <class T> T Load(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}

// The record's definition: the tagged word at +0 with bit 0 cleared; its int at +4 is the event type hash.
int32_t TypeOf(const uint8_t* record) {
  return Load<int32_t>(reinterpret_cast<const uint8_t*>(Load<uint64_t>(record) & ~uint64_t(1)) + 4);
}

// The payload the reflection reader gets: the definition + 8 when the record's tag bit is set, else null.
const uint8_t* PayloadOf(const uint8_t* record) {
  const uint64_t w = Load<uint64_t>(record);
  return (w & 1) != 0 ? reinterpret_cast<const uint8_t*>((w & ~uint64_t(1)) + 8) : nullptr;
}

}  // namespace

// 0x3257200: the first event of the hash with from <= time <= to (an earlier-than-from record is skipped, a later one ends the
// search), its time, else -1.
float EventTime(const EventList& list, uint32_t hash, float from, float to) {
  for (const uint8_t* e = list.data; e != list.data + list.count * 0x20; e += 0x20) {
    const sf t = Load<float>(e + 8);
    if (!(t >= sf(from))) continue;  // vcomiss t, from; jb: also a NaN
    if (t > sf(to)) break;       // vcomiss t, to; ja
    if (TypeOf(e) == int32_t(hash)) return float(t);
  }
  return kNegOne;
}

// 0x32577b0: the same search from the end of the list (a later-than-to record is skipped, an earlier one ends it), the record.
const uint8_t* FindLastEvent(const EventList& list, uint32_t hash, float from, float to) {
  for (int32_t i = int32_t(list.count) - 1; i >= 0; --i) {
    const uint8_t* const e = list.data + int64_t(i) * 0x20;
    const sf t = Load<float>(e + 8);
    if (!(t > sf(to))) {
      if (!(t >= sf(from))) return nullptr;  // jb: also a NaN
      if (TypeOf(e) == int32_t(hash)) return e;
    }
  }
  return nullptr;
}

// 0x3256da0: the first record of the type hash.
const uint8_t* FindEvent(const EventList& list, uint32_t hash) {
  for (const uint8_t* e = list.data; e != list.data + list.count * 0x20; e += 0x20)
    if (TypeOf(e) == int32_t(hash)) return e;
  return nullptr;
}

// 0x3257960
float FirstEventTime(const uint8_t* entity, const uint8_t* owner, uint32_t hash, float from, SyncedEnv& env) {
  if (entity == nullptr || owner == nullptr || (Load<uint32_t>(owner + 4) & 0x10000000u) != 0) return kNegOne;
  const uint8_t* data = nullptr;
  const uint32_t n = env.EventsOfType(owner, &data, EntityView{entity}.Object(), kFloatMax, hash);
  if (n == 0) return kNegOne;
  for (uint32_t i = 0; i < n; ++i) {
    const float t = Load<float>(data + uint64_t(i) * 0x20 + 8);
    if (!(sf(from) > sf(t))) return t;  // vcomiss from, t; jbe
  }
  return kNegOne;
}

// 0x36a1ef0
void QueueAnchorEvent(SyncedAnimManager& m, const uint8_t* ev, bool restart, SyncedEnv& env) {
  m.pending = 1;
  m.c59 = 0;
  m.c78 = -1.0f;
  m.pendingKind = Load<int32_t>(ev + 0x138);
  m.pendingMode = Load<int32_t>(ev + 0x13c);
  m.pendingHost = Load<uint32_t>(ev + 0x140);
  const uint8_t* const typed = reinterpret_cast<const uint8_t*>(Load<uint64_t>(ev + 0x150));
  if (typed != nullptr && Load<int32_t>(typed + 8) == int32_t(0xc5cfc249)) {
    const uint8_t* const t = reinterpret_cast<const uint8_t*>(Load<uint64_t>(ev + 0x148));
    m.pendingTimes[0] = Load<float>(t + 0x2c);
    m.pendingTimes[1] = Load<float>(t + 0x34);
    m.pendingTimes[2] = Load<float>(t + 0x30);
    m.pendingTimes[3] = Load<float>(t + 0x38);
    if (t[0x28] != 0) m.pendingFlags |= 1;
    if (t[0x29] != 0) m.pendingFlags |= 2;
    if (t[0x2a] != 0) m.pendingFlags |= 4;
    return;
  }
  m.c59 = 1;
  if (restart || (m.part[0].flags & 2) == 0) return;
  void* const comp = env.Resolve(&m.part[0].handle);
  if (comp == nullptr) return;
  const sf t = env.LayerTime(comp, 0);
  if (!(t > sf(kLead))) return;  // vcomiss t, 0.05; jbe
  const sf rate = sf(env.LayerRate(comp, 0)) * sf(Load<float>(static_cast<const uint8_t*>(comp) + 0xdfc));
  const sf from = t - rate;
  const uint8_t* const graph = env.LookupOwner(env.GraphHandle(comp, 0));
  sf x = FirstEventTime(m.owner, graph, kSetAnchorEvent, float(fmax_sse(from, sf(0.0f))), env);
  if (!(x >= sf(0.0f)) || x > t) x = t;  // jb (also a NaN), then jbe
  m.c78 = float(x + sf(kQueueSlack));
}

// 0x369e430
void ClipRanges(SyncedAnimManager& m, Participant& rec, uint32_t layer, bool restart, SyncedEnv& env) {
  const uint8_t* const ent = env.Entity(&rec.id);
  void* const comp = env.Resolve(&rec.handle);
  const uint8_t* const hostEnt = m.owner;
  if (ent == nullptr) return;
  const uint8_t* owner = nullptr;  // the graph owner record (r14)
  rec.flags |= 1;
  if (comp != nullptr) {
    if ((rec.flags2 & 8) == 0 && (Load<uint32_t>(static_cast<const uint8_t*>(comp) + 0x74) >> 9 & 1) == 0) {
      rec.flags2 |= 8;
      env.ReleaseGraph(comp, 1);
    }
    if (layer != 0) {
      owner = env.LookupOwner(env.InstanceHandle(comp, layer));
      ApplyTags(m, ent, GraphOwnerView{owner}, env);
    } else {
      owner = env.LookupOwner(env.GraphHandle(comp, 0));
      if (owner == nullptr) owner = env.LookupOwner(env.GraphHandle(comp, 0x17));
    }
  }
  if ((rec.flags2 & 4) == 0 && ent != hostEnt) __builtin_memcpy(rec.times, m.part[0].times, sizeof rec.times);
  if (owner != nullptr) {
    const sf zero = 0.0f, huge = kHuge;
    rec.impactTime = kNegOne;
    const EventList cfg = env.ConfigBegin(ent, owner, kHuge);
    if (const uint8_t* const impact = FindEvent(cfg, kImpactEvent)) {
      const uint8_t* const object = env.EventBegin(EventClass::Impact, PayloadOf(impact));
      const bool mine = ent == hostEnt || Load<uint32_t>(object + 0x138) == rec.kind;
      rec.impactTime = mine ? Load<float>(impact + 8) : kNegOne;
      env.EventEnd(EventClass::Impact, object);
    }
    if (m.count <= 2) rec.startOffset = rec.impactTime;
    if ((rec.flags2 & 4) == 0) {
      bool syncFlag = true;  // [rbp+0x2b0]'s byte: 0 only when this is not a restart and the host time (+0xc88) is set
      sf from = kNegOne;
      if (!restart && sf(m.c88) >= zero) {
        syncFlag = false;
        from = Retime(m.c88, m.part[0].startOffset, rec.startOffset);
      }
      sf e0 = EventTime(cfg, 0x89565fe0, float(from), kHuge);
      sf e1 = EventTime(cfg, 0x0948fe0d, float(from), kHuge);
      sf e2 = EventTime(cfg, 0xa469793b, float(from), kHuge);
      sf e3 = EventTime(cfg, 0x2bb08463, float(from), kHuge);
      sf e4 = EventTime(cfg, 0x3f0578ae, float(from), kHuge);
      sf e5 = EventTime(cfg, 0x6cbf87d9, float(from), kHuge);
      sf e6 = EventTime(cfg, 0xf31c709e, 0.0f, kHuge);
      if (restart && ent == hostEnt) {
        const sf now = sf(Load<float>(owner + 0x400)) * sf(Load<float>(owner + 0x3f4));
        const sf to = now + sf(kLead);
        if (const uint8_t* const anchor = FindLastEvent(cfg, kSetAnchorEvent, 0.0f, float(to))) {
          const uint8_t* const object = env.EventBegin(EventClass::SetAnchorType, PayloadOf(anchor));
          QueueAnchorEvent(m, object, restart, env);
          env.EventEnd(EventClass::SetAnchorType, object);
        }
      }
      const float own = rec.startOffset, first = m.part[0].startOffset;
      e0 = Retime(float(e0), own, first);
      e1 = Retime(float(e1), own, first);
      e2 = Retime(float(e2), own, first);
      const sf a = zero <= e1 ? e1 : e0;  // vcmpless + vblendvps
      const sf b = zero <= e2 ? e2 : e0;
      if (a >= zero) rec.times[0] = float(a);
      if (b >= zero) rec.times[3] = float(b);
      e3 = Retime(float(e3), own, m.part[0].startOffset);
      if (ent == hostEnt && !(e3 >= zero)) {
        // the manager's own list of impact events: the host's, at or after the host time
        bool settled = false;
        const ClipEventTime* e = m.events;
        for (const ClipEventTime* const end = m.events + int32_t(m.eventCount); e != end; ++e) {
          if (!(sf(e->time) >= sf(m.c88)) || m.hostIndex != int32_t(e->kind)) continue;
          e3 = e->time;
          settled = e3 >= zero;
          break;
        }
        if (!settled && syncFlag) e3 = EventTime(cfg, 0x737a70ab, 0.0f, kHuge);
      }
      e4 = Retime(float(e4), rec.startOffset, m.part[0].startOffset);
      e5 = Retime(float(e5), rec.startOffset, m.part[0].startOffset);
      const sf c = zero <= e4 ? e4 : e3;
      const sf d = zero <= e5 ? e5 : e3;
      if (c >= zero) rec.times[1] = float(c);
      if (d >= zero) rec.times[4] = float(d);
      if (e6 >= zero) {
        e6 = Retime(float(e6), rec.startOffset, m.part[0].startOffset);
        if (e6 >= zero) rec.times[2] = rec.times[5] = float(e6);
      }
    }
    // the root pose at the first and second sync times
    uint8_t out[0x40];
    const sf t1 = Retime(rec.times[1], m.part[0].startOffset, rec.startOffset);
    env.SamplePose(owner, float(t1), out);
    __builtin_memcpy(&rec.samples[1].p, out + 0x14, 12);
    __builtin_memcpy(&rec.samples[1].q, out + 4, 16);
    __builtin_memcpy(&rec.samples[0].p, out + 0x34, 12);
    __builtin_memcpy(&rec.samples[0].q, out + 0x24, 16);
    if (!(sf(rec.times[4]) < sf(rec.times[1]) || sf(rec.times[4]) > sf(rec.times[1]))) {  // vucomiss; jne: a NaN is equal
      __builtin_memcpy(&rec.samples[2], &rec.samples[0], 2 * sizeof(PosQuat));
    } else {
      const sf t4 = Retime(rec.times[4], m.part[0].startOffset, rec.startOffset);
      env.SamplePose(owner, float(t4), out);
      __builtin_memcpy(&rec.samples[3].p, out + 0x14, 12);
      __builtin_memcpy(&rec.samples[3].q, out + 4, 16);
      __builtin_memcpy(&rec.samples[2].p, out + 0x34, 12);
      __builtin_memcpy(&rec.samples[2].q, out + 0x24, 16);
    }
  }
  UpdateLocators(m, rec, nullptr, true, env);
  if (layer != 0 && comp != nullptr && owner != nullptr) env.SetSyncFlag(comp, Load<uint32_t>(owner + 0x42c));
}

// 0x369ee00
void HostPick(SyncedAnimManager& m, bool restart, SyncedEnv& env) {
  const uint8_t* const hostEnt = m.owner;
  void* comp = env.Resolve(&m.part[0].handle);
  const uint8_t* const graph = env.LookupOwner(env.GraphHandle(comp, 0));
  if (graph == nullptr) return;
  bool tagged = hostEnt != nullptr;
  if (tagged && comp == nullptr) {
    uint16_t selector;
    __builtin_memcpy(&selector, hostEnt + 0x88, 2);
    comp = selector > 0 ? env.ComponentFromTable(hostEnt + 0x80, kSyncedAnimComponent)
                        : env.ComponentFromList(hostEnt + 0x58, kSyncedAnimComponent);
    tagged = comp != nullptr;
  }
  if (tagged) {
    for (int i = 0; i < m.tagCount; ++i) {
      const GraphTag& t = m.tags[i];
      if (t.mode != 0 && t.mode != 1) continue;  // the owner is the host: only the every-graph and owner tags apply
      env.SetComponentTag(comp, t.hash, t.value);
    }
    const uint32_t id = EntityView{hostEnt}.ParticipantId();
    for (const Participant* r = m.part; r != m.part + m.count; ++r) {
      if (r->id != id) continue;
      const uint32_t v = r->kind == 0 ? 0x7ad14d6du : r->kind == 1 ? 0x6988cdeeu : r->kind == 2 ? 0xf0819c54u : 0u;
      env.SetComponentTag(comp, 0x93c5124a, v);
      break;
    }
  }
  const uint8_t* data = nullptr;
  const uint32_t n = env.EventsOfType(graph, &data, hostEnt != nullptr ? EntityView{hostEnt}.Object() : nullptr,
                                      Load<float>(graph + 0x400), kImpactEvent);
  const uint32_t count = n < 0x10 ? n : 0x10;
  m.eventCount = count;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* const record = data + uint64_t(i) * 0x20;
    const uint8_t* const object = env.EventBegin(EventClass::Impact, PayloadOf(record));
    m.events[i].kind = Load<uint32_t>(object + 0x138);
    m.events[i].time = Load<float>(record + 8);
    m.events[i].flags &= 0xfe;
    env.EventEnd(EventClass::Impact, object);
  }
  ClipRanges(m, m.part[0], 0, restart, env);
  if (!restart) return;
  if (m.pending != 0) ApplyPending(m, false, env);
  env.OrientationHints(m);
}

}  // namespace msm2::syncanim
