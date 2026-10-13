// The small participant functions of SyncedAnimManagerGame (0x369e370 .. 0x36a3a10): lookups by id, flags, the window
// tests and the anchor selection. Float compares are the original's: an ordered compare followed by its jump, so a NaN
// takes the path the instruction takes.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
constexpr float k1e30 = 1e30f;  // .rdata 0x52f96c0

const Participant* Find(const SyncedAnimManager& m, int id) {
  for (const Participant* p = m.part; p != m.part + m.count; ++p)
    if (int(p->id) == id) return p;
  return nullptr;
}

// The graph time of the first participant's current instance (+0x400 * +0x3f4), or the stand-in when there is none:
// -1 while the first participant has not ended, else 1e30.
sf InstanceTime(SyncedAnimManager& m, SyncedEnv& env) {
  void* const c = env.Resolve(&m.part[0].handle);
  const uint8_t* inst = c != nullptr ? env.CurrentInstance(c, m.part[0].layer) : nullptr;
  if (inst == nullptr) return (m.part[0].flags2 & 1) == 0 ? sf(-1.0f) : sf(k1e30);
  float a, b;
  __builtin_memcpy(&a, inst + 0x400, 4);
  __builtin_memcpy(&b, inst + 0x3f4, 4);
  return sf(a) * sf(b);
}

}  // namespace

Participant* FindParticipant(SyncedAnimManager& m, int id) {
  return const_cast<Participant*>(Find(m, id));
}

void MarkGuestDone(SyncedAnimManager& m, int id) {
  if (Participant* p = FindParticipant(m, id)) p->flags2 |= 0x10;
}

void MarkPendingJoin(SyncedAnimManager& m, int id) {
  if (Participant* p = FindParticipant(m, id)) p->flags |= 0x20;
}

uint32_t IdAt(const SyncedAnimManager& m, int index) {
  return index >= 0 && index < m.count ? m.part[index].id : 0;
}

float Rate(const SyncedAnimManager& m, int id, uint8_t which) {
  const Participant* p = Find(m, id);
  if (p == nullptr) return 0.0f;
  float v;
  __builtin_memcpy(&v, p->raw + 0x338 + 4 * size_t(which), 4);
  return v;
}

Mat4 Locator(const SyncedAnimManager& m, int id, uint8_t which) {
  const Participant* p = Find(m, id);
  if (p == nullptr) return kIdentity;
  Mat4 r;
  __builtin_memcpy(&r, p->raw + 0xd0 + 0x40 * size_t(which), sizeof r);
  return r;
}

Mat4 XformCopyOf(const SyncedAnimManager& m, int id) {
  const Participant* p = Find(m, id);
  return p == nullptr ? kIdentity : p->xformCopy;
}

bool IsPlaying(const SyncedAnimManager& m, int id) {
  const Participant* p = Find(m, id);
  return p != nullptr && (p->flags >> 1 & 1) != 0;
}

bool Allows(SyncedAnimManager& m, int id, uint32_t mask, SyncedEnv& env) {
  const Participant* p = Find(m, id);
  if (p == nullptr || p->kind == 0) return false;
  if (mask == 0) return true;
  if ((mask & 4) != 0 && (p->flags2 & 1) != 0) return false;
  if ((mask & 8) != 0 && (p->flags & 2) == 0) return false;
  if ((mask & 0x10) != 0 && (p->flags & 2) != 0) return false;
  if ((mask & 3) == 0 && sf(0.0f) > sf(m.c50)) return true;
  const sf t = InstanceTime(m, env);
  if (!(t >= sf(m.c50))) return false;
  if ((mask & 1) != 0 && (!(t >= sf(p->times[1])) || !(t >= sf(p->times[4])))) return false;
  if ((mask & 2) != 0 && t > sf(p->times[2]) && t > sf(p->times[5])) return false;
  return true;
}

bool WindowOpen(SyncedAnimManager& m, int id, SyncedEnv& env) {
  const Participant* p = Find(m, id);
  if (p == nullptr) return true;
  void* const c = env.Resolve(&m.part[0].handle);
  if (c == nullptr) return true;
  const uint8_t* inst = env.CurrentInstance(c, m.part[0].layer);
  if (inst == nullptr) return true;
  float a, b;
  __builtin_memcpy(&a, inst + 0x400, 4);
  __builtin_memcpy(&b, inst + 0x3f4, 4);
  const sf t = sf(a) * sf(b);
  if (!(t >= sf(p->times[2]))) return false;
  return t >= sf(p->times[5]);
}

