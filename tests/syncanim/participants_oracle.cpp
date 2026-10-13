// Oracle test of the small participant functions of SyncedAnimManagerGame (port/syncanim/participants.cpp): 0x369e370,
// 0x369e3f0, 0x36a10e0, 0x36a0940, 0x36a0970, 0x36a0c00, 0x36a0c80, 0x36a0d30, 0x36a0db0, 0x36a1040, 0x369e170,
// 0x369d610, 0x369e130, 0x36a3a10 and 0x36a2290 from Spider-Man2.exe next to the port on random managers. Engine calls are
// logging stubs (sam_fixture.h); 0x369e430 (the clip ranges, not ported yet) is one of them. Compares the manager and the
// fake objects byte for byte, the call logs and the returned values.
// Usage: syncanim_participants_oracle <recordings> <test set> [cases] [function: only that one, by its name below]
#include <cmath>

#include "recording.h"
#include "sam_case.h"

using namespace sam;

namespace {

enum Which { kFind, kDone, kJoin, kIdAt, kRate, kLocator, kXformCopy, kPlaying, kAllows, kWindow, kRelease, kQueue,
             kRetime, kSelect, kPending, kLocators, kAddTag, kUpdate, kGuestTime, kRates, kEventTime, kFindLast, kFindEvent, kFirstEvent, kQueueEvent,
             kClipRanges, kHostPick, kStart, kAddGuest, kJoinTags, kUpdateParticipant, kPlaceGuest, kImpactRate, kPreUpdate, kCount };
const char* kNames[kCount] = {"FindParticipant", "MarkGuestDone", "MarkPendingJoin", "IdAt", "Rate", "Locator",
                              "XformCopyOf", "IsPlaying", "Allows", "WindowOpen", "Release", "QueueAnchor", "Retime",
                              "SelectAnchor", "ApplyPending", "UpdateLocators", "AddTag", "Update", "ClampGuestTime", "CopyRates", "EventTime", "FindLastEvent",
                              "FindEvent", "FirstEventTime", "QueueAnchorEvent", "ClipRanges", "HostPick", "Start", "AddGuest", "Join", "UpdateParticipant", "PlaceGuest",
                              "ImpactRate", "PreUpdate"};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  int only = -1;
  for (int q = 0; argc > 4 && q < kCount; q++)
    if (std::strcmp(argv[4], kNames[q]) == 0) only = q;
  if (argc > 4 && only < 0) {
    std::fprintf(stderr, "no function %s\n", argv[4]);
    return 2;
  }
  gDump = std::getenv("DBG") != nullptr;
  const bool trace = std::getenv("TRACE") != nullptr;
  auto& o = ts::Oracle::get();
  patch_engine();
  const auto o_find = o.fn<MSABI void* (*)(void*, int)>(0x369e370);
  const auto o_done = o.fn<MSABI void (*)(void*, int)>(0x369e3f0);
  const auto o_join = o.fn<MSABI void (*)(void*, int)>(0x36a10e0);
  const auto o_idat = o.fn<MSABI uint32_t* (*)(void*, uint32_t*, int)>(0x36a0940);
  const auto o_rate = o.fn<MSABI float (*)(void*, int, uint8_t)>(0x36a0970);
  const auto o_loc = o.fn<MSABI Mat4* (*)(void*, Mat4*, int, uint8_t)>(0x36a0c00);
  const auto o_xc = o.fn<MSABI Mat4* (*)(void*, Mat4*, int)>(0x36a0c80);
  const auto o_play = o.fn<MSABI bool (*)(void*, int)>(0x36a0d30);
  const auto o_allows = o.fn<MSABI bool (*)(void*, int, uint32_t)>(0x36a0db0);
  const auto o_window = o.fn<MSABI bool (*)(void*, int)>(0x36a1040);
  const auto o_release = o.fn<MSABI void (*)(void*, int)>(0x369e170);
  const auto o_queue = o.fn<MSABI void (*)(void*, int, int, const uint8_t*)>(0x369d610);
  const auto o_retime = o.fn<MSABI float (*)(void*, float, float, float)>(0x369e130);
  const auto o_select = o.fn<MSABI void (*)(void*)>(0x36a3a10);
  const auto o_pending = o.fn<MSABI uint8_t (*)(void*, uint8_t)>(0x36a2290);
  const auto o_addtag = o.fn<MSABI void (*)(void*, uint32_t, uint32_t, uint8_t)>(0x369ce70);
  const auto o_gtime = o.fn<MSABI void (*)(void*, void*, void*)>(0x36a2140);
  const auto o_rates = o.fn<MSABI void (*)(void*)>(0x36a3be0);
  const auto o_update = o.fn<MSABI void (*)(void*, float)>(0x36a3d60);
  const auto o_locators = o.fn<MSABI void (*)(void*, void*, const void*, uint8_t)>(0x36a42f0);
  const auto o_etime = o.fn<MSABI float (*)(const EventList*, uint32_t, float, float)>(0x3257200);
  const auto o_flast = o.fn<MSABI const uint8_t* (*)(const EventList*, uint32_t, float, float)>(0x32577b0);
  const auto o_fevent = o.fn<MSABI const uint8_t* (*)(const EventList*, uint32_t)>(0x3256da0);
  const auto o_first = o.fn<MSABI float (*)(const uint8_t*, const uint8_t*, uint32_t, float)>(0x3257960);
  const auto o_queueev = o.fn<MSABI void (*)(void*, const uint8_t*, uint8_t)>(0x36a1ef0);
  const auto o_clip = o.fn<MSABI void (*)(void*, void*, uint32_t, uint8_t)>(0x369e430);
  const auto o_host = o.fn<MSABI void (*)(void*, uint8_t)>(0x369ee00);
  const auto o_start = o.fn<MSABI void (*)(void*, uint32_t)>(0x369cc80);
  const auto o_add = o.fn<MSABI void (*)(void*, uint32_t, uint32_t, uint32_t)>(0x369cf80);
  const auto o_jointags = o.fn<MSABI void (*)(void*, const uint8_t*, void*)>(0x369d2e0);
  const auto o_updp = o.fn<MSABI void (*)(void*, void*)>(0x369d6b0);
  const auto o_place = o.fn<MSABI void (*)(void*, void*)>(0x36a4db0);
  const auto o_irate = o.fn<MSABI void (*)(void*, float)>(0x36a3fd0);
  const auto o_pre = o.fn<MSABI void (*)(void*, float)>(0x36a1120);
  ts::Checker k{"syncanim_participants_oracle"};
  int counts[kCount] = {};
  int eventsUsed = 0, ratesSet = 0, retimed = 0;  // ImpactRate / PreUpdate: cases that used an event, rates set in them, of those by the start offsets
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = only >= 0 ? only : int(r.below(kCount));
    counts[which]++;
    setup(r);
    World& w = gw;
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
    // ids from a small set so lookups find and miss; the guests' ids are all different mostly
    for (int p = 0; p < kMaxParticipants; p++) m.part[p].id = r.chance(90) ? uint32_t(1 + p + r.below(2)) : uint32_t(r.next());
    int id = r.chance(75) ? int(m.part[r.below(3)].id) : int(r.below(8));
    if (r.chance(20)) m.part[r.below(3)].kind = 0;
    if (r.chance(30)) m.part[0].flags2 &= ~1;
    m.c50 = r.chance(70) ? pick(r, -0.5f, 2.0f) : -1.0f;
    m.hostIndex = int(r.below(3));
    m.pending = r.chance(70) ? 1 : uint8_t(r.below(3));
    m.c59 = uint8_t(r.below(3));
    m.c78 = pick(r, -1, 2);
    m.pendingFlags = r.chance(15) ? 0 : r.below(8) | (r.chance(10) ? uint64_t(r.next()) << 3 : 0);
    for (auto& t : m.pendingTimes) t = pick(r, -0.5f, 1.5f);
    m.pendingHost = r.chance(80) ? r.below(4) : uint32_t(r.next());
    m.pendingKind = r.chance(60) ? int(r.below(3)) : int(r.next());
    m.pendingMode = r.chance(60) ? int(r.below(9)) : int(r.next());
    m.reqKind = int(r.below(4)), m.reqMode = int(r.below(9));
    m.kindOverride = r.chance(50) ? -1 : int(r.below(4)), m.modeOverride = r.chance(50) ? -1 : int(r.below(9));
    // the times and the clip limit equal now and then
    for (auto& p : m.part) {
      if (r.chance(20)) p.clipLimit = p.times[2];
      if (r.chance(20)) p.clipLimit = p.times[5];
      if (r.chance(10)) p.times[2] = p.times[5];
    }
    if (r.chance(25)) m.c50 = m.part[0].times[1];
    const uint32_t mask = r.chance(60) ? r.below(32) : uint32_t(r.next());
    const uint8_t which8 = r.chance(70) ? uint8_t(r.below(2)) : uint8_t(r.below(2));
    const int idx = r.chance(80) ? int(r.below(4)) : int(r.below(8)) - 2;
    const int kind = int(r.below(4)), mode = int(r.below(9));
    uint8_t change[0x40];
    for (auto& b : change) b = uint8_t(r.next());
    for (size_t q = 0x28; q < 0x3c; q += 4)
      if (q >= 0x2c) put<float>(change + q, pick(r, -0.5f, 1.5f));
    const float t = pick(r, -1, 2), a = r.chance(15) ? 1e30f : pick(r, -1, 2), b = r.chance(15) ? 1e30f : pick(r, -1, 2);
    const bool restart = r.chance(60);
    const int pi = int(r.below(3)), pj = int(r.below(3));
    if (r.chance(30)) m.part[pj].kind = m.part[pi].kind;
    if (r.chance(40)) m.part[r.below(3)].id = m.part[r.below(3)].id;
    const float dtArg = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    m.vtable = w.mgrVt;
    put<uint16_t>(w.owner + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.below(4)));
    m.c4c = uint32_t(r.next());
    for (auto& p : m.part) if (r.chance(30)) p.flags |= 4;
    m.tagCount = r.chance(25) ? int(14 + r.below(3)) : m.tagCount;  // near the 16 entries
    for (auto& tg : m.tags) tg.hash = uint32_t(r.below(6));
    const uint32_t hashArg = uint32_t(r.below(6)), valArg = uint32_t(r.next());
    const uint8_t modeArg = uint8_t(r.below(4));
    const uint8_t force = r.chance(40) ? 1 : 0;
    const uint8_t* ent = r.chance(65) ? nullptr : w.gowners[r.below(kOwners)];
    for (auto& p : m.part) p.kind = r.chance(88) ? p.kind % 3 : uint32_t(r.below(8));  // the joint table has 8 entries
    // the events: a list (a window of the fake one), a type, a time window; the SetAnchorType object for 0x36a1ef0
    static const uint32_t kHashes[] = {0x5c8c0ec0, 0x89565fe0, 0x0948fe0d, 0xa469793b, 0x2bb08463,
                                       0x3f0578ae, 0x6cbf87d9, 0xf31c709e, 0xc5c71e93, 0x737a70ab};
    const uint32_t hash = r.chance(88) ? kHashes[r.below(10)] : uint32_t(r.next());
    const uint32_t first = r.below(6);
    EventList list{w.events[first], which == kFindLast && r.chance(10) ? uint64_t(r.next() & 0xffffffff00000000ull) | r.below(kEvents - first + 1)
                                                 : uint64_t(r.below(kEvents - first + 1))};
    const float from = pick(r, -0.5f, 1.5f), to = r.chance(30) ? 1e30f : pick(r, -0.5f, 1.8f);
    const uint32_t ownerPick = r.below(kOwners);
    const uint32_t startPick = r.below(3), addA = uint32_t(r.next()), addB = uint32_t(r.next()), addC = uint32_t(r.next());
    const uint8_t layer = r.chance(50) ? 0 : uint8_t(1 + r.below(3));
    // the host pick, the first-event search and the update read the owner's actor object: it must exist
    if (which == kHostPick || which == kFirstEvent || which == kUpdate || which == kQueueEvent || which == kClipRanges ||
        which == kPending || r.chance(80)) {
      put<uint64_t>(w.owner, uint64_t(w.actorObj));
      w.actorObj[0x5f] = 0;
    }
    const uint8_t* const joinEnt = r.chance(15) ? nullptr : r.chance(40) ? w.owner : w.ents[r.below(kEnts)];
    void* const joinComp = r.chance(50) ? nullptr : w.comps[r.below(kComps)];
    if (which == kJoinTags && joinEnt != nullptr && r.chance(60)) {
      // the entity's own participant id is in the list, with the kinds the tag values are made for
      const uint32_t pid = EntityView{joinEnt}.ParticipantId();
      m.part[r.below(3)].id = pid;
    }
    if (which == kStart || which == kHostPick) {
      put<uint64_t>(w.owner, uint64_t(w.actorObj));
      w.actorObj[0x5f] = 0;
    }
    if (which == kPlaceGuest || which == kUpdate || which == kStart) {
      // a guest's locators and the anchor's facing at the 1e-4 boundary and at zero: the placement's fallbacks
      for (auto& p : m.part) {
        if (r.chance(30)) p.locator1.r[3].x = p.locator1.r[3].z = r.chance(50) ? 0.0f : r.chance(50) ? 1e-4f : 9e-5f;
        if (r.chance(30)) p.locator0.r[3].x = p.locator0.r[3].z = r.chance(50) ? 0.0f : r.chance(50) ? 1e-4f : 1.1e-4f;
      }
      if (r.chance(30)) m.anchor.r[2].x = m.anchor.r[2].z = r.chance(50) ? 0.0f : 1e-4f;
      if (r.chance(20)) m.part[2].locator1.r[3].x = m.part[1].locator1.r[3].x, m.part[2].locator1.r[3].z = m.part[1].locator1.r[3].z + 1e-4f;
    }
    if (which == kHostPick) {
      // the first participant's component sometimes does not resolve, and the owner's own participant id is in the list
      if (r.chance(30)) m.part[0].handle |= 0x100;
      if (r.chance(70)) m.part[r.below(3)].id = EntityView{w.owner}.ParticipantId();
    }
    if (which == kQueueEvent) {
      s.reset();
      FillEvent(w.evobj, 1);
    }
    float stepDt = dtArg;
    if (which == kImpactRate || which == kPreUpdate) {
      // The frame's step, the manager's and the first participant's gates mostly open, the components mostly not held (+0x48 bit 2), and impact events around
      // the window the function tests: from the first component's clip time (the script's first answer) to 1.25 steps ahead, at both ends exactly, used or not.
      stepDt = r.chance(8) ? ext(r) : r.uni(0.001f, 0.05f);
      if (r.chance(85)) m.flags |= 1;
      if (r.chance(85)) m.part[0].flags |= 2;
      if (r.chance(8)) m.part[0].handle |= 0x100;  // the first participant's component does not resolve
      for (auto& c : w.comps)
        if (r.chance(85)) c[0x48] &= ~4;
      s.reset();
      const float t0 = TimeAnswer();
      const uint64_t ra = s.ans(kLayerRate);
      const float rate0 = (ra & 15) == 0 ? __builtin_bit_cast(float, uint32_t(ra >> 8)) : 0.25f + float((ra >> 40) * 0x1p-24) * 2.0f;  // s_layerRate's answer
      const float ahead = float(sf(rate0) * sf(stepDt) * sf(1.25f) + sf(t0));
      m.eventCount = r.chance(20) ? uint32_t(r.below(5)) : uint32_t(r.below(17));
      for (auto& e : m.events) {
        const uint32_t k = r.below(100);
        e.time = k < 35 ? r.uni(t0 - 0.02f, ahead + 0.02f) : k < 43 ? t0 : k < 51 ? ahead : k < 55 ? std::nextafterf(ahead, 1e30f) : k < 59 ? std::nextafterf(t0, -1e30f) : pick(r, -0.5f, 1.8f);
        e.flags = r.chance(70) ? uint8_t(r.next() & 0xfe) : uint8_t(r.next());
      }
      for (auto& p : m.part) {
        const uint32_t k = r.below(100);
        p.startOffset = k < 20 ? 1e30f : k < 30 ? ext(r) : k < 45 ? r.uni(-0.5f, 0.0f) : k < 55 ? 0.0f : r.uni(0.0f, 0.5f);
      }
    }
    std::memcpy(&gpre, &w, sizeof w);
    alignas(16) Mat4 outM{};
    uint64_t want = 0, got = 0;
    uint32_t idOut = 0;

    s.reset();
    if (trace) std::fprintf(stderr, "case %d %s\n", i, kNames[which]);
    switch (which) {
      case kFind: want = uint64_t(o_find(w.mgr, id)); break;
      case kDone: o_done(w.mgr, id); break;
      case kJoin: o_join(w.mgr, id); break;
      case kIdAt: o_idat(w.mgr, &idOut, idx), want = idOut; break;
      case kRate: want = bits(o_rate(w.mgr, id, which8)); break;
      case kLocator: o_loc(w.mgr, &outM, id, which8); break;
      case kXformCopy: o_xc(w.mgr, &outM, id); break;
      case kPlaying: want = o_play(w.mgr, id); break;
      case kAllows: want = o_allows(w.mgr, id, mask); break;
      case kWindow: want = o_window(w.mgr, id); break;
      case kRelease: o_release(w.mgr, id); break;
      case kQueue: o_queue(w.mgr, kind, mode, change); break;
      case kRetime: want = bits(o_retime(nullptr, t, a, b)); break;
      case kSelect: o_select(w.mgr); break;
      case kPending: want = o_pending(w.mgr, restart); break;
      case kLocators: o_locators(w.mgr, &m.part[pi], ent, force); break;
      case kAddTag: o_addtag(w.mgr, hashArg, valArg, modeArg); break;
      case kUpdate: o_update(w.mgr, dtArg); break;
      case kGuestTime: o_gtime(w.mgr, &m.part[pi], &m.part[pj]); break;
      case kRates: o_rates(w.mgr); break;
      case kEventTime: want = bits(o_etime(&list, hash, from, to)); break;
      case kFindLast: want = uint64_t(o_flast(&list, hash, from, to)); break;
      case kFindEvent: want = uint64_t(o_fevent(&list, hash)); break;
      case kFirstEvent: want = bits(o_first(w.owner, w.gowners[ownerPick], hash, from)); break;
      case kQueueEvent: o_queueev(w.mgr, w.evobj, uint8_t(restart)); break;
      case kClipRanges: o_clip(w.mgr, &m.part[pi], layer, uint8_t(restart)); break;
      case kHostPick: o_host(w.mgr, uint8_t(restart)); break;
      case kStart: o_start(w.mgr, m.part[startPick].id); break;
      case kAddGuest: o_add(w.prius, addA, addB, addC); break;
      case kJoinTags: o_jointags(w.mgr, joinEnt, joinComp); break;
      case kUpdateParticipant: o_updp(w.mgr, &m.part[pi]); break;
      case kPlaceGuest: o_place(w.mgr, &m.part[pi]); break;
      case kImpactRate: o_irate(w.mgr, stepDt); break;
      case kPreUpdate: o_pre(w.mgr, stepDt); break;
    }
    std::memcpy(&gpost, &w, sizeof w);
    const std::vector<uint8_t> wantLog = s.log;
    if (which == kImpactRate || which == kPreUpdate) {
      const SyncedAnimManager& pre = *reinterpret_cast<const SyncedAnimManager*>(gpre.mgr);
      const SyncedAnimManager& post = *reinterpret_cast<const SyncedAnimManager*>(gpost.mgr);
      for (int q = 0; q < kMaxEvents; q++) {
        if (pre.events[q].flags == post.events[q].flags) continue;
        ++eventsUsed;
        const float x = pre.events[q].time, a = pre.part[0].startOffset;
        for (int p = 0; p < kMaxParticipants; p++) {
          if ((pre.part[p].flags & 4) != 0 || (post.part[p].flags & 4) == 0) continue;
          ++ratesSet;
          const float b = pre.part[p].startOffset;
          retimed += x >= 0.0f && a != 1e30f && a >= 0.0f && b != 1e30f && b >= 0.0f;
        }
      }
    }
    const Mat4 wantM = outM;
    std::memcpy(&w, &gpre, sizeof w);

    s.reset();
    PortEnv env;
    outM = {};
    switch (which) {
      case kFind: got = uint64_t(FindParticipant(m, id)); break;
      case kDone: MarkGuestDone(m, id); break;
      case kJoin: MarkPendingJoin(m, id); break;
      case kIdAt: got = IdAt(m, idx); break;
      case kRate: got = bits(Rate(m, id, which8)); break;
      case kLocator: outM = Locator(m, id, which8); break;
      case kXformCopy: outM = XformCopyOf(m, id); break;
      case kPlaying: got = IsPlaying(m, id); break;
      case kAllows: got = Allows(m, id, mask, env); break;
      case kWindow: got = WindowOpen(m, id, env); break;
      case kRelease: Release(m, id, env); break;
      case kQueue: QueueAnchor(m, kind, mode, change); break;
      case kRetime: got = bits(Retime(t, a, b)); break;
      case kSelect: SelectAnchor(m, env); break;
      case kPending: got = ApplyPending(m, restart, env); break;
      case kLocators: UpdateLocators(m, m.part[pi], ent, force, env); break;
      case kAddTag: AddTag(m, hashArg, valArg, modeArg, env); break;
      case kUpdate: Update(m, dtArg, env); break;
      case kGuestTime: ClampGuestTime(m, m.part[pi], m.part[pj], env); break;
      case kRates: CopyRates(m, env); break;
      case kEventTime: got = bits(EventTime(list, hash, from, to)); break;
      case kFindLast: got = uint64_t(FindLastEvent(list, hash, from, to)); break;
      case kFindEvent: got = uint64_t(FindEvent(list, hash)); break;
      case kFirstEvent: got = bits(FirstEventTime(w.owner, w.gowners[ownerPick], hash, from, env)); break;
      case kQueueEvent: QueueAnchorEvent(m, w.evobj, restart, env); break;
      case kClipRanges: ClipRanges(m, m.part[pi], layer, restart, env); break;
      case kHostPick: HostPick(m, restart, env); break;
      case kStart: Start(m, m.part[startPick].id, env); break;
      case kAddGuest: AddGuest(w.prius, addA, addB, addC, env); break;
      case kJoinTags: Join(m, joinEnt, joinComp, env); break;
      case kUpdateParticipant: UpdateParticipant(m, m.part[pi], env); break;
      case kPlaceGuest: PlaceGuest(m, m.part[pi], env); break;
      case kImpactRate: ImpactRate(m, stepDt, env); break;
      case kPreUpdate: PreUpdate(m, stepDt, env); break;
    }
    if (which == kPending || which == kPlaying || which == kAllows || which == kWindow) got &= 0xff, want &= 0xff;
    if (which == kEventTime || which == kFirstEvent) got &= 0xffffffff, want &= 0xffffffff;
    const auto failedBefore = k.failed;
    k.eq_bytes({w.mgr, sizeof w.mgr}, {gpost.mgr, sizeof gpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&w) + sizeof w.mgr, sizeof w - sizeof w.mgr},
               {reinterpret_cast<const uint8_t*>(&gpost) + sizeof w.mgr, sizeof w - sizeof w.mgr}, "objects", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 8}, {reinterpret_cast<const uint8_t*>(&want), 8}, "result", i);
    if (which == kLocator || which == kXformCopy)
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&outM), 64}, {reinterpret_cast<const uint8_t*>(&wantM), 64}, "matrix", i);
    if (gDump && k.failed != failedBefore) std::fprintf(stderr, "case %d %s failed\n", i, kNames[which]);
    if (gDump && s.log != wantLog) {
      std::fprintf(stderr, "case %d %s: port log %zu bytes, original %zu\n", i, kNames[which], s.log.size(), wantLog.size());
      if (which == kLocators) {
        const SyncedAnimManager& pm = *reinterpret_cast<const SyncedAnimManager*>(gpre.mgr);
        std::fprintf(stderr, "  rec %d kind %u host %d force %d ent %p flags %02x/%02x rec0.flags %02x t1 %g t4 %g rec0 t1 %g t4 %g\n", pi,
                     pm.part[pi].kind, pm.hostIndex, force, (const void*)ent, pm.part[pi].flags, pm.part[pi].flags2,
                     pm.part[0].flags, pm.part[pi].times[1], pm.part[pi].times[4], pm.part[0].times[1], pm.part[0].times[4]);
      }
      for (const std::vector<uint8_t>* l : std::initializer_list<const std::vector<uint8_t>*>{&s.log, &wantLog}) {
        for (size_t q = 0; q < l->size(); q++) std::fprintf(stderr, "%02x%s", (*l)[q], q % 4 == 3 ? " " : "");
        std::fprintf(stderr, "\n");
      }
    }
  }
  for (int q = 0; q < kCount; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  std::fprintf(stderr, "ImpactRate / PreUpdate: an event used in %d cases, %d rates newly flagged, %d of them by the start offsets\n", eventsUsed, ratesSet, retimed);
  return k.report();
}
