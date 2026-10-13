// Random managers and fake objects for the SyncedAnimManager oracles.
#pragma once
#include "sam_fixture.h"

namespace sam {

inline void fill_participant(Rng& r, Participant& p, int i) {
  for (size_t o = 0; o < sizeof p; o += 4) put<uint32_t>(p.raw + o, uint32_t(r.next()));
  p.id = uint32_t(r.next());
  p.handle = r.chance(50) ? uint32_t(r.below(0x100)) | uint32_t(r.next() << 9) : uint32_t(r.next());
  if (i == 0) p.handle &= ~0x100u;  // the first participant's component resolves (MSM2 dereferences it)
  p.kind = r.chance(85) ? r.below(3) : uint32_t(r.next());
  const float t0 = r.uni(-0.3f, 1.2f);
  for (auto& t : p.times) t = r.chance(8) ? t0 : r.chance(3) ? ext(r) : r.uni(-0.3f, 1.2f);
  p.clipTime = r.chance(25) ? p.times[r.below(5)] : r.chance(3) ? ext(r) : r.uni(-0.3f, 1.2f);
  p.clipLimit = pick(r, -0.3f, 1.2f);
  p.flags = uint8_t(r.next());
  if (r.chance(55)) p.flags |= 2;
  if (r.chance(50)) p.flags |= 0x40;
  p.flags2 = uint8_t(r.next());
  p.poseQuat = quat(r), p.posePos = vec(r, 3), p.quatB = quat(r), p.posB = vec(r, 3), p.anchorQuat = quat(r);
  p.quatC = quat(r), p.posC = vec(r, 3);
  p.locator0 = xform(r, 3), p.locator1 = xform(r, 3), p.locator2 = xform(r, 3);
  p.localPoint = vec(r, 1.5f);
  p.xform = xform(r, 4);
  p.xformCopy = r.chance(30) ? p.xform : xform(r, 4);
  if (r.chance(10)) p.xformCopy.r[2] = p.xform.r[2];
  if (r.chance(10)) p.locator0.r[3] = {p.posB.x, p.posB.y, p.posB.z, 1.0f};
}

// One case: the objects, the manager and the script.
inline void setup(Rng& r) {
  World& w = gw;
  Script& s = S();
  s.w = &w;
  s.seed = r.next();
  gSpecialPct = r.chance(12) ? 12 : 2;
  for (size_t o = 0; o < sizeof w; o += 4) put<uint32_t>(reinterpret_cast<uint8_t*>(&w) + o, uint32_t(r.next()));
  init_modifier_vtable(w);
  SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
  for (int i = 0; i < kMaxParticipants; i++) fill_participant(r, m.part[i], i);
  m.vtable = nullptr;
  m.owner = w.owner;
  m.count = r.chance(85) ? int(1 + r.below(3)) : int(r.below(4));
  static const int kinds[] = {0, 0, 0, 1, 1, 1, 2, 3, 4, 5, -1};
  m.kind = r.chance(90) ? kinds[r.below(11)] : int(r.next());
  static const int modes[] = {0, 1, 2, 2, 3, 7, 4, 5, 6, 8};
  m.mode = r.chance(90) ? modes[r.below(10)] : int(r.next());
  m.project = r.chance(85) ? int(r.below(4)) : int(r.next());
  m.hostIndex = int(r.below(3));
  m.cacheIndex = r.chance(40) ? m.hostIndex : r.chance(50) ? -1 : int(r.below(3));
  m.flags = uint8_t(r.next());
  m.anchor = xform(r, 5);
  if (r.chance(10)) m.anchor = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  m.tagCount = r.chance(90) ? int(r.below(kMaxTags + 1)) : int(r.below(4));
  for (auto& t : m.tags) t.mode = uint8_t(r.below(4));
  // the owner entity and the others
  std::memset(w.owner, 0, 0x100);
  for (size_t o = 0; o < 0x100; o += 4) {
    put<uint32_t>(w.owner + o, uint32_t(r.next()));
    for (auto& e : w.ents) put<uint32_t>(e + o, uint32_t(r.next()));
  }
  for (auto& e : w.ents) put<uint64_t>(e, r.chance(80) ? uint64_t(w.actorObj) : 0);  // the update reads the object's scale
  w.actorObj[0x5f] = r.chance(85) ? 0 : uint8_t(1 + r.below(255));
  put<uint64_t>(w.owner, r.chance(90) ? uint64_t(w.actorObj) : 0);
  s.slotCount = int(r.below(5));
  put<uint16_t>(w.owner + 0x70, uint16_t(s.slotCount));
  for (int k = 0; k < 4; k++) s.match[k] = r.chance(70), s.slotMod[k] = int(r.below(kMods));
  for (auto& mo : w.mods) {
    put<uint64_t>(mo, uint64_t(w.modVt));
    mo[0x98] = r.chance(80) ? uint8_t(r.next() & 3) : uint8_t(r.next());
  }
  for (auto& go : w.gowners) {
    put<uint32_t>(go + 4, r.chance(25) ? 0x2000000u | uint32_t(r.next()) : uint32_t(r.next()) & ~0x2000000u);
    go[0x36c] = r.chance(70) ? 0 : uint8_t(r.next());
    put<uint64_t>(go + 0x50, uint64_t(w.graphs[r.below(kOwners)]));
  }
  for (auto& go : w.gowners) {
    put<float>(go + 0x3f4, r.chance(85) ? r.uni(0.2f, 3.0f) : ext(r));  // the graph's clip rate and time
    put<float>(go + 0x400, r.chance(85) ? r.uni(-0.3f, 1.5f) : ext(r));
  }
  // the clip event list and its definitions
  static const uint32_t kHashes[] = {0x5c8c0ec0, 0x89565fe0, 0x0948fe0d, 0xa469793b, 0x2bb08463,
                                     0x3f0578ae, 0x6cbf87d9, 0xf31c709e, 0xc5c71e93, 0x737a70ab};
  const bool sorted = r.chance(60);
  float t = r.uni(-0.3f, 0.2f);
  for (int i = 0; i < kEvents; i++) {
    put<uint64_t>(w.events[i], uint64_t(w.evdefs[i]) | (r.chance(70) ? 1u : 0u));
    put<uint32_t>(w.evdefs[i] + 4, r.chance(85) ? kHashes[r.below(10)] : uint32_t(r.next()));
    t += r.uni(0, 0.25f);
    put<float>(w.events[i] + 8, sorted && r.chance(95) ? t : pick(r, -0.5f, 1.8f));
  }
  for (auto& et : w.evtype) put<int32_t>(et + 8, r.chance(65) ? int32_t(0xc5cfc249) : int32_t(r.next()));
  for (auto& ed : w.evdata) {
    for (int o = 0x28; o < 0x3c; o += 4) put<float>(ed + o, pick(r, -0.5f, 1.5f));
    for (int o = 0x28; o < 0x2b; o++) ed[o] = r.chance(50) ? 1 : 0;
  }
  m.eventCount = r.chance(10) ? uint32_t(r.below(17)) : uint32_t(r.below(5));
  for (auto& e : m.events) {
    e.kind = r.chance(85) ? r.below(4) : uint32_t(r.next());
    e.time = pick(r, -0.5f, 1.8f);
  }
  m.c88 = r.chance(25) ? -1.0f : pick(r, -0.5f, 1.8f);
  for (auto& e : m.events)
    if (r.chance(20)) e.time = m.c88;
}

}  // namespace sam