void Release(SyncedAnimManager& m, int id, SyncedEnv& env) {
  Participant* p = FindParticipant(m, id);
  if (p == nullptr) return;
  p->flags2 |= 1;
  if ((p->flags & 2) == 0) return;
  p->flags &= 0xe1;
  void* const c = env.Resolve(&p->handle);
  if (c == nullptr) return;
  env.SetClipRate(c, 1.0f);
  if ((p->flags2 & 8) != 0) {
    p->flags2 &= 0xf7;
    env.ReleaseGraph(c, 0);
  }
}

void QueueAnchor(SyncedAnimManager& m, int kind, int mode, const uint8_t* change) {
  m.c78 = -1.0f;
  m.c59 = 0;
  m.pendingKind = kind;
  m.pendingMode = mode;
  m.pendingHost = m.pending == 0 ? uint32_t(m.hostIndex) : m.pendingHost;
  m.pending = 1;
  __builtin_memcpy(&m.pendingTimes[0], change + 0x2c, 4);
  __builtin_memcpy(&m.pendingTimes[1], change + 0x34, 4);
  __builtin_memcpy(&m.pendingTimes[2], change + 0x30, 4);
  __builtin_memcpy(&m.pendingTimes[3], change + 0x38, 4);
  if (change[0x28] != 0) m.pendingFlags |= 1;
  if (change[0x29] != 0) m.pendingFlags |= 2;
  if (change[0x2a] != 0) m.pendingFlags |= 4;
}

void AddTag(SyncedAnimManager& m, uint32_t hash, uint32_t value, uint8_t mode, SyncedEnv& env) {
  GraphTag* e = nullptr;
  for (int i = 0; i < m.tagCount; ++i)
    if (m.tags[i].hash == hash && m.tags[i].mode == mode) {
      e = &m.tags[i];
      break;
    }
  if (e == nullptr) {
    if (m.tagCount == kMaxTags || m.tagCount >= kMaxTags) return;  // (0xba0 == 0x10 or below the limit)
    e = &m.tags[m.tagCount++];
  }
  e->hash = hash;
  e->value = value;
  e->mode = mode;
  for (Participant* p = m.part; p != m.part + m.count; ++p) {
    if ((p->flags & 2) == 0) continue;
    if (void* const c = env.Resolve(&p->handle)) {
      if (mode == 0 || (p->kind == 0 ? mode == 1 : mode == 2)) env.SetComponentTag(c, e->hash, e->value);
    }
    m.flags |= 2;
  }
}

float Retime(float t, float a, float b) {
  const sf zero = 0.0f;
  // each test is a vcomiss + jb / vucomiss + je: an unordered compare takes the early return
  if (!(sf(t) >= zero)) return t;
  if (sf(a) == sf(k1e30) || !(sf(a) == sf(a))) return t;
  if (!(sf(a) >= zero)) return t;
  if (sf(b) == sf(k1e30) || !(sf(b) == sf(b))) return t;
  if (!(sf(b) >= zero)) return t;
  return float(fmax_sse((sf(t) - sf(a)) + sf(b), zero));
}

// 0x36a2140 (m, a, b): a's graph is moved to b's clip time (offsets taken into account), no later than a's clip ends.
void ClampGuestTime(SyncedAnimManager&, Participant& a, Participant& b, SyncedEnv& env) {
  if (a.kind == b.kind) return;
  void* const ca = env.Resolve(&a.handle);
  void* const cb = env.Resolve(&b.handle);
  if (ca == nullptr || cb == nullptr) return;
  const sf t = Retime(env.LayerTime(cb, 0), b.startOffset, a.startOffset);
  const sf v = fmin_sse(sf(env.LayerDuration(ca, 0)), t);
  const sf cur = env.LayerTime(ca, 0);
  if (!(cur < v || cur > v)) return;  // vucomiss + je: equal or unordered
  env.SetLayerTime(ca, float(v));
}

// 0x36a3be0: the guests' clip rate follows the first participant's while the first participant's window time is
// outside its window (and the component's +0x48 bit 2 follows too).
void CopyRates(SyncedAnimManager& m, SyncedEnv& env) {
  if ((m.part[0].flags & 2) == 0) return;
  void* const c0 = env.Resolve(&m.part[0].handle);
  if (c0 == nullptr) return;
  const float rate = env.LayerRate(c0, 0);
  uint32_t c0flags;
  __builtin_memcpy(&c0flags, static_cast<const uint8_t*>(c0) + 0x48, 4);
  const bool copyFlag = (c0flags >> 2 & 1) != 0;
  for (int i = 1; i < m.count; ++i) {
    if ((m.part[i].flags & 2) == 0) continue;
    const Participant* q = nullptr;
    for (const Participant* p = m.part; p != m.part + m.count; ++p)
      if (p->id == m.part[i].id) {
        q = p;
        break;
      }
    if (q == nullptr) continue;
    void* const c = env.Resolve(&m.part[0].handle);
    if (c == nullptr) continue;
    const uint8_t* const inst = env.CurrentInstance(c, m.part[0].layer);
    if (inst == nullptr) continue;
    float a, b;
    __builtin_memcpy(&a, inst + 0x400, 4);
    __builtin_memcpy(&b, inst + 0x3f4, 4);
    const sf f = sf(a) * sf(b);
    if (f >= sf(q->times[2]) && f >= sf(q->times[5])) continue;
    void* const gc = env.Resolve(&m.part[i].handle);
    if (gc == nullptr) continue;
    env.SetClipRate(gc, rate);
    if (copyFlag) {
      uint32_t gf;
      __builtin_memcpy(&gf, static_cast<const uint8_t*>(gc) + 0x48, 4);
      gf |= 4;
      __builtin_memcpy(static_cast<uint8_t*>(gc) + 0x48, &gf, 4);
    }
  }
}

// 0x36a3fd0 (m, dt): a frame whose step reaches one of the host clip's SyncedAnimImpactEvents (the list of 0x369ee00) within 1.25 steps lands every playing
// participant's clip on the event: its rate for this frame is (the event's time, moved by the participant's start offset against the first participant's,
// minus the clip's time) / dt. The participant's flag 4 has the update 0x36a3d60 set the rate back to 1; the event is used once. Not while the first
// participant's component is held (+0x48 bit 2, the hit pause's flag). Read from the disassembly.
void ImpactRate(SyncedAnimManager& m, float dt, SyncedEnv& env) {
  if ((m.flags & 1) == 0) return;
  if ((m.part[0].flags & 2) == 0) return;
  const sf zero(0.0f);
  if (!(sf(dt) > zero)) return;  // vcomiss dt, 0; jbe
  void* const c0 = env.Resolve(&m.part[0].handle);
  if (c0 == nullptr) return;
  uint32_t c0flags;
  __builtin_memcpy(&c0flags, static_cast<const uint8_t*>(c0) + 0x48, 4);
  if ((c0flags >> 2 & 1) != 0) return;
  const sf t = env.LayerTime(c0, 0);
  const sf ahead = sf(env.LayerRate(c0, 0)) * sf(dt) * sf(1.25f) + t;  // .rdata 0x5326b10
  ClipEventTime* e = m.events;
  ClipEventTime* const end = m.events + int32_t(m.eventCount);
  for (;; ++e) {
    if (e == end) return;
    if ((e->flags & 1) != 0) continue;
    const sf x(e->time);
    if (!(x >= t)) continue;   // vcomiss x, t; jb
    if (!(x > ahead)) break;   // vcomiss x, ahead; jbe
  }
  const sf x(e->time);
  for (Participant* p = m.part; p != m.part + m.count; ++p) {
    if ((p->flags & 2) == 0) continue;
    void* const c = env.Resolve(&p->handle);
    if (c == nullptr) continue;
    const sf cur = env.LayerTime(c, 0);
    sf target = x;
    const sf a(m.part[0].startOffset), b(p->startOffset);
    // vcomiss x, 0; jb. Then each offset: vucomiss with 1e30; je (equal or a NaN), vcomiss with 0; jb
    if (x >= zero && (a < sf(k1e30) || a > sf(k1e30)) && a >= zero && (b < sf(k1e30) || b > sf(k1e30)) && b >= zero)
      target = fmax_sse(x - a + b, zero);
    env.SetClipRate(c, float(fmax_sse((target - cur) / sf(dt), zero)));
    p->flags |= 4;
  }
  e->flags |= 1;
}

// 0x36a1120 (m, dt): the manager's step before the frame's graph advance (SyncedAnimSystem 0x36a5c60, for every manager, dt the sim's 0xc10e6e8).
void PreUpdate(SyncedAnimManager& m, float dt, SyncedEnv& env) {
  m.kindOverride = -1;
  m.modeOverride = -1;
  CopyRates(m, env);
  ImpactRate(m, dt, env);
}

void SelectAnchor(SyncedAnimManager& m, SyncedEnv& env) {
  int kind = m.kindOverride == -1 ? m.reqKind : m.kindOverride;
  m.kind = kind;
  const int mode = m.modeOverride == -1 ? m.reqMode : m.modeOverride;
  m.mode = mode;
  m.kindOverride = m.modeOverride = -1;
  const bool planar = uint32_t(mode - 1) <= 2 || mode == 7;  // modes 1, 2, 3 and 7 follow a participant
  const int project = m.project;
  Participant* host = &m.part[m.hostIndex];
  if (kind == 1 && ((host->flags2 & 1) != 0 || !(sf(host->times[2]) >= sf(host->clipLimit)) ||
                    env.Entity(&host->id) == nullptr))
    m.kind = 0;
  host = &m.part[m.hostIndex];
  if (planar && ((host->flags2 & 1) != 0 || !(sf(host->times[5]) >= sf(host->clipLimit)) ||
                 env.Entity(&host->id) == nullptr))
    m.mode = 0;
  // modes 2 and 3 (and 7 with fewer than three participants, which becomes 2) need the host playing and settled
  // (flags 0x12); mode 7 with three participants needs the guests playing (0xa); then the mode follows the kind.
  bool follow = false;
  if (m.mode == 7) {
    if (m.count < 3) {
      m.mode = 2;
      follow = (m.part[m.hostIndex].flags & 0x12) == 0x12;
    } else {
      follow = (m.part[1].flags & 0xa) == 0xa && (m.part[2].flags & 0xa) == 0xa;
    }
  } else if (m.mode == 2 || m.mode == 3) {
    follow = (m.part[m.hostIndex].flags & 0x12) == 0x12;
  }
  if (follow) {
    if (m.kind == 1) m.mode = 1;
    else if (m.kind == 0) m.mode = 0;
  }
  if (project == 3) {
    host = &m.part[m.hostIndex];
    if ((host->flags2 & 1) != 0 || env.Entity(&host->id) == nullptr) m.project = 2;
  }
}

bool ApplyPending(SyncedAnimManager& m, bool restart, SyncedEnv& env) {
  if (m.pending == 0) return false;
  m.flags &= 0xf7;
  m.pending = 0;
  const sf t = env.LayerTime(env.Resolve(&m.part[0].handle), 0);
  const sf zero = 0.0f;
  bool changed = m.c59 != 0;
  const int kind = m.pendingKind, mode = m.pendingMode;
  m.reqKind = kind;
  m.reqMode = mode;
  if (sf(m.c78) >= zero) m.c88 = m.c78;
  sf f0 = -1.0f, f3 = -1.0f, f1 = -1.0f, f4 = -1.0f;  // the pending times (+0xc68 .. +0xc74) plus the clip time
  if (m.pendingFlags != 0) {
    auto at = [&](sf v, sf& out) {
      if (v >= zero) out = fmax_sse(v, zero) + t;
    };
    at(m.pendingTimes[0], f0);
    at(m.pendingTimes[1], f3);
    at(m.pendingTimes[2], f1);
    at(m.pendingTimes[3], f4);
  }
  const bool follows = uint32_t(mode - 1) <= 2 || mode == 7;
  if (kind == 1 || follows) {
    const uint32_t h = m.pendingHost;
    if (int(h) != m.hostIndex && h != 0 && h < uint32_t(m.count)) {
      m.hostIndex = int(h);
      changed = true;
    }
  }
  for (int i = 0; i < kMaxParticipants; i++) {
    if ((m.pendingFlags & (uint64_t(1) << i)) == 0 || (m.part[i].flags & 2) == 0) continue;
    Participant& p = m.part[i];
    auto put = [&](float& slot, sf v) {
      if (v >= zero) {
        p.flags2 |= 4;
        changed = true;
        slot = float(v);
      }
    };
    put(p.times[0], f0);
    put(p.times[1], f1);
    put(p.times[3], f3);
    put(p.times[4], f4);
  }
  if (restart && changed) {
    for (Participant* p = m.part; p != m.part + m.count; ++p) {
      if (!(sf(p->times[2]) > sf(p->clipLimit))) continue;
      const uint8_t was = p->flags;
      p->flags = was & 0xe7;
      ClipRanges(m, *p, (was & 2) == 0 ? p->layer : 0, false, env);
    }
  }
  return true;
}

}  // namespace msm2::syncanim
